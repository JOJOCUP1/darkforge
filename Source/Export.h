#pragma once
#include "Model.h"
#include <atomic>
#include <string>
namespace darkforge {
struct ExportOptions {
    int sampleRate = 48000, bits = 24, bars = 16, scene = 0;
    bool float32 = false, stems = false;
};
struct ExportReport {
    double seconds = 0, renderSeconds = 0, peakDb = -120, rmsDb = -120;
    std::uint64_t frames = 0, clippedSamples = 0;
    std::string error;
};
bool exportAudio(const Project&, const std::string& path, const ExportOptions&, ExportReport&,
                 std::atomic<float>* progress = nullptr, std::atomic<bool>* cancel = nullptr);
}
