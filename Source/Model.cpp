#include "Model.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <vector>

namespace darkforge {
namespace {
constexpr int schemaVersion = 1;
constexpr std::int64_t maxProjectBytes = 8 * 1024 * 1024;
float clean(float value, float low, float high, float fallback) noexcept {
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}
// Explicit integer PRNG keeps a saved seed reproducible across platforms.
struct Random {
    std::uint32_t state;
    explicit Random(std::uint32_t seed) : state(seed ? seed : 0x9e3779b9u) {}
    std::uint32_t next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    float unit() { return float(next() >> 8) * (1.f / 16777216.f); }
    bool chance(float p) { return unit() < std::clamp(p, 0.f, 1.f); }
    int index(int count) { return int(next() % std::uint32_t(std::max(1, count))); }
};
struct StyleSettings {
    float acidDensity, metalDensity, hatDensity, drive, tone, kickDecay, swing;
    int hypnoPulses;
};
constexpr std::array<StyleSettings, 6> styles {{
    {.55f,.22f,.64f,.17f,.34f,.38f,.14f,5},
    {.45f,.43f,.72f,.48f,.40f,.43f,.10f,5},
    {.92f,.22f,.74f,.32f,.65f,.37f,.14f,3},
    {.42f,.78f,.55f,.66f,.38f,.51f,.04f,7},
    {.56f,.55f,.88f,.58f,.53f,.55f,.02f,5},
    {.73f,.46f,.77f,.38f,.47f,.43f,.10f,5}
}};
constexpr std::array<float, 8> sceneEnergy {.48f,.64f,.79f,.93f,.57f,.84f,1.f,.40f};
std::vector<int> intervals(Scale scale) {
    switch (scale) {
        case Scale::Phrygian: return {0,1,3,5,7,8,10};
        case Scale::Dorian: return {0,2,3,5,7,9,10};
        case Scale::MinorPentatonic: return {0,3,5,7,10};
        default: return {0,2,3,5,7,8,10};
    }
}
int scaleNote(const Project& p, int degree, int octaveBase) {
    const auto scale = intervals(p.scale);
    const auto count = int(scale.size());
    const int octave = degree >= 0 ? degree / count : (degree - count + 1) / count;
    const int offset = degree - octave * count;
    return std::clamp(octaveBase + p.key + 12 * octave + scale[std::size_t(offset)], 0, 127);
}
bool euclidean(int step, int pulses, int length, int rotation = 0) {
    const int phase = (step + rotation + length) % length;
    return (phase * pulses) % length < pulses;
}
std::uint32_t mutationSalt(const Project& p) {
    std::uint32_t h = 2166136261u;
    for (const auto& track : p.tracks) for (const auto& pattern : track.patterns)
        for (int n = 0; n < pattern.length; ++n) {
            const auto& s = pattern.steps[std::size_t(n)];
            h = (h ^ (std::uint32_t(s.note) + (s.active ? 128u : 0u)
                + (s.accent ? 256u : 0u) + std::uint32_t(s.velocity * 4096.f))) * 16777619u;
        }
    return h;
}
juce::var object() { return juce::var(new juce::DynamicObject()); }
void set(juce::var& obj, const char* name, const juce::var& value) { obj.getDynamicObject()->setProperty(name, value); }
void setFloat(juce::var& obj, const char* name, float value) { set(obj, name, double(value)); }
juce::String str(const std::string& value) { return juce::String::fromUTF8(value.data(), int(value.size())); }

// JUCE deliberately accepts some JavaScript-style syntax. Validate strict JSON
// first, with bounded recursion and numbers, before handing it to that parser.
struct JsonSyntax {
    const std::string& text;
    std::size_t cursor = 0;
    std::string error;
    bool fail(const char* reason) {
        if (error.empty()) error = "Invalid JSON at byte " + std::to_string(cursor) + ": " + reason;
        return false;
    }
    void whitespace() { while (cursor < text.size() && (text[cursor] == ' ' || text[cursor] == '\t' || text[cursor] == '\r' || text[cursor] == '\n')) ++cursor; }
    bool take(char c) { if (cursor < text.size() && text[cursor] == c) { ++cursor; return true; } return false; }
    bool digit() const { return cursor < text.size() && text[cursor] >= '0' && text[cursor] <= '9'; }
    bool string() {
        if (!take('"')) return fail("expected a double-quoted string");
        while (cursor < text.size()) {
            const unsigned char c = static_cast<unsigned char>(text[cursor++]);
            if (c == '"') return true;
            if (c < 0x20) return fail("unescaped control character in string");
            if (c != '\\') continue;
            if (cursor >= text.size()) return fail("unfinished escape sequence");
            const char escaped = text[cursor++];
            if (escaped == 'u') {
                for (int i = 0; i < 4; ++i) {
                    if (cursor >= text.size()) return fail("unfinished Unicode escape");
                    const char h = text[cursor++];
                    if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F'))) return fail("invalid Unicode escape");
                }
            } else if (escaped != '"' && escaped != '\\' && escaped != '/' && escaped != 'b'
                       && escaped != 'f' && escaped != 'n' && escaped != 'r' && escaped != 't') return fail("invalid escape sequence");
        }
        return fail("unterminated string");
    }
    bool number() {
        const auto begin = cursor;
        take('-');
        const auto digitsBegin = cursor;
        if (take('0')) { if (digit()) return fail("leading zero in number"); }
        else { if (!digit()) return fail("expected a number"); while (digit()) ++cursor; }
        if (cursor - digitsBegin > 18) return fail("numeric integer part exceeds the supported range");
        if (take('.')) { if (!digit()) return fail("expected fractional digits"); while (digit()) ++cursor; }
        if (take('e') || take('E')) {
            if (!take('+')) take('-');
            const auto exponentBegin = cursor;
            if (!digit()) return fail("expected exponent digits");
            while (digit()) ++cursor;
            if (cursor - exponentBegin > 3) return fail("exponent exceeds the supported range");
        }
        double value = 0;
        const auto converted = std::from_chars(text.data() + begin, text.data() + cursor, value);
        if (converted.ec != std::errc{} || converted.ptr != text.data() + cursor || !std::isfinite(value)) return fail("number is not finite or is out of range");
        return true;
    }
    bool value(int depth) {
        whitespace();
        if (depth > 24) return fail("nesting is too deep");
        if (cursor >= text.size()) return fail("unexpected end of input");
        if (text[cursor] == '"') return string();
        if (take('{')) {
            whitespace(); if (take('}')) return true;
            do {
                whitespace(); if (!string()) return false;
                whitespace(); if (!take(':')) return fail("expected ':'");
                if (!value(depth + 1)) return false;
                whitespace(); if (take('}')) return true;
                if (!take(',')) return fail("expected ',' or '}'");
            } while (cursor < text.size());
            return fail("unfinished object");
        }
        if (take('[')) {
            whitespace(); if (take(']')) return true;
            do {
                if (!value(depth + 1)) return false;
                whitespace(); if (take(']')) return true;
                if (!take(',')) return fail("expected ',' or ']'");
            } while (cursor < text.size());
            return fail("unfinished array");
        }
        for (const char* literal : {"true", "false", "null"}) {
            const std::string word(literal);
            if (text.compare(cursor, word.size(), word) == 0) { cursor += word.size(); return true; }
        }
        return number();
    }
    bool valid() {
        if (!value(0)) return false;
        whitespace();
        return cursor == text.size() || fail("unexpected characters after the project");
    }
};

struct Reader {
    std::string error;
    bool fail(const std::string& path, const std::string& reason) {
        if (error.empty()) error = path + ": " + reason;
        return false;
    }
    juce::var property(const juce::var& obj, const char* key, const std::string& path) {
        if (!obj.isObject() || obj.getDynamicObject() == nullptr) { fail(path, "expected an object"); return {}; }
        if (!obj.getDynamicObject()->hasProperty(key)) { fail(path + "." + key, "missing required field"); return {}; }
        return obj.getProperty(key, {});
    }
    bool boolean(const juce::var& obj, const char* key, bool& value, const std::string& path) {
        const auto v = property(obj, key, path);
        if (!v.isBool()) return fail(path + "." + key, "expected a boolean");
        value = bool(v); return true;
    }
    bool integer(const juce::var& obj, const char* key, std::int64_t& value,
                 std::int64_t low, std::int64_t high, const std::string& path) {
        const auto v = property(obj, key, path);
        if (!v.isInt() && !v.isInt64()) return fail(path + "." + key, "expected an integer");
        value = static_cast<juce::int64>(v);
        if (value < low || value > high) return fail(path + "." + key, "integer is outside the supported range");
        return true;
    }
    bool integer(const juce::var& obj, const char* key, int& value, int low, int high, const std::string& path) {
        std::int64_t n = 0;
        if (!integer(obj, key, n, low, high, path)) return false;
        value = int(n); return true;
    }
    bool numberValue(const juce::var& v, float& value, float low, float high, const std::string& path) {
        if (!v.isDouble() && !v.isInt() && !v.isInt64()) return fail(path, "expected a finite number");
        const double n = double(v);
        if (!std::isfinite(n) || n < double(low) || n > double(high)) return fail(path, "number is outside the supported range");
        value = float(n); return true;
    }
    bool number(const juce::var& obj, const char* key, float& value, float low, float high, const std::string& path) {
        return numberValue(property(obj, key, path), value, low, high, path + "." + key);
    }
    const juce::Array<juce::var>* array(const juce::var& obj, const char* key, int size, const std::string& path) {
        // Array storage belongs to the parent JSON value, so this pointer remains valid.
        const auto v = property(obj, key, path);
        const auto* a = v.getArray();
        if (a == nullptr || a->size() != size) { fail(path + "." + key, "expected an array of " + std::to_string(size) + " items"); return nullptr; }
        return obj.getProperty(key, {}).getArray();
    }
};
} // namespace

void sanitize(Project& p) noexcept {
    p.bpm = clean(p.bpm, 120.f, 180.f, 142.f);
    p.swing = clean(p.swing, 0.f, .49f, .12f);
    p.master = clean(p.master, 0.f, 1.f, .72f);
    p.energy = clean(p.energy, 0.f, 1.f, .65f);
    p.darkness = clean(p.darkness, 0.f, 1.f, .7f);
    p.complexity = clean(p.complexity, 0.f, 1.f, .5f);
    p.acid = clean(p.acid, 0.f, 1.f, .65f);
    p.density = clean(p.density, 0.f, 1.f, .6f);
    p.tension = clean(p.tension, 0.f, 1.f, .35f);
    p.key = std::clamp(p.key, 0, 11);
    p.scale = Scale(std::clamp(int(p.scale), 0, 3));
    p.style = Style(std::clamp(int(p.style), 0, 5));
    p.sections = std::clamp(p.sections, 1, maxSections);
    p.barsPerSection = std::clamp(p.barsPerSection, 1, 16);
    for (int i = 0; i < maxSections; ++i) {
        p.scenes[std::size_t(i)] = std::clamp(p.scenes[std::size_t(i)], 0, patternCount - 1);
        p.energyCurve[std::size_t(i)] = clean(p.energyCurve[std::size_t(i)], 0.f, 1.f, .7f);
    }
    for (auto& t : p.tracks) {
        t.volume = clean(t.volume, 0.f, 1.f, .7f); t.pan = clean(t.pan, -1.f, 1.f, 0.f);
        t.tone = clean(t.tone, 0.f, 1.f, .5f); t.decay = clean(t.decay, 0.f, 1.f, .45f);
        t.drive = clean(t.drive, 0.f, 1.f, .2f); t.send = clean(t.send, 0.f, 1.f, .12f);
        for (auto& pattern : t.patterns) {
            pattern.length = std::clamp(pattern.length, 1, maxSteps);
            for (auto& s : pattern.steps) {
                s.note = std::clamp(s.note, 0, 127);
                s.velocity = clean(s.velocity, 0.f, 1.f, .8f);
                s.probability = clean(s.probability, 0.f, 1.f, 1.f);
                s.microtiming = clean(s.microtiming, -.49f, .49f, 0.f);
                s.cutoffLock = clean(s.cutoffLock, -1.f, 1.f, -1.f);
                if (s.cutoffLock < 0.f) s.cutoffLock = -1.f;
            }
        }
    }
}

void generate(Project& p, bool mutate) {
    sanitize(p);
    const Project previous = p;
    const auto& style = styles[std::size_t(p.style)];
    const auto salt = mutate ? mutationSalt(previous) ^ 0x674c0deu : 0u;
    for (int ti = 0; ti < trackCount; ++ti) {
        auto& track = p.tracks[std::size_t(ti)];
        if (track.locked) continue;
        Random soundRandom(p.seed ^ (0x9e3779b9u * std::uint32_t(ti + 1)) ^ salt);
        if (!track.soundLocked) {
            const std::array<float, 6> levels {.84f,.50f,.59f,.44f,.35f,.45f};
            const std::array<float, 6> pans {0.f,0.f,-.08f,.18f,-.18f,.10f};
            if (!mutate) {
                track.volume = levels[std::size_t(ti)]; track.pan = pans[std::size_t(ti)];
                track.tone = std::clamp(style.tone + (ti == 5 ? .22f : 0.f) - p.darkness * .18f + p.tension * .15f, .1f, .94f);
                track.decay = ti == 0 ? style.kickDecay : (ti == 1 ? .70f : (ti == 5 ? .17f : .32f + p.tension * .22f));
                track.drive = std::clamp(style.drive + p.energy * .12f + (ti == 2 ? p.acid * .12f : 0.f), 0.f, .9f);
                track.send = ti < 2 ? .03f : .12f + .14f * p.darkness;
            } else {
                track.tone = std::clamp(track.tone + (soundRandom.unit() - .5f) * .14f, 0.f, 1.f);
                track.decay = std::clamp(track.decay + (soundRandom.unit() - .5f) * .08f, 0.f, 1.f);
                track.drive = std::clamp(track.drive + (soundRandom.unit() - .5f) * .08f, 0.f, 1.f);
            }
        }
        Random motifRandom(p.seed ^ (std::uint32_t(ti + 1) * 0x85ebca6bu));
        std::array<int, 8> motif {0,0,4,0,2,0,4,6};
        for (int k = 0; k < 8; ++k) if (motifRandom.chance(.4f * p.complexity)) motif[std::size_t(k)] = motifRandom.index(7);
        for (int scene = 0; scene < patternCount; ++scene) {
            auto& pattern = track.patterns[std::size_t(scene)];
            const auto& oldPattern = previous.tracks[std::size_t(ti)].patterns[std::size_t(scene)];
            Random random(p.seed ^ (std::uint32_t(ti + 1) * 0x9e3779b9u) ^ (std::uint32_t(scene + 1) * 0x27d4eb2du) ^ salt);
            const float intensity = .35f + .65f * sceneEnergy[std::size_t(scene)];
            const float density = std::clamp((.26f + p.density * .74f) * intensity, 0.f, 1.f);
            if (!mutate) {
                pattern.length = ((ti == 2 || ti == 3) && p.complexity > .72f) ? 32 : 16;
                // Never hide an explicitly locked step by shortening its pattern.
                for (int n = pattern.length; n < maxSteps; ++n) if (oldPattern.steps[std::size_t(n)].locked) pattern.length = n + 1;
            }
            for (int i = 0; i < maxSteps; ++i) {
                const auto& old = oldPattern.steps[std::size_t(i)];
                if (old.locked) continue;
                if (mutate && !random.chance(.16f + .35f * p.complexity)) continue;
                Step s;
                s.note = ti == 0 ? 36 : (ti == 1 ? scaleNote(p, 0, 24) : (ti == 5 ? 42 : scaleNote(p, 0, ti == 3 ? 48 : 36)));
                if (i >= pattern.length) { if (!mutate) pattern.steps[std::size_t(i)] = s; continue; }
                const int pos = i % 16;
                const bool downbeat = (i % 4) == 0;
                const bool offbeat = (i % 4) == 2;
                const bool endFill = scene >= 3 && pos >= 13;
                int degree = motif[std::size_t((i / (ti == 3 ? 2 : 1)) % 8)];
                if (scene == 4 || scene == 7) degree = (i % 8 == 0) ? 0 : degree;
                if (scene >= 5 && pos >= 12 && random.chance(p.tension)) degree += 7;
                switch (Instrument(ti)) {
                    case Instrument::Kick:
                        s.active = downbeat || (endFill && random.chance(p.complexity * p.energy * .24f));
                        s.velocity = downbeat ? .86f + .12f * p.energy : .42f;
                        s.accent = pos == 0; break;
                    case Instrument::Rumble:
                        s.active = offbeat && random.chance(.78f + .2f * density);
                        s.velocity = .52f + .20f * p.energy;
                        s.note = scaleNote(p, 0, 24); break;
                    case Instrument::Acid:
                        s.active = (i % 8 == 0 && scene != 7) || random.chance(style.acidDensity * density * (.25f + p.acid * .75f));
                        s.note = scaleNote(p, degree, p.darkness > .8f ? 24 : 36);
                        s.accent = (pos == 3 || pos == 6 || pos == 11 || pos == 14) && random.chance(.35f + .6f * p.acid);
                        s.slide = !downbeat && random.chance(p.acid * (.15f + p.complexity * .35f));
                        s.velocity = s.accent ? .94f : .58f + .24f * random.unit();
                        if (random.chance(.15f + .3f * p.tension)) s.cutoffLock = .20f + .60f * random.unit();
                        break;
                    case Instrument::Hypno:
                        s.active = euclidean(i, style.hypnoPulses + (p.complexity > .8f ? 2 : 0), 16, 1) && random.chance(.56f + density * .44f);
                        s.note = scaleNote(p, (degree % 3) * 2, 48);
                        s.velocity = .54f + .26f * random.unit();
                        s.accent = (i % 8) == 3;
                        s.probability = s.active && !s.accent ? .80f + .2f * intensity : 1.f;
                        break;
                    case Instrument::Metal:
                        s.active = ((pos == 4 || pos == 12) && random.chance(style.metalDensity + .20f))
                            || (!downbeat && random.chance(style.metalDensity * density * p.complexity * .40f));
                        s.note = scaleNote(p, (pos % 3) * 2, 48);
                        s.accent = pos == 4 || pos == 12;
                        s.velocity = s.accent ? .72f : .32f + .25f * random.unit();
                        s.probability = s.accent ? 1.f : .72f + .24f * intensity;
                        break;
                    case Instrument::Hat:
                        s.active = (offbeat && random.chance(.66f + .33f * density))
                            || (i % 2 == 0 && random.chance(style.hatDensity * density))
                            || (i % 2 != 0 && random.chance(p.complexity * density * .40f));
                        s.note = offbeat && scene >= 2 ? 46 : 42;
                        s.accent = offbeat;
                        s.velocity = offbeat ? .68f + .18f * random.unit() : .30f + .24f * random.unit();
                        s.microtiming = (random.unit() - .5f) * .035f;
                        break;
                }
                if (mutate) {
                    // Local transformations retain the phrase and the user's length.
                    if (random.chance(.45f) && !(ti == 0 && downbeat)) s.active = !old.active;
                    else if (random.chance(.5f)) s.active = old.active;
                    s.velocity = std::clamp(old.velocity + (random.unit() - .5f) * .22f, .15f, 1.f);
                }
                pattern.steps[std::size_t(i)] = s;
            }
        }
    }
    if (!mutate) for (int i = 0; i < maxSections; ++i) {
        const int scene = i % patternCount;
        p.scenes[std::size_t(i)] = scene;
        p.energyCurve[std::size_t(i)] = sceneEnergy[std::size_t(scene)];
    }
}

Project makeDemo() {
    Project p;
    p.seed = 303909; p.bpm = 142.f; p.style = Style::Hybrid;
    p.scale = Scale::Phrygian; p.key = 5;
    p.energy = .73f; p.darkness = .74f; p.complexity = .64f;
    p.acid = .78f; p.density = .72f; p.tension = .48f;
    p.swing = .10f; p.sections = 8; p.barsPerSection = 4;
    generate(p);
    return p;
}

GrooveProfile analyzeGroove(const Pattern& pattern) {
    GrooveProfile result;
    int active = 0, offbeats = 0, odd = 0;
    float velocity = 0.f, delayed = 0.f;
    const int length = std::clamp(pattern.length, 1, maxSteps);
    for (int i = 0; i < length; ++i) {
        const auto& step = pattern.steps[std::size_t(i)];
        if (!step.active) continue;
        ++active; velocity += clean(step.velocity, 0.f, 1.f, .8f);
        if (i % 4 == 2) ++offbeats;
        if (i % 2 == 1) { ++odd; delayed += clean(step.microtiming, -.49f, .49f, 0.f); }
    }
    result.density = float(active) / float(length);
    result.meanVelocity = active ? velocity / float(active) : .8f;
    result.offbeat = active ? float(offbeats) / float(active) : 0.f;
    result.swing = odd ? std::clamp(delayed / float(odd), 0.f, .49f) : 0.f;
    return result;
}

void applyGroove(Project& p, const GrooveProfile& supplied) {
    sanitize(p);
    const GrooveProfile groove { clean(supplied.density, 0.f, 1.f, .5f),
        clean(supplied.meanVelocity, 0.f, 1.f, .8f), clean(supplied.offbeat, 0.f, 1.f, .25f),
        clean(supplied.swing, 0.f, .49f, 0.f) };
    // Put timing into each unlocked step. Changing global swing would move locked tracks.
    for (int ti = 0; ti < trackCount; ++ti) {
        auto& track = p.tracks[std::size_t(ti)];
        if (track.locked) continue;
        for (int scene = 0; scene < patternCount; ++scene) {
            auto& pattern = track.patterns[std::size_t(scene)];
            const float originalMean = analyzeGroove(pattern).meanVelocity;
            Random random(p.seed ^ std::uint32_t((ti + 1) * 619 + (scene + 1) * 997));
            for (int i = 0; i < pattern.length; ++i) {
                auto& step = pattern.steps[std::size_t(i)];
                if (step.locked) continue;
                const bool anchor = (ti == 0 && i % 4 == 0) || (ti == 1 && i % 4 == 2);
                if (!anchor && random.chance(.22f)) {
                    const float targetDensity = groove.density * (i % 4 == 2 ? .75f + groove.offbeat : .85f);
                    step.active = random.chance(targetDensity);
                }
                step.velocity = std::clamp(step.velocity + groove.meanVelocity - originalMean, .05f, 1.f);
                if (i % 4 == 2) step.velocity = std::clamp(step.velocity + (groove.offbeat - .25f) * .15f, .05f, 1.f);
                step.microtiming = i % 2 == 1 ? groove.swing : 0.f;
            }
        }
    }
}

std::string serialize(const Project& source) {
    auto p = source; sanitize(p);
    auto root = object();
    set(root, "format", "DARKFORGE"); set(root, "version", schemaVersion);
    set(root, "seed", juce::var(juce::int64(p.seed)));
    setFloat(root, "bpm", p.bpm); setFloat(root, "swing", p.swing); setFloat(root, "master", p.master);
    setFloat(root, "energy", p.energy); setFloat(root, "darkness", p.darkness); setFloat(root, "complexity", p.complexity);
    setFloat(root, "acid", p.acid); setFloat(root, "density", p.density); setFloat(root, "tension", p.tension);
    set(root, "key", p.key); set(root, "scale", int(p.scale)); set(root, "style", int(p.style));
    set(root, "sections", p.sections); set(root, "barsPerSection", p.barsPerSection); set(root, "arrangement", p.arrangement);
    juce::Array<juce::var> scenes, energies, tracks;
    for (int i = 0; i < maxSections; ++i) { scenes.add(p.scenes[std::size_t(i)]); energies.add(double(p.energyCurve[std::size_t(i)])); }
    set(root, "scenes", scenes); set(root, "energyCurve", energies);
    for (const auto& t : p.tracks) {
        auto track = object();
        set(track, "mute", t.mute); set(track, "solo", t.solo); set(track, "locked", t.locked); set(track, "soundLocked", t.soundLocked);
        setFloat(track, "volume", t.volume); setFloat(track, "pan", t.pan); setFloat(track, "tone", t.tone);
        setFloat(track, "decay", t.decay); setFloat(track, "drive", t.drive); setFloat(track, "send", t.send);
        juce::Array<juce::var> patterns;
        for (const auto& pat : t.patterns) {
            auto pattern = object(); set(pattern, "length", pat.length);
            juce::Array<juce::var> steps;
            for (const auto& s : pat.steps) {
                auto step = object();
                set(step, "active", s.active); set(step, "accent", s.accent); set(step, "slide", s.slide); set(step, "locked", s.locked);
                set(step, "note", s.note); setFloat(step, "velocity", s.velocity); setFloat(step, "probability", s.probability);
                setFloat(step, "microtiming", s.microtiming); setFloat(step, "cutoffLock", s.cutoffLock);
                steps.add(step);
            }
            set(pattern, "steps", steps); patterns.add(pattern);
        }
        set(track, "patterns", patterns); tracks.add(track);
    }
    set(root, "tracks", tracks);
    return juce::JSON::toString(root, false, 17).toStdString();
}

bool deserialize(const std::string& json, Project& project, std::string& error) {
    error.clear();
    if (json.size() > std::size_t(maxProjectBytes)) { error = "Project exceeds the 8 MiB safety limit."; return false; }
    if (!juce::CharPointer_UTF8::isValidString(json.data(), int(json.size()))) { error = "Project text is not valid UTF-8."; return false; }
    JsonSyntax syntax {json};
    if (!syntax.valid()) { error = syntax.error; return false; }
    juce::var root;
    const auto parsed = juce::JSON::parse(str(json), root);
    if (parsed.failed()) { error = "Invalid JSON: " + parsed.getErrorMessage().toStdString(); return false; }
    Reader r;
    const auto format = r.property(root, "format", "project");
    if (!format.isString() || format.toString() != "DARKFORGE") { error = "Not a DARKFORGE project."; return false; }
    int version = 0;
    if (!r.integer(root, "version", version, 1, 1000000, "project")) { error = r.error; return false; }
    if (version != schemaVersion) { error = "Unsupported project version " + std::to_string(version) + ". This build supports version 1."; return false; }
    Project p;
    std::int64_t seed = 0;
    int scale = 0, style = 0;
    r.integer(root, "seed", seed, 0, std::numeric_limits<std::uint32_t>::max(), "project"); p.seed = std::uint32_t(seed);
    r.number(root, "bpm", p.bpm, 120.f, 180.f, "project"); r.number(root, "swing", p.swing, 0.f, .49f, "project");
    r.number(root, "master", p.master, 0.f, 1.f, "project"); r.number(root, "energy", p.energy, 0.f, 1.f, "project");
    r.number(root, "darkness", p.darkness, 0.f, 1.f, "project"); r.number(root, "complexity", p.complexity, 0.f, 1.f, "project");
    r.number(root, "acid", p.acid, 0.f, 1.f, "project"); r.number(root, "density", p.density, 0.f, 1.f, "project");
    r.number(root, "tension", p.tension, 0.f, 1.f, "project");
    r.integer(root, "key", p.key, 0, 11, "project"); r.integer(root, "scale", scale, 0, 3, "project");
    r.integer(root, "style", style, 0, 5, "project"); p.scale = Scale(scale); p.style = Style(style);
    r.integer(root, "sections", p.sections, 1, maxSections, "project");
    r.integer(root, "barsPerSection", p.barsPerSection, 1, 16, "project"); r.boolean(root, "arrangement", p.arrangement, "project");
    const auto* scenes = r.array(root, "scenes", maxSections, "project");
    const auto* energies = r.array(root, "energyCurve", maxSections, "project");
    if (scenes != nullptr) for (int i = 0; i < maxSections; ++i) {
        const auto& v = scenes->getReference(i);
        if ((!v.isInt() && !v.isInt64()) || static_cast<juce::int64>(v) < 0 || static_cast<juce::int64>(v) >= patternCount)
            r.fail("project.scenes[" + std::to_string(i) + "]", "expected a scene integer from 0 to 7");
        else p.scenes[std::size_t(i)] = int(v);
    }
    if (energies != nullptr) for (int i = 0; i < maxSections; ++i)
        r.numberValue(energies->getReference(i), p.energyCurve[std::size_t(i)], 0.f, 1.f, "project.energyCurve[" + std::to_string(i) + "]");
    const auto* tracks = r.array(root, "tracks", trackCount, "project");
    if (tracks != nullptr) for (int ti = 0; ti < trackCount; ++ti) {
        const auto& tv = tracks->getReference(ti); auto& t = p.tracks[std::size_t(ti)];
        const auto tp = "project.tracks[" + std::to_string(ti) + "]";
        r.boolean(tv, "mute", t.mute, tp); r.boolean(tv, "solo", t.solo, tp); r.boolean(tv, "locked", t.locked, tp); r.boolean(tv, "soundLocked", t.soundLocked, tp);
        r.number(tv, "volume", t.volume, 0.f, 1.f, tp); r.number(tv, "pan", t.pan, -1.f, 1.f, tp);
        r.number(tv, "tone", t.tone, 0.f, 1.f, tp); r.number(tv, "decay", t.decay, 0.f, 1.f, tp);
        r.number(tv, "drive", t.drive, 0.f, 1.f, tp); r.number(tv, "send", t.send, 0.f, 1.f, tp);
        const auto* patterns = r.array(tv, "patterns", patternCount, tp);
        if (patterns == nullptr) continue;
        for (int pi = 0; pi < patternCount; ++pi) {
            const auto& pv = patterns->getReference(pi); auto& pattern = t.patterns[std::size_t(pi)];
            const auto pp = tp + ".patterns[" + std::to_string(pi) + "]";
            r.integer(pv, "length", pattern.length, 1, maxSteps, pp);
            const auto* steps = r.array(pv, "steps", maxSteps, pp);
            if (steps == nullptr) continue;
            for (int si = 0; si < maxSteps; ++si) {
                const auto& sv = steps->getReference(si); auto& step = pattern.steps[std::size_t(si)];
                const auto sp = pp + ".steps[" + std::to_string(si) + "]";
                r.boolean(sv, "active", step.active, sp); r.boolean(sv, "accent", step.accent, sp);
                r.boolean(sv, "slide", step.slide, sp); r.boolean(sv, "locked", step.locked, sp);
                r.integer(sv, "note", step.note, 0, 127, sp); r.number(sv, "velocity", step.velocity, 0.f, 1.f, sp);
                r.number(sv, "probability", step.probability, 0.f, 1.f, sp); r.number(sv, "microtiming", step.microtiming, -.49f, .49f, sp);
                r.number(sv, "cutoffLock", step.cutoffLock, -1.f, 1.f, sp);
                if (step.cutoffLock < 0.f && step.cutoffLock != -1.f) r.fail(sp + ".cutoffLock", "expected -1 (no lock) or a value from 0 to 1");
            }
        }
    }
    if (!r.error.empty()) { error = r.error; return false; }
    project = p;
    return true;
}

bool saveProject(const std::string& path, const Project& project, std::string& error) {
    error.clear();
    if (path.empty()) { error = "Choose a project filename."; return false; }
    const juce::File target(str(path));
    if (target.isDirectory()) { error = "The project path is a directory."; return false; }
    const auto directory = target.getParentDirectory().createDirectory();
    if (directory.failed()) { error = "Cannot create project directory: " + directory.getErrorMessage().toStdString(); return false; }
    juce::TemporaryFile temp(target);
    const auto payload = serialize(project);
    {
        auto stream = temp.getFile().createOutputStream();
        if (!stream || !stream->openedOk()) { error = "Cannot open the temporary project file."; return false; }
        if (!stream->write(payload.data(), payload.size())) { error = "Cannot write project data (check free disk space)."; return false; }
        stream->flush();
        if (stream->getStatus().failed()) { error = "Cannot flush project data: " + stream->getStatus().getErrorMessage().toStdString(); return false; }
    }
    if (target.existsAsFile()) {
        const auto backup = target.getSiblingFile(target.getFileName() + ".bak");
        juce::TemporaryFile backupTemp(backup);
        if (!target.copyFileTo(backupTemp.getFile()) || !backupTemp.overwriteTargetFileWithTemporary()) {
            error = "Cannot preserve the previous version as .bak; the original project was left unchanged."; return false;
        }
    }
    if (!temp.overwriteTargetFileWithTemporary()) { error = "Cannot replace the project file. Check file permissions or whether another application has it open."; return false; }
    return true;
}

bool loadProject(const std::string& path, Project& project, std::string& error) {
    error.clear();
    if (path.empty()) { error = "Choose a project file to open."; return false; }
    const juce::File file(str(path));
    if (!file.existsAsFile()) { error = "Project file does not exist: " + path; return false; }
    if (file.getSize() > maxProjectBytes) { error = "Project exceeds the 8 MiB safety limit."; return false; }
    juce::MemoryBlock data;
    if (!file.loadFileAsData(data)) { error = "Could not read the project file."; return false; }
    const std::string json(static_cast<const char*>(data.getData()), data.getSize());
    return deserialize(json, project, error);
}
} // namespace darkforge
