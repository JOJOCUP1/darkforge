#include "Export.h"
#include "Engine.h"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace darkforge {
namespace {
namespace fs = std::filesystem;
constexpr int chunkFrames = 1024;

void put16(std::ostream& stream, std::uint16_t value) {
    const char bytes[] { static_cast<char>(value), static_cast<char>(value >> 8) };
    stream.write(bytes, 2);
}
void put32(std::ostream& stream, std::uint32_t value) {
    const char bytes[] { static_cast<char>(value), static_cast<char>(value >> 8),
        static_cast<char>(value >> 16), static_cast<char>(value >> 24) };
    stream.write(bytes, 4);
}
void header(std::ostream& stream, std::uint32_t frames, int rate, int bits, bool floating) {
    const auto bytes = static_cast<std::uint32_t>(frames * 2u * static_cast<unsigned>(bits / 8));
    stream.write("RIFF", 4); put32(stream, (floating ? 50u : 36u) + bytes); stream.write("WAVEfmt ", 8);
    put32(stream, floating ? 18 : 16); put16(stream, floating ? 3 : 1); put16(stream, 2);
    put32(stream, static_cast<std::uint32_t>(rate));
    put32(stream, static_cast<std::uint32_t>(rate * 2 * (bits / 8)));
    put16(stream, static_cast<std::uint16_t>(2 * (bits / 8)));
    put16(stream, static_cast<std::uint16_t>(bits));
    if (floating) {
        put16(stream, 0); // WAVEFORMATEX cbSize.
        stream.write("fact", 4); put32(stream, 4); put32(stream, frames);
    }
    stream.write("data", 4); put32(stream, bytes);
}
struct Dither {
    std::uint32_t state;
    double uniform() noexcept {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return static_cast<double>(state >> 8) / 16777216.0;
    }
    double triangular() noexcept { return uniform() - uniform(); }
};
double db(double amplitude) { return amplitude > 1.0e-6 ? 20.0 * std::log10(amplitude) : -120.0; }
struct StagedFile {
    fs::path final, temporary, backup;
    bool backedUp = false, installed = false;
};
void cleanup(std::vector<StagedFile>& files) noexcept {
    std::error_code ec;
    for (auto& file : files) {
        fs::remove(file.temporary, ec);
        if (file.installed) fs::remove(file.final, ec);
        if (file.backedUp) fs::rename(file.backup, file.final, ec);
    }
}
void commit(std::vector<StagedFile>& files) {
    // Stage complete outputs first. Retain previous exports until every rename succeeds.
    for (auto& file : files) {
        if (fs::exists(file.final)) {
            if (!fs::is_regular_file(file.final)) throw std::runtime_error("Export destination is not a regular file.");
            fs::rename(file.final, file.backup);
            file.backedUp = true;
        }
        fs::rename(file.temporary, file.final);
        file.installed = true;
    }
    for (auto& file : files) {
        std::error_code ignored;
        if (file.backedUp) fs::remove(file.backup, ignored);
        file.backedUp = file.installed = false;
    }
}
}

bool exportAudio(const Project& input, const std::string& path, const ExportOptions& options,
                 ExportReport& report, std::atomic<float>* progress, std::atomic<bool>* cancel) {
    report = {};
    if (progress) progress->store(0.0f, std::memory_order_relaxed);
    const auto started = std::chrono::steady_clock::now();
    std::vector<StagedFile> files;
    try {
        if (options.sampleRate != 44100 && options.sampleRate != 48000 && options.sampleRate != 96000)
            throw std::runtime_error("Sample rate must be 44100, 48000, or 96000 Hz.");
        const int bits = options.float32 ? 32 : options.bits;
        if ((!options.float32 && bits != 16 && bits != 24) || (options.float32 && options.bits != 32))
            throw std::runtime_error("Choose PCM 16-bit, PCM 24-bit, or float 32-bit WAV.");
        if (options.bars < 1 || options.bars > 4096)
            throw std::runtime_error("Export length must be between 1 and 4096 bars.");
        if (path.empty()) throw std::runtime_error("Choose an export file path.");
        Project project = input;
        sanitize(project);
        report.frames = static_cast<std::uint64_t>(std::llround(
            static_cast<double>(options.bars) * 4.0 * 60.0 * options.sampleRate / project.bpm));
        const auto dataBytes = report.frames * 2u * static_cast<unsigned>(bits / 8);
        if (dataBytes > std::numeric_limits<std::uint32_t>::max() - (options.float32 ? 50u : 36u))
            throw std::runtime_error("Export exceeds the 4 GiB WAV limit. Use fewer bars or a lower sample rate.");
        report.seconds = static_cast<double>(report.frames) / options.sampleRate;
        const auto output = fs::u8path(path);
        const auto token = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const int passes = options.stems ? trackCount + 1 : 1;
        files.reserve(static_cast<std::size_t>(passes));
        for (int pass = 0; pass < passes; ++pass) {
            auto finalPath = output;
            if (pass > 0) {
                finalPath.replace_extension();
                finalPath += std::string("-") + trackNames[pass - 1] + ".wav";
            }
            auto temporary = finalPath; temporary += ".part-" + token;
            auto backup = finalPath; backup += ".backup-" + token;
            if (fs::exists(temporary) || fs::exists(backup))
                throw std::runtime_error("Temporary export path already exists; retry the export.");
            files.push_back({ finalPath, temporary, backup });
        }
        std::array<float, chunkFrames> left {}, right {};
        std::vector<char> encoded(static_cast<std::size_t>(chunkFrames * 2 * (bits / 8)));
        double maximum = 0.0;
        long double squareSum = 0.0;
        for (int pass = 0; pass < passes; ++pass) {
            if (cancel && cancel->load(std::memory_order_relaxed)) throw std::runtime_error("Export cancelled.");
            std::ofstream stream(files[pass].temporary, std::ios::binary | std::ios::trunc);
            if (!stream) throw std::runtime_error("Cannot create export file. Check its folder and permissions.");
            stream.exceptions(std::ios::failbit | std::ios::badbit);
            header(stream, static_cast<std::uint32_t>(report.frames), options.sampleRate, bits, options.float32);
            Engine engine;
            engine.prepare(options.sampleRate);
            engine.reset();
            Dither dither { project.seed ^ (0x9e3779b9u + static_cast<std::uint32_t>(pass)) };
            if (dither.state == 0) dither.state = 1;
            std::uint64_t position = 0;
            while (position < report.frames) {
                if (cancel && cancel->load(std::memory_order_relaxed)) throw std::runtime_error("Export cancelled.");
                const int count = static_cast<int>(std::min<std::uint64_t>(chunkFrames, report.frames - position));
                engine.render(project, left.data(), right.data(), count, true,
                              std::clamp(options.scene, 0, patternCount - 1), pass - 1);
                std::size_t index = 0;
                for (int frame = 0; frame < count; ++frame) {
                    for (const float sample : { left[frame], right[frame] }) {
                        if (!std::isfinite(sample)) throw std::runtime_error("Audio engine produced a non-finite sample.");
                        if (pass == 0) {
                            maximum = std::max(maximum, std::abs(static_cast<double>(sample)));
                            squareSum += static_cast<long double>(sample) * sample;
                            if (std::abs(sample) >= 1.0f) ++report.clippedSamples;
                        }
                        std::uint32_t packed = 0;
                        if (options.float32) packed = std::bit_cast<std::uint32_t>(sample);
                        else {
                            const double scale = bits == 16 ? 32768.0 : 8388608.0;
                            const auto quantized = std::llround(std::clamp(
                                static_cast<double>(sample) * scale + dither.triangular(), -scale, scale - 1.0));
                            packed = static_cast<std::uint32_t>(static_cast<std::int32_t>(quantized));
                        }
                        for (int byte = 0; byte < bits / 8; ++byte)
                            encoded[index++] = static_cast<char>(packed >> (8 * byte));
                    }
                }
                stream.write(encoded.data(), static_cast<std::streamsize>(index));
                position += static_cast<unsigned>(count);
                if (progress) progress->store(static_cast<float>(
                    (static_cast<double>(pass) + static_cast<double>(position) / report.frames) / passes),
                    std::memory_order_relaxed);
            }
            stream.flush();
            stream.close();
        }
        if (cancel && cancel->load(std::memory_order_relaxed)) throw std::runtime_error("Export cancelled.");
        commit(files);
        report.peakDb = db(maximum);
        report.rmsDb = db(std::sqrt(static_cast<double>(squareSum / (2.0L * report.frames))));
        report.renderSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        if (progress) progress->store(1.0f, std::memory_order_relaxed);
        return true;
    } catch (const std::exception& error) {
        cleanup(files);
        report.error = error.what();
        report.renderSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        return false;
    }
}
}
