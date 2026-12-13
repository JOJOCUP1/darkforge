#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace darkforge {
inline constexpr int trackCount = 6, patternCount = 8, maxSteps = 64, maxSections = 32;
enum class Instrument : int { Kick, Rumble, Acid, Hypno, Metal, Hat };
enum class Style : int { Hypnotic, Raw, Acid, Industrial, Hard, Hybrid };
enum class Scale : int { Minor, Phrygian, Dorian, MinorPentatonic };
inline constexpr std::array<const char*, trackCount> trackNames { "KICK", "RUMBLE", "ACID", "HYPNO", "METAL", "HATS" };
inline constexpr std::array<const char*, 6> styleNames { "Hypnotic", "Raw", "Acid", "Industrial", "Hard", "Hybrid" };
struct Step {
    bool active = false, accent = false, slide = false, locked = false;
    int note = 36;
    float velocity = .8f, probability = 1.f, microtiming = 0.f, cutoffLock = -1.f;
    bool operator==(const Step&) const = default;
};
struct Pattern {
    int length = 16;
    std::array<Step, maxSteps> steps {};
    bool operator==(const Pattern&) const = default;
};
struct Track {
    bool mute = false, solo = false, locked = false, soundLocked = false;
    float volume = .7f, pan = 0.f, tone = .5f, decay = .45f, drive = .2f, send = .12f;
    std::array<Pattern, patternCount> patterns {};
    bool operator==(const Track&) const = default;
};
struct Project {
    std::uint32_t seed = 303909;
    float bpm = 142.f, swing = .12f, master = .72f;
    float energy = .65f, darkness = .7f, complexity = .5f, acid = .65f, density = .6f, tension = .35f;
    int key = 0;
    Scale scale = Scale::Minor;
    Style style = Style::Hybrid;
    int sections = 8, barsPerSection = 4;
    bool arrangement = false;
    std::array<int, maxSections> scenes {};
    std::array<float, maxSections> energyCurve {};
    std::array<Track, trackCount> tracks {};
    bool operator==(const Project&) const = default;
};
struct GrooveProfile { float density = 0, meanVelocity = .8f, offbeat = 0, swing = 0; };
Project makeDemo();
void sanitize(Project&) noexcept;
void generate(Project&, bool mutate = false);
GrooveProfile analyzeGroove(const Pattern&);
void applyGroove(Project&, const GrooveProfile&);
std::string serialize(const Project&);
bool deserialize(const std::string&, Project&, std::string& error);
bool saveProject(const std::string& path, const Project&, std::string& error);
bool loadProject(const std::string& path, Project&, std::string& error);
}
