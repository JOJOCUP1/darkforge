#include "Export.h"
#include "Model.h"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <cwchar>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
void ensureParent(const std::filesystem::path& path) {
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
}
std::string pathUtf8(const std::filesystem::path& path) {
    const auto encoded = path.u8string();
    return { encoded.begin(), encoded.end() };
}
std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

int runCli(const std::vector<std::string>& args) {
    using namespace darkforge;
    try {
        if (args.size() < 3) {
            std::cout << "DARKFORGE offline utility\n"
                      << "  darkforge_cli --demo <project.darkforge> [style] [seed]\n"
                      << "  darkforge_cli --render <output.wav> [bars=16] [input.darkforge] [--master-only]\n"
                      << "Styles: Hypnotic, Raw, Acid, Industrial, Hard, Hybrid. Seed: unsigned 32-bit integer.\n"
                      << "Render produces a 48 kHz/24-bit master, six stems and a project snapshot.\n";
            return args.size() == 1 ? 0 : 2;
        }
        const std::string command = args[1];
        const auto path = std::filesystem::path(std::u8string(args[2].begin(), args[2].end()));
        ensureParent(path);
        auto project = makeDemo();
        std::string error;
        if (command == "--demo") {
            if (args.size() > 5) throw std::runtime_error("Use --demo <project.darkforge> [style] [seed].");
            if (args.size() > 3) {
                const auto requested = lower(args[3]);
                int style = -1;
                for (std::size_t index = 0; index < styleNames.size(); ++index)
                    if (requested == lower(styleNames[index])) style = static_cast<int>(index);
                if (style < 0) throw std::runtime_error("Unknown style. Choose Hypnotic, Raw, Acid, Industrial, Hard or Hybrid.");
                project.style = static_cast<Style>(style);
                project.arrangement = true;
                if (args.size() > 4) {
                    std::uint32_t seed = 0;
                    const auto& value = args[4];
                    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), seed);
                    if (parsed.ec != std::errc {} || parsed.ptr != value.data() + value.size())
                        throw std::runtime_error("Seed must be an integer from 0 to 4294967295.");
                    project.seed = seed;
                }
                generate(project);
            }
            if (!saveProject(pathUtf8(path), project, error)) throw std::runtime_error(error);
            std::cout << "Saved original demo: " << pathUtf8(path) << " | Style: "
                      << styleNames[static_cast<int>(project.style)] << " | Seed: " << project.seed << '\n';
            return 0;
        }
        if (command == "--render") {
            ExportOptions options;
            std::size_t positionalEnd = args.size();
            options.stems = true;
            if (args.size() > 3 && args.back() == "--master-only") { options.stems = false; --positionalEnd; }
            if (positionalEnd > 5) throw std::runtime_error("Use --render <output.wav> [bars] [input.darkforge] [--master-only].");
            if (positionalEnd > 3) {
                std::size_t consumed = 0;
                const std::string value = args[3];
                options.bars = std::stoi(value, &consumed);
                if (consumed != value.size()) throw std::runtime_error("Bars must be an integer.");
            }
            if (positionalEnd > 4 && !loadProject(args[4], project, error)) throw std::runtime_error(error);
            ExportReport report;
            if (!exportAudio(project, pathUtf8(path), options, report)) throw std::runtime_error(report.error);
            auto projectPath = path; projectPath.replace_extension(".darkforge");
            if (!saveProject(pathUtf8(projectPath), project, error)) throw std::runtime_error(error);
            std::cout << std::fixed << std::setprecision(3)
                      << (options.stems ? "Rendered master and six stems: " : "Rendered master: ") << pathUtf8(path) << '\n'
                      << "Frames: " << report.frames << " | Duration: " << report.seconds
                      << " s | Render: " << report.renderSeconds << " s\n"
                      << "Sample peak: " << report.peakDb << " dBFS | RMS: " << report.rmsDb
                      << " dBFS | Samples at/over full scale: " << report.clippedSamples << '\n'
                      << "Project: " << pathUtf8(projectPath) << '\n';
            return 0;
        }
        throw std::runtime_error("Unknown command. Use --demo or --render.");
    } catch (const std::exception& error) {
        std::cerr << "DARKFORGE: " << error.what() << '\n';
        return 1;
    }
}
}

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv) {
    try {
        std::vector<std::string> args;
        args.reserve(static_cast<std::size_t>(argc));
        for (int index = 0; index < argc; ++index) {
            const auto length = static_cast<int>(std::wcslen(argv[index]));
            if (length == 0) { args.emplace_back(); continue; }
            const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[index], length, nullptr, 0, nullptr, nullptr);
            if (size <= 0) throw std::runtime_error("Cannot decode a Unicode command-line argument.");
            std::string encoded(static_cast<std::size_t>(size), '\0');
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[index], length, encoded.data(), size, nullptr, nullptr) != size)
                throw std::runtime_error("Cannot decode a Unicode command-line argument.");
            args.push_back(std::move(encoded));
        }
        return runCli(args);
    } catch (const std::exception& error) {
        std::cerr << "DARKFORGE: " << error.what() << '\n';
        return 1;
    }
}
#else
int main(int argc, char** argv) {
    return runCli(std::vector<std::string>(argv, argv + argc));
}
#endif
