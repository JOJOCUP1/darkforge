#pragma once
#include "Model.h"
#include <atomic>
#include <array>
#include <memory>

namespace darkforge {
// One UI producer, one audio consumer. Ownership changes only at block boundaries.
class ProjectMailbox {
public:
    explicit ProjectMailbox(const Project& p) { slots.fill(p); }
    void publish(const Project& p) noexcept { slots[back] = p; back = middle.exchange(back | 4, std::memory_order_acq_rel) & 3; }
    const Project& read() noexcept {
        if ((middle.load(std::memory_order_acquire) & 4) != 0)
            front = middle.exchange(front, std::memory_order_acq_rel) & 3;
        return slots[front];
    }
private:
    std::array<Project, 3> slots;
    std::atomic<int> middle { 1 };
    int front = 0, back = 2;
};
struct EngineMetrics {
    std::atomic<int> step { 0 }, scene { 0 }, bar { 0 }, section { 0 };
    std::atomic<float> peak { 0 }, rms { 0 };
    std::array<std::atomic<float>, trackCount> trackPeak {};
};
class Engine {
public:
    Engine();
    ~Engine();
    void prepare(double sampleRate);
    void reset() noexcept;
    void render(const Project&, float* left, float* right, int frames, bool playing,
                int requestedScene = 0, int stem = -1) noexcept;
    EngineMetrics metrics;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
