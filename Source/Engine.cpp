#include "Engine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace darkforge {
namespace {
constexpr double pi = 3.14159265358979323846;
constexpr double tau = 2.0 * pi;

float finiteClamp(float x, float lo, float hi, float fallback) noexcept {
    return std::isfinite(x) ? std::clamp(x, lo, hi) : fallback;
}
float saturate(float x) noexcept {
    if (!std::isfinite(x)) return 0.f;
    return x / (1.f + std::abs(x));
}
float silenceTiny(float x) noexcept { return std::abs(x) < 1.e-15f ? 0.f : x; }
std::uint32_t hash(std::uint32_t x) noexcept {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15;
    x *= 0x846ca68bu; return x ^ (x >> 16);
}
float unitRandom(std::uint32_t x) noexcept {
    return static_cast<float>(hash(x) >> 8) * (1.f / 16777216.f);
}
float noise(std::uint32_t& state) noexcept {
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return static_cast<float>(state >> 8) * (2.f / 16777216.f) - 1.f;
}
double wrap(double x) noexcept { return x - std::floor(x); }
float polyBlep(double phase, double increment) noexcept {
    if (phase < increment) {
        const double x = phase / increment;
        return static_cast<float>(2.0 * x - x * x - 1.0);
    }
    if (phase > 1.0 - increment) {
        const double x = (phase - 1.0) / increment;
        return static_cast<float>(x * x + 2.0 * x + 1.0);
    }
    return 0.f;
}
float coefficient(double hz, double rate) noexcept {
    // A bounded one-pole coefficient; no exponential in the sample loop.
    const double x = tau * std::clamp(hz, 5.0, rate * .19) / rate;
    return static_cast<float>(x / (1.0 + x));
}
float decayCoefficient(double seconds, double rate) noexcept {
    return static_cast<float>(std::exp(-1.0 / (seconds * rate)));
}

struct Controls {
    float gain = 0.f, pan = 0.f, tone = .5f, decay = .45f;
    float drive = .2f, send = .12f;
};

struct Voice {
    double phase = 0.0, modPhase = 0.0, frequency = 55.0, targetFrequency = 55.0;
    float envelope = 0.f, pitchEnvelope = 0.f, velocity = 0.f;
    float envelopeDecay = .999f, pitchDecay = .99f;
    float cutoff = .5f, cutoffTarget = .5f;
    float low = 0.f, attack = 0.f;
    std::array<float, 4> ladder {};
    bool accent = false, sliding = false, cutoffLocked = false;
    std::uint32_t random = 1;

    void trigger(const Step& step, const Controls& c, int instrument,
                 double rate, float energy) noexcept {
        const int note = std::clamp(step.note, 0, 127);
        targetFrequency = std::clamp(440.0 * std::exp2((note - 69.0) / 12.0),
                                     15.0, rate * .15);
        const bool legato = instrument == 2 && step.slide && envelope > .001f;
        sliding = legato;
        if (!legato) {
            frequency = targetFrequency;
            envelope = 1.f;
            pitchEnvelope = 1.f;
            attack = 0.f;
            if (instrument == 0 || instrument == 1 || instrument >= 4) {
                phase = 0.0;
                modPhase = 0.0;
            }
        } else {
            envelope = std::max(envelope, .72f);
        }
        accent = step.accent;
        velocity = finiteClamp(step.velocity, 0.f, 1.f, .8f)
                 * (accent ? 1.16f : 1.f) * (.65f + .35f * energy);
        cutoffLocked = std::isfinite(step.cutoffLock) && step.cutoffLock >= 0.f;
        cutoffTarget = cutoffLocked ? std::clamp(step.cutoffLock, 0.f, 1.f) : c.tone;
        double seconds = .10 + .72 * c.decay;
        if (instrument == 1) seconds = .15 + 1.2 * c.decay;
        if (instrument == 2) seconds = .065 + .75 * c.decay;
        if (instrument == 3) seconds = .09 + 1.1 * c.decay;
        if (instrument == 4) seconds = .025 + .36 * c.decay;
        if (instrument == 5) seconds = .012 + .19 * c.decay;
        envelopeDecay = decayCoefficient(seconds, rate);
        pitchDecay = decayCoefficient(instrument == 0 ? .009 + .027 * c.decay : .025, rate);
    }

    float tick(int instrument, const Controls& c, double rate, float darkness,
               float tension, double motion, float smoothing) noexcept {
        if (!cutoffLocked) cutoffTarget = c.tone;
        cutoff += smoothing * (cutoffTarget - cutoff);
        const float tone = cutoff;
        frequency += (sliding ? .0018f * static_cast<float>(48000.0 / rate) : 1.f)
                   * (targetFrequency - frequency);
        envelope *= envelopeDecay;
        pitchEnvelope *= pitchDecay;
        attack += static_cast<float>(1.0 / (.0015 * rate)) * (1.f - attack);
        if (envelope < 1.e-7f) { envelope = 0.f; return 0.f; }

        float sample = 0.f;
        const float n = noise(random);
        if (instrument == 0) {
            const double base = std::clamp(frequency * (.62 + .28 * tone), 28.0, 145.0);
            phase = wrap(phase + (base + pitchEnvelope * pitchEnvelope * (120.0 + 260.0 * tone)) / rate);
            const float body = static_cast<float>(std::sin(tau * phase));
            low += .22f * (n - low);
            sample = body * envelope * attack
                   + (n - low) * pitchEnvelope * pitchEnvelope * (.035f + .11f * tone);
            sample = saturate(sample * (1.2f + c.drive * 3.8f)) * 1.25f;
        } else if (instrument == 1) {
            phase = wrap(phase + std::clamp(frequency * .52, 25.0, 90.0) / rate);
            const float sub = static_cast<float>(std::sin(tau * phase));
            low += coefficient(80.0 + tone * 180.0, rate) * (n - low);
            sample = saturate((sub * .55f + low * 1.8f) * (1.f + c.drive * 5.f))
                   * envelope * attack * .55f;
        } else if (instrument == 2) {
            const double increment = std::clamp(frequency / rate, .00001, .18);
            phase = wrap(phase + increment);
            const float saw = static_cast<float>(2.0 * phase - 1.0) - polyBlep(phase, increment);
            const double other = wrap(phase + .5);
            const float square = (phase < .5 ? 1.f : -1.f)
                               + polyBlep(phase, increment) - polyBlep(other, increment);
            const float oscillator = saw * (.75f + .25f * darkness) + square * (.25f - .2f * darkness);
            const double hz = 95.0 + cutoff * cutoff * (6500.0 - darkness * 2200.0)
                            + envelope * (accent ? 3100.0 : 1500.0) * (.25 + cutoff);
            const float g = coefficient(hz, rate);
            const float resonance = 2.4f + tension * 1.35f;
            float stage = saturate(oscillator * (1.15f + 3.f * c.drive) - resonance * ladder[3]);
            for (auto& pole : ladder) {
                pole += g * (stage - pole);
                stage = pole;
            }
            sample = ladder[3] * envelope * attack * 1.8f;
        } else if (instrument == 3) {
            phase = wrap(phase + frequency / rate);
            modPhase = wrap(modPhase + frequency * (1.5 + .012 * tension) / rate);
            const float movement = static_cast<float>(std::sin(motion * .19 + tone * 4.0));
            const double fm = std::sin(tau * modPhase) * (.25 + cutoff * 3.6 + movement * .17);
            const float bell = static_cast<float>(std::sin(tau * phase + fm));
            const float harmonics = static_cast<float>(std::sin(tau * phase * 2.0 + movement)
                                  + .35 * std::sin(tau * phase * 3.0));
            const float raw = bell * .75f + harmonics * (.12f + .12f * tone);
            low += coefficient(450.0 + cutoff * cutoff * 7000.0, rate) * (raw - low);
            sample = low * envelope * attack * .8f;
        } else if (instrument == 4) {
            phase = wrap(phase + frequency * (1.0 + pitchEnvelope * .2) / rate);
            modPhase = wrap(modPhase + frequency * (2.77 + tone * 3.13) / rate);
            const float ring = static_cast<float>(std::sin(tau * phase)
                             * std::sin(tau * modPhase + std::sin(tau * phase * 1.71) * tone));
            const float raw = ring * .75f + n * (.15f + .3f * tone);
            low += coefficient(600.0 + 3500.0 * tone, rate) * (raw - low);
            sample = (raw - low) * envelope * attack * 1.1f;
        } else {
            phase = wrap(phase + (3200.0 + tone * 4700.0) / rate);
            modPhase = wrap(modPhase + (5107.0 + tone * 2300.0) / rate);
            const float metal = (phase < .5 ? .22f : -.22f) * (modPhase < .5 ? 1.f : -1.f);
            const float raw = n * .78f + metal;
            low += coefficient(2800.0 + 4200.0 * (1.0 - darkness), rate) * (raw - low);
            sample = (raw - low) * envelope * attack * .65f;
        }
        if (instrument != 0) sample = saturate(sample * (1.f + c.drive * 2.7f));
        return sample * velocity;
    }
};

struct Comb {
    std::vector<float> samples;
    std::size_t cursor = 0;
    float damped = 0.f;
    void clear() noexcept {
        std::fill(samples.begin(), samples.end(), 0.f);
        cursor = 0; damped = 0.f;
    }
    float tick(float input, float feedback, float damping) noexcept {
        const float output = samples[cursor];
        damped += damping * (output - damped);
        if (std::abs(damped) < 1.e-15f) damped = 0.f;
        samples[cursor] = silenceTiny(input + damped * feedback);
        if (++cursor == samples.size()) cursor = 0;
        return output;
    }
};

struct Effects {
    std::vector<float> delayLeft, delayRight;
    std::array<Comb, 4> combs;
    std::size_t cursor = 0;
    float rumbleLowLeft = 0.f, rumbleLowRight = 0.f;
    float dcLeft = 0.f, dcRight = 0.f;

    void prepare(double rate, int track) {
        const auto length = static_cast<std::size_t>(rate * 2.1) + 8;
        delayLeft.assign(length, 0.f); delayRight.assign(length, 0.f);
        constexpr std::array<double, 4> times { .0371, .0437, .0533, .0617 };
        for (int i = 0; i < 4; ++i)
            combs[i].samples.assign(static_cast<std::size_t>(rate * (times[i] + track * .00037)) | 1u, 0.f);
    }
    void clear() noexcept {
        std::fill(delayLeft.begin(), delayLeft.end(), 0.f);
        std::fill(delayRight.begin(), delayRight.end(), 0.f);
        for (auto& c : combs) c.clear();
        cursor = 0; rumbleLowLeft = rumbleLowRight = dcLeft = dcRight = 0.f;
    }
    void tick(float dry, float kick, float duck, const Controls& controls,
              double rate, int delayFramesLeft, int delayFramesRight,
              bool rumble, float& left, float& right) noexcept {
        const auto size = delayLeft.size();
        const auto dl = (cursor + size - static_cast<std::size_t>(delayFramesLeft)) % size;
        const auto dr = (cursor + size - static_cast<std::size_t>(delayFramesRight)) % size;
        const float echoLeft = delayLeft[dl], echoRight = delayRight[dr];
        const float send = controls.send;
        delayLeft[cursor] = silenceTiny(dry * send * .6f + saturate(echoRight * .42f));
        delayRight[cursor] = silenceTiny(dry * send * .6f + saturate(echoLeft * .42f));
        if (++cursor == size) cursor = 0;
        const float input = dry * send * .30f + (echoLeft + echoRight) * .075f
                          + (rumble ? kick * (.3f + send * .65f) : 0.f);
        std::array<float, 4> reverberated;
        for (int i = 0; i < 4; ++i)
            reverberated[i] = combs[i].tick(input, rumble ? .86f : .72f,
                                          rumble ? .06f : .18f + controls.tone * .25f);
        float wetLeft = (reverberated[0] + reverberated[2] - reverberated[1] * .3f) * .40f;
        float wetRight = (reverberated[1] + reverberated[3] - reverberated[2] * .3f) * .40f;
        if (rumble) {
            const float g = coefficient(95.0 + controls.tone * 220.0, rate);
            rumbleLowLeft = silenceTiny(rumbleLowLeft + g * (wetLeft - rumbleLowLeft));
            rumbleLowRight = silenceTiny(rumbleLowRight + g * (wetRight - rumbleLowRight));
            wetLeft = saturate(rumbleLowLeft * (2.f + controls.drive * 4.f));
            wetRight = saturate(rumbleLowRight * (2.f + controls.drive * 4.f));
            const float duckGain = 1.f / (1.f + 4.8f * duck);
            left = (dry + wetLeft * 1.6f + echoLeft * .12f) * duckGain;
            right = (dry + wetRight * 1.6f + echoRight * .12f) * duckGain;
        } else {
            left = dry + echoLeft * .48f + wetLeft;
            right = dry + echoRight * .48f + wetRight;
        }
        // Remove DC before track summing, including very low resonant tails.
        const float dcCoefficient = coefficient(12.0, rate);
        dcLeft = silenceTiny(dcLeft + dcCoefficient * (left - dcLeft));
        dcRight = silenceTiny(dcRight + dcCoefficient * (right - dcRight));
        left -= dcLeft; right -= dcRight;
    }
};

struct Event {
    Step step;
    double when = 0.0;
    float energy = .65f;
    bool pending = false;
};

int sectionFor(const Project& p, std::int64_t step) noexcept {
    const auto bars = step / 16;
    return static_cast<int>((bars / std::clamp(p.barsPerSection, 1, 64))
                            % std::clamp(p.sections, 1, maxSections));
}
float energyFor(const Project& p, std::int64_t step) noexcept {
    return p.arrangement
        ? finiteClamp(p.energyCurve[sectionFor(p, step)], 0.f, 1.f, .65f)
        : finiteClamp(p.energy, 0.f, 1.f, .65f);
}
} // namespace

struct Engine::Impl {
    double rate = 48000.0, stepPosition = 0.0, motion = 0.0;
    std::int64_t lastNominalStep = -1;
    int currentScene = 0;
    float master = 0.f, duck = 0.f, smoothing = .002f;
    bool prepared = false, running = false;
    std::uint32_t seed = 303909;
    std::array<Voice, trackCount> voices;
    std::array<Effects, trackCount> effects;
    std::array<Controls, trackCount> smoothed;
    std::array<std::array<Event, 4>, trackCount> events;

    void clear() noexcept {
        stepPosition = motion = 0.0;
        lastNominalStep = -1; currentScene = 0;
        master = duck = 0.f; running = false;
        for (int t = 0; t < trackCount; ++t) {
            voices[t] = Voice {};
            voices[t].random = hash(seed + static_cast<std::uint32_t>(t) * 7919u) | 1u;
            effects[t].clear();
            smoothed[t] = Controls {};
            for (auto& event : events[t]) event.pending = false;
        }
    }
    void schedule(const Project& p, std::int64_t number, int scene) noexcept {
        const float swing = finiteClamp(p.swing, 0.f, .49f, 0.f);
        for (int t = 0; t < trackCount; ++t) {
            const Pattern& pattern = p.tracks[t].patterns[scene];
            const Step& step = pattern.steps[static_cast<std::size_t>(number % std::clamp(pattern.length, 1, maxSteps))];
            if (!step.active) continue;
            const auto randomSeed = seed ^ (static_cast<std::uint32_t>(number) * 747796405u)
                ^ (static_cast<std::uint32_t>(number >> 32) * 2891336453u)
                ^ (static_cast<std::uint32_t>(t + 1) * 277803737u)
                ^ (static_cast<std::uint32_t>(scene) * 1597334677u);
            if (unitRandom(randomSeed) >= finiteClamp(step.probability, 0.f, 1.f, 1.f)) continue;
            double offset = (number & 1) ? swing : 0.0;
            offset += finiteClamp(step.microtiming, -.49f, .49f, 0.f);
            // A new bar cannot sound a newly selected scene before its boundary.
            if (number % 16 == 0) offset = std::max(0.0, offset);
            for (auto& event : events[t]) {
                if (!event.pending) {
                    event.step = step;
                    event.when = static_cast<double>(number) + offset;
                    event.energy = energyFor(p, number);
                    event.pending = true;
                    break;
                }
            }
        }
    }
};

Engine::Engine() : impl(std::make_unique<Impl>()) {}
Engine::~Engine() = default;

void Engine::prepare(double sampleRate) {
    auto& s = *impl;
    s.rate = std::isfinite(sampleRate) ? std::clamp(sampleRate, 8000.0, 192000.0) : 48000.0;
    s.smoothing = static_cast<float>(1.0 - std::exp(-1.0 / (.008 * s.rate)));
    for (int t = 0; t < trackCount; ++t) s.effects[t].prepare(s.rate, t);
    s.prepared = true;
    reset();
}

void Engine::reset() noexcept {
    impl->clear();
    metrics.step.store(0, std::memory_order_relaxed);
    metrics.scene.store(0, std::memory_order_relaxed);
    metrics.bar.store(0, std::memory_order_relaxed);
    metrics.section.store(0, std::memory_order_relaxed);
    metrics.peak.store(0.f, std::memory_order_relaxed);
    metrics.rms.store(0.f, std::memory_order_relaxed);
    for (auto& value : metrics.trackPeak) value.store(0.f, std::memory_order_relaxed);
}

void Engine::render(const Project& project, float* left, float* right, int frames,
                    bool playing, int requestedScene, int stem) noexcept {
    if (frames <= 0 || left == nullptr || right == nullptr) return;
    auto& s = *impl;
    if (!playing || !s.prepared) {
        if (s.running) reset();
        std::fill_n(left, frames, 0.f);
        std::fill_n(right, frames, 0.f);
        return;
    }
    if (!s.running) {
        s.seed = project.seed;
        for (int t = 0; t < trackCount; ++t)
            s.voices[t].random = hash(s.seed + static_cast<std::uint32_t>(t) * 7919u) | 1u;
        s.running = true;
    }

    const double bpm = finiteClamp(project.bpm, 40.f, 300.f, 142.f);
    const double stepIncrement = bpm / (15.0 * s.rate);
    const int delayLeft = std::clamp(static_cast<int>(s.rate * 60.0 / bpm * .75), 1,
                                   static_cast<int>(s.effects[0].delayLeft.size()) - 1);
    const int delayRight = std::clamp(static_cast<int>(s.rate * 60.0 / bpm), 1,
                                    static_cast<int>(s.effects[0].delayRight.size()) - 1);
    const float darkness = finiteClamp(project.darkness, 0.f, 1.f, .7f);
    const float tension = finiteClamp(project.tension, 0.f, 1.f, .35f);
    const float masterTarget = finiteClamp(project.master, 0.f, 1.f, .72f);
    const float duckDecay = decayCoefficient(.075, s.rate);
    requestedScene = std::clamp(requestedScene, 0, patternCount - 1);
    bool solo = false;
    for (const auto& track : project.tracks) solo = solo || track.solo;
    std::array<Controls, trackCount> targets;
    std::array<float, trackCount> peaks {};
    for (int t = 0; t < trackCount; ++t) {
        const Track& track = project.tracks[t];
        targets[t].gain = (!track.mute && (!solo || track.solo))
                       ? finiteClamp(track.volume, 0.f, 1.f, .7f) : 0.f;
        targets[t].pan = finiteClamp(track.pan, -1.f, 1.f, 0.f);
        targets[t].tone = finiteClamp(track.tone, 0.f, 1.f, .5f);
        targets[t].decay = finiteClamp(track.decay, 0.f, 1.f, .45f);
        targets[t].drive = finiteClamp(track.drive, 0.f, 1.f, .2f);
        targets[t].send = finiteClamp(track.send, 0.f, 1.f, .12f);
    }

    float peak = 0.f;
    double squareSum = 0.0;
    for (int frame = 0; frame < frames; ++frame) {
        const auto nominal = static_cast<std::int64_t>(std::floor(s.stepPosition + 1.e-9));
        if (nominal != s.lastNominalStep) {
            s.lastNominalStep = nominal;
            if (nominal % 16 == 0) {
                s.currentScene = project.arrangement
                    ? std::clamp(project.scenes[sectionFor(project, nominal)], 0, patternCount - 1)
                    : requestedScene;
                s.schedule(project, nominal, s.currentScene);
            }
            // One-step lookahead permits negative microtiming without block jitter.
            if ((nominal + 1) % 16 != 0)
                s.schedule(project, nominal + 1, s.currentScene);
        }

        std::array<float, trackCount> dry;
        for (int t = 0; t < trackCount; ++t) {
            auto& c = s.smoothed[t];
            const auto& target = targets[t];
            c.gain += s.smoothing * (target.gain - c.gain);
            c.pan += s.smoothing * (target.pan - c.pan);
            c.tone += s.smoothing * (target.tone - c.tone);
            c.drive += s.smoothing * (target.drive - c.drive);
            c.send += s.smoothing * (target.send - c.send);
            c.decay = target.decay;
            for (auto& event : s.events[t]) {
                if (event.pending && s.stepPosition + 1.e-9 >= event.when) {
                    s.voices[t].trigger(event.step, c, t, s.rate, event.energy);
                    if (t == 0) s.duck = 1.f;
                    event.pending = false;
                }
            }
            dry[t] = s.voices[t].tick(t, c, s.rate, darkness, tension, s.motion, s.smoothing);
        }

        float mixedLeft = 0.f, mixedRight = 0.f;
        for (int t = 0; t < trackCount; ++t) {
            const auto& c = s.smoothed[t];
            float trackLeft = 0.f, trackRight = 0.f;
            s.effects[t].tick(dry[t], dry[0], s.duck, c, s.rate,
                             delayLeft, delayRight, t == 1, trackLeft, trackRight);
            // Constant-power panning, including stereo effect returns.
            const double angle = (c.pan + 1.0) * pi * .25;
            trackLeft *= c.gain * static_cast<float>(std::cos(angle));
            trackRight *= c.gain * static_cast<float>(std::sin(angle));
            peaks[t] = std::max(peaks[t], std::max(std::abs(trackLeft), std::abs(trackRight)));
            if (stem < 0 || stem == t) {
                mixedLeft += trackLeft;
                mixedRight += trackRight;
            }
        }
        s.master += s.smoothing * (masterTarget - s.master);
        // Smooth memoryless limiting has no lookahead latency and a strict ceiling.
        const float outputLeft = .985f * saturate(mixedLeft * s.master * 1.55f);
        const float outputRight = .985f * saturate(mixedRight * s.master * 1.55f);
        left[frame] = outputLeft; right[frame] = outputRight;
        peak = std::max(peak, std::max(std::abs(outputLeft), std::abs(outputRight)));
        squareSum += static_cast<double>(outputLeft) * outputLeft + static_cast<double>(outputRight) * outputRight;
        s.duck *= duckDecay;
        s.stepPosition += stepIncrement;
        s.motion += tau / s.rate;
        if (s.motion > tau * 1000.0) s.motion -= tau * 1000.0;
    }
    const auto nominal = std::max<std::int64_t>(0, s.lastNominalStep);
    // Consumers apply their own pattern length; a 16-step metric breaks polymeter.
    metrics.step.store(static_cast<int>(nominal % std::numeric_limits<int>::max()), std::memory_order_relaxed);
    metrics.scene.store(s.currentScene, std::memory_order_relaxed);
    metrics.bar.store(static_cast<int>(std::min<std::int64_t>(nominal / 16, std::numeric_limits<int>::max())), std::memory_order_relaxed);
    metrics.section.store(project.arrangement ? sectionFor(project, nominal) : 0, std::memory_order_relaxed);
    metrics.peak.store(peak, std::memory_order_relaxed);
    metrics.rms.store(static_cast<float>(std::sqrt(squareSum / (2.0 * frames))), std::memory_order_relaxed);
    for (int t = 0; t < trackCount; ++t) metrics.trackPeak[t].store(peaks[t], std::memory_order_relaxed);
}
} // namespace darkforge
