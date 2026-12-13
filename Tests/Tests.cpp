#include "Engine.h"
#include "Export.h"
#include "Model.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#if defined(_WIN32)
#include <malloc.h>
#endif

namespace {
thread_local bool watchAllocations = false;
thread_local std::size_t callbackAllocations = 0;
void observedAllocation() noexcept { if (watchAllocations) ++callbackAllocations; }
void* allocate(std::size_t count) {
    observedAllocation();
    if (auto* result = std::malloc(count == 0 ? 1 : count)) return result;
    throw std::bad_alloc();
}
void* allocateAligned(std::size_t count, std::size_t alignment) {
    observedAllocation();
    void* result = nullptr;
#if defined(_WIN32)
    result = _aligned_malloc(count == 0 ? 1 : count, alignment);
#else
    if (posix_memalign(&result, alignment, count == 0 ? 1 : count) != 0) result = nullptr;
#endif
    if (!result) throw std::bad_alloc();
    return result;
}
void freeAligned(void* pointer) noexcept {
#if defined(_WIN32)
    _aligned_free(pointer);
#else
    std::free(pointer);
#endif
}
}
void* operator new(std::size_t count) { return allocate(count); }
void* operator new[](std::size_t count) { return allocate(count); }
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete[](void* pointer) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { std::free(pointer); }
void* operator new(std::size_t count, std::align_val_t alignment) { return allocateAligned(count, static_cast<std::size_t>(alignment)); }
void* operator new[](std::size_t count, std::align_val_t alignment) { return allocateAligned(count, static_cast<std::size_t>(alignment)); }
void operator delete(void* pointer, std::align_val_t) noexcept { freeAligned(pointer); }
void operator delete[](void* pointer, std::align_val_t) noexcept { freeAligned(pointer); }
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept { freeAligned(pointer); }
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept { freeAligned(pointer); }

namespace {
using namespace darkforge;
namespace fs = std::filesystem;
void require(bool condition, const std::string& reason) { if (!condition) throw std::runtime_error(reason); }
std::string pathUtf8(const fs::path& path) {
    const auto encoded = path.u8string();
    return { encoded.begin(), encoded.end() };
}
struct Audio { std::vector<float> left, right; };
Audio render(const Project& project, int frames, int block, int stem = -1, double rate = 48000) {
    Audio result { std::vector<float>(static_cast<std::size_t>(frames)), std::vector<float>(static_cast<std::size_t>(frames)) };
    Engine engine;
    engine.prepare(rate);
    engine.reset();
    for (int offset = 0; offset < frames; offset += block)
        engine.render(project, result.left.data() + offset, result.right.data() + offset,
                      std::min(block, frames - offset), true, 0, stem);
    return result;
}
void validAudio(const Audio& audio, bool requireSignal = true) {
    double sum = 0;
    for (const auto* channel : { &audio.left, &audio.right }) {
        for (float sample : *channel) {
            require(std::isfinite(sample), "Non-finite audio sample");
            require(std::abs(sample) <= 1.00001f, "Audio exceeds bounded output range");
            sum += static_cast<double>(sample) * sample;
        }
    }
    if (requireSignal) require(sum > 1.0e-8, "Expected audible signal, received silence");
}
std::vector<unsigned char> bytes(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(static_cast<bool>(stream), "Could not read test output");
    return { std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>() };
}
std::uint32_t u32(const std::vector<unsigned char>& data, std::size_t offset) {
    require(offset + 4 <= data.size(), "Truncated WAV integer");
    return static_cast<std::uint32_t>(data[offset]) | (static_cast<std::uint32_t>(data[offset + 1]) << 8)
        | (static_cast<std::uint32_t>(data[offset + 2]) << 16) | (static_cast<std::uint32_t>(data[offset + 3]) << 24);
}
unsigned u16(const std::vector<unsigned char>& data, std::size_t offset) {
    require(offset + 2 <= data.size(), "Truncated WAV short");
    return data[offset] | (static_cast<unsigned>(data[offset + 1]) << 8);
}
void testDeterminism() {
    auto project = makeDemo();
    project.arrangement = true;
    project.barsPerSection = 1;
    const auto a = render(project, 240000, 257);
    const auto b = render(project, 240000, 512);
    require(a.left == b.left && a.right == b.right, "Render depends on callback block size");
    const auto c = render(project, 24000, 1);
    require(std::equal(c.left.begin(), c.left.end(), a.left.begin()) &&
            std::equal(c.right.begin(), c.right.end(), a.right.begin()), "Single-frame callback differs");
    const auto d = render(project, 240000, 257);
    require(a.left == d.left && a.right == d.right, "Same project/seed is not deterministic");
    validAudio(a);
}
void testVoices() {
    auto project = makeDemo();
    project.arrangement = false;
    for (auto& track : project.tracks) {
        track.mute = track.solo = false;
        track.volume = .65f;
        auto& pattern = track.patterns[0];
        pattern.length = 16;
        for (int step = 0; step < 16; ++step) {
            pattern.steps[step].active = step % 4 == 0;
            pattern.steps[step].probability = 1;
            pattern.steps[step].velocity = .8f;
        }
    }
    for (int stem = 0; stem < trackCount; ++stem) {
        try { validAudio(render(project, 96000, 256, stem)); }
        catch (const std::exception& error) { throw std::runtime_error(std::string(trackNames[stem]) + ": " + error.what()); }
    }
    for (const int rate : { 44100, 96000 }) validAudio(render(project, rate, 128, -1, rate));
}
void testProjectIO(const fs::path& folder) {
    auto project = makeDemo();
    project.tracks[2].patterns[3].steps[7].locked = true;
    project.tracks[2].patterns[3].steps[7].microtiming = -.13f;
    project.tracks[2].patterns[3].steps[7].cutoffLock = .82f;
    project.scenes[3] = 7;
    project.energyCurve[2] = .437f;
    Project result;
    std::string error;
    require(deserialize(serialize(project), result, error), "Project text roundtrip failed: " + error);
    require(project == result, "Project text roundtrip lost state");
    const auto path = pathUtf8(folder / "roundtrip.darkforge");
    require(saveProject(path, project, error), "Project disk save failed: " + error);
    require(loadProject(path, result, error), "Project disk load failed: " + error);
    require(project == result, "Project disk roundtrip lost state");
    const auto unicodePath = folder / fs::path(u8"\u10db\u10d4\u10da\u10dd\u10d3\u10d8\u10d0-\u9178.darkforge");
    const auto utf8Path = pathUtf8(unicodePath);
    require(saveProject(utf8Path, project, error), "Unicode project save failed: " + error);
    require(fs::exists(unicodePath), "Unicode project saved under a different filename");
    require(loadProject(utf8Path, result, error) && project == result, "Unicode project roundtrip lost state: " + error);
    const auto valid = result;
    require(!deserialize("this is not a project", result, error), "Garbage project accepted");
    require(!error.empty(), "Malformed project must explain its error");
    require(result == valid, "Failed load changed the active project");
    const auto text = serialize(project);
    require(!deserialize(text.substr(0, text.size() / 2), result, error), "Truncated project accepted");
    require(result == valid, "Truncated load changed active project");
}
void testGenerationLocks() {
    auto first = makeDemo(), second = first;
    generate(first, false);
    generate(second, false);
    require(first == second, "Generation with equal seed differs");
    auto project = makeDemo();
    project.tracks[0].locked = true;
    project.tracks[1].soundLocked = true;
    project.tracks[2].patterns[0].steps[3].locked = true;
    const auto old = project;
    project.seed += 17;
    generate(project, true);
    require(project.tracks[0] == old.tracks[0], "Track lock was modified during mutation");
    const auto& before = old.tracks[1]; const auto& after = project.tracks[1];
    require(before.volume == after.volume && before.pan == after.pan && before.tone == after.tone
        && before.decay == after.decay && before.drive == after.drive && before.send == after.send,
        "Sound lock was modified during mutation");
    require(project.tracks[2].patterns[0].steps[3] == old.tracks[2].patterns[0].steps[3], "Locked note was changed");
    bool changed = false;
    for (int track = 2; track < trackCount; ++track) changed |= project.tracks[track].patterns != old.tracks[track].patterns;
    require(changed, "Mutation did not change any unlocked pattern");
    const auto groove = analyzeGroove(project.tracks[2].patterns[0]);
    require(std::isfinite(groove.density) && groove.density >= 0 && groove.density <= 1, "Invalid groove density");
}
void testSanitize() {
    auto project = makeDemo();
    project.bpm = std::numeric_limits<float>::quiet_NaN();
    project.master = std::numeric_limits<float>::infinity();
    project.sections = -10;
    project.tracks[0].patterns[0].length = 900;
    project.tracks[0].patterns[0].steps[0].velocity = -100;
    sanitize(project);
    require(std::isfinite(project.bpm) && project.bpm >= 120 && project.bpm <= 180, "Invalid BPM not sanitized");
    require(std::isfinite(project.master), "Invalid master gain not sanitized");
    require(project.sections >= 1 && project.sections <= maxSections, "Sections out of range");
    require(project.tracks[0].patterns[0].length >= 1 && project.tracks[0].patterns[0].length <= maxSteps, "Pattern length out of range");
    validAudio(render(project, 48000, 128), false);
}
void testRealtime() {
    Engine engine;
    engine.prepare(48000);
    auto project = makeDemo();
    std::array<float, 128> left {}, right {};
    callbackAllocations = 0;
    watchAllocations = true;
    for (int block = 0; block < 800; ++block) {
        project.bpm = block < 400 ? 120.f : 180.f;
        engine.render(project, left.data(), right.data(), 128, true, (block / 100) % patternCount);
    }
    watchAllocations = false;
    require(callbackAllocations == 0, "Audio callback allocated memory");
    for (float sample : left) require(std::isfinite(sample) && std::abs(sample) <= 1.00001f, "Invalid sample after tempo/scene change");
    watchAllocations = true;
    for (int block = 0; block < 100; ++block) engine.render(project, left.data(), right.data(), 128, false);
    watchAllocations = false;
    for (float sample : left) require(std::abs(sample) < 1.0e-8f, "Stop did not silence output");
    for (float sample : right) require(std::abs(sample) < 1.0e-8f, "Stop did not silence right output");
    engine.reset();
    engine.render(project, left.data(), right.data(), 0, true);
    require(callbackAllocations == 0, "Unexpected allocation count");
}
void testTiming() {
    auto project = makeDemo();
    project.arrangement = false;
    project.bpm = 120;
    project.swing = 0;
    for (auto& track : project.tracks) {
        track.send = 0;
        for (auto& pattern : track.patterns) {
            pattern.length = 16;
            for (auto& step : pattern.steps) { step.active = false; step.microtiming = 0; }
        }
    }
    auto& event = project.tracks[0].patterns[0].steps[4];
    event.active = true; event.probability = 1; event.velocity = 1;
    const auto fixed = render(project, 30000, 257);
    const auto firstSignal = [](const Audio& audio) {
        for (std::size_t frame = 0; frame < audio.left.size(); ++frame)
            if (audio.left[frame] != 0 || audio.right[frame] != 0) return static_cast<int>(frame);
        return -1;
    };
    require(std::abs(firstSignal(fixed) - 24000) <= 1, "120 BPM note onset is not sample accurate");
    Engine engine; engine.prepare(48000);
    Audio changed { std::vector<float>(30000), std::vector<float>(30000) };
    int position = 0;
    while (position < 30000) {
        const int boundary = position < 12000 ? 12000 : 30000;
        const int frames = std::min(257, boundary - position);
        project.bpm = position < 12000 ? 120.f : 180.f;
        engine.render(project, changed.left.data() + position, changed.right.data() + position, frames, true);
        position += frames;
    }
    require(std::abs(firstSignal(changed) - 20000) <= 1, "Tempo change moved note off expected beat phase");
    project.bpm = 120;
    event.active = false;
    auto& swung = project.tracks[0].patterns[0].steps[1];
    swung.active = true; swung.probability = 1; swung.velocity = 1;
    project.swing = .2f;
    require(std::abs(firstSignal(render(project, 10000, 128)) - 7200) <= 1, "Swing onset differs from its sample schedule");
    project.swing = 0;
    swung.microtiming = -.1f;
    require(std::abs(firstSignal(render(project, 10000, 512)) - 5400) <= 1, "Negative microtiming differs from its sample schedule");
}
void testExport(const fs::path& folder) {
    auto project = makeDemo();
    project.bpm = 143;
    for (int format = 0; format < 3; ++format) {
        ExportOptions options;
        options.bars = 1;
        options.sampleRate = format == 0 ? 44100 : (format == 1 ? 48000 : 96000);
        options.bits = format == 0 ? 16 : (format == 1 ? 24 : 32);
        options.float32 = format == 2;
        options.stems = format == 0;
        const auto path = folder / (format == 0 ? fs::path(u8"\u10dc\u10d0\u10e0\u10d4\u10d5\u10d8-\u9178.wav") : fs::path("audio-" + std::to_string(format) + ".wav"));
        ExportReport report;
        std::atomic<float> progress { 0 };
        require(exportAudio(project, pathUtf8(path), options, report, &progress), "Export failed: " + report.error);
        const auto data = bytes(path);
        const auto expectedFrames = static_cast<std::uint64_t>(std::llround(240.0 * options.sampleRate / project.bpm));
        const std::size_t headerBytes = options.float32 ? 58 : 44;
        require(data.size() == headerBytes + expectedFrames * 2 * (options.bits / 8), "WAV file length mismatch");
        require(std::string(data.begin(), data.begin() + 4) == "RIFF", "Missing RIFF marker");
        require(std::string(data.begin() + 8, data.begin() + 12) == "WAVE", "Missing WAVE marker");
        require(u32(data, 4) == data.size() - 8 && u32(data, headerBytes - 4) == data.size() - headerBytes, "Invalid RIFF chunk lengths");
        if (options.float32) require(u32(data, 46) == expectedFrames, "Wrong non-PCM fact frame count");
        require(u16(data, 20) == (options.float32 ? 3u : 1u), "Wrong WAV sample format");
        require(u16(data, 22) == 2 && u32(data, 24) == static_cast<unsigned>(options.sampleRate), "Wrong WAV channels/sample rate");
        require(u16(data, 34) == static_cast<unsigned>(options.bits), "Wrong WAV bit depth");
        require(report.frames == expectedFrames && report.peakDb > -120 && report.rmsDb > -120, "Invalid export analysis");
        require(report.clippedSamples == 0 && report.peakDb <= 0.001, "Default demo clips");
        require(progress.load() == 1.f, "Export progress never completed");
        if (options.stems) for (const auto* name : trackNames) {
            auto stemPath = path;
            stemPath.replace_extension();
            stemPath += std::string("-") + name + ".wav";
            require(fs::file_size(stemPath) == data.size(), "Stem frame size mismatch");
        }
        if (options.float32) {
            const auto reference = render(project, static_cast<int>(expectedFrames), 257, -1, options.sampleRate);
            for (std::size_t frame = 0; frame < expectedFrames; ++frame) {
                require(std::bit_cast<float>(u32(data, headerBytes + frame * 8)) == reference.left[frame], "Float WAV differs from playback L");
                require(std::bit_cast<float>(u32(data, headerBytes + 4 + frame * 8)) == reference.right[frame], "Float WAV differs from playback R");
            }
        }
        else {
            const auto reference = render(project, static_cast<int>(expectedFrames), 257, -1, options.sampleRate);
            const double scale = options.bits == 16 ? 32768.0 : 8388608.0;
            const int sampleBytes = options.bits / 8;
            for (std::size_t frame = 0; frame < expectedFrames; ++frame) for (int channel = 0; channel < 2; ++channel) {
                const auto offset = headerBytes + (frame * 2 + channel) * sampleBytes;
                std::uint32_t packed = 0;
                for (int byte = 0; byte < sampleBytes; ++byte) packed |= static_cast<std::uint32_t>(data[offset + byte]) << (byte * 8);
                const auto signedSample = static_cast<std::int64_t>(packed) - ((packed & (1u << (options.bits - 1))) ? (1ll << options.bits) : 0);
                const float original = channel == 0 ? reference.left[frame] : reference.right[frame];
                require(std::abs(static_cast<double>(signedSample) / scale - original) <= 1.50001 / scale,
                        "PCM sample differs from playback by more than TPDF dither/rounding bound");
            }
            require(exportAudio(project, pathUtf8(path), options, report), "Replacement export failed: " + report.error);
            require(bytes(path) == data, "Integer dither/export is not reproducible");
        }
    }
    ExportOptions options; options.bars = 1;
    ExportReport report;
    const auto protectedFile = folder / "cancel.wav";
    { std::ofstream stream(protectedFile); stream << "PRESERVE EXISTING OUTPUT"; }
    const auto before = bytes(protectedFile);
    std::atomic<bool> cancelled { true };
    require(!exportAudio(project, pathUtf8(protectedFile), options, report, nullptr, &cancelled), "Pre-cancelled export succeeded");
    require(bytes(protectedFile) == before, "Cancelled export changed an existing file");
    options.sampleRate = 12345;
    require(!exportAudio(project, pathUtf8(protectedFile), options, report), "Unsupported sample rate accepted");
    require(bytes(protectedFile) == before, "Failed export changed an existing file");
    for (const auto& entry : fs::directory_iterator(folder))
        require(pathUtf8(entry.path()).find(".part-") == std::string::npos && pathUtf8(entry.path()).find(".backup-") == std::string::npos,
                "Export left temporary files");
}
void testMailbox() {
    auto first = makeDemo();
    ProjectMailbox mailbox(first);
    require(mailbox.read() == first, "Initial mailbox snapshot differs");
    first.bpm = 177;
    mailbox.publish(first);
    require(mailbox.read() == first, "Mailbox publish not consumed");
    for (int value = 0; value < 20; ++value) { first.seed = static_cast<std::uint32_t>(value); mailbox.publish(first); }
    require(mailbox.read() == first, "Mailbox did not deliver newest snapshot");
}
void benchmark(const fs::path& folder) {
    Engine engine; engine.prepare(48000);
    auto project = makeDemo();
    project.arrangement = true;
    std::array<float, 128> left {}, right {};
    constexpr int blocks = 12000;
    std::vector<double> durations; durations.reserve(blocks);
    for (int block = 0; block < 200; ++block) engine.render(project, left.data(), right.data(), 128, true);
    for (int block = 0; block < blocks; ++block) {
        const auto begin = std::chrono::steady_clock::now();
        engine.render(project, left.data(), right.data(), 128, true);
        durations.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count());
    }
    double sum = 0; for (double value : durations) sum += value;
    std::sort(durations.begin(), durations.end());
    const double deadline = 128.0 / 48000.0 * 1.0e6;
    const auto late = std::count_if(durations.begin(), durations.end(), [deadline](double value) { return value >= deadline; });
    std::ostringstream output;
    output << std::fixed << std::setprecision(3)
           << "{\n  \"sample_rate\": 48000,\n  \"block_frames\": 128,\n  \"tracks\": 6,\n  \"blocks\": " << blocks
           << ",\n  \"mean_us\": " << sum / blocks << ",\n  \"p99_us\": " << durations[static_cast<std::size_t>(blocks * .99)]
           << ",\n  \"max_us\": " << durations.back() << ",\n  \"deadline_us\": " << deadline
           << ",\n  \"blocks_over_deadline\": " << late
           << ",\n  \"scope\": \"CPU render calls on this host; no audio device or driver exercised\"\n}\n";
    std::cout << "BENCHMARK " << output.str();
    std::ofstream stream(folder / "benchmark.json"); stream << output.str();
}
}

int main(int argc, char** argv) {
    const auto folder = argc > 1 ? fs::path(argv[1]) : fs::current_path() / "test-results";
    fs::create_directories(folder);
    int failed = 0, passed = 0;
    const auto run = [&](const char* name, const std::function<void()>& test) {
        try { test(); ++passed; std::cout << "PASS " << name << '\n'; }
        catch (const std::exception& error) { watchAllocations = false; ++failed; std::cerr << "FAIL " << name << ": " << error.what() << '\n'; }
    };
    run("deterministic audio and callback block invariance", testDeterminism);
    run("six instruments and supported sample rates", testVoices);
    run("project save/load and malformed input", [&] { testProjectIO(folder); });
    run("seed generation and mutation locks", testGenerationLocks);
    run("sanitization of invalid input", testSanitize);
    run("callback allocation guard, tempo changes and stop", testRealtime);
    run("sample timing, swing, negative microtiming and tempo phase", testTiming);
    run("WAV formats, stems, playback parity and cancellation", [&] { testExport(folder); });
    run("project snapshot mailbox", testMailbox);
    run("128-frame six-track benchmark", [&] { benchmark(folder); });
    std::cout << "RESULT " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
