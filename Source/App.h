#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Export.h"
#include <thread>
#include <vector>
#include <functional>

namespace darkforge {
class ForgeLook final : public juce::LookAndFeel_V4 {
public:
    ForgeLook();
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawLinearSlider(juce::Graphics&, int,int,int,int,float,float,float, juce::Slider::SliderStyle,juce::Slider&) override;
};
class ForgeApp;
class PatternView final : public juce::Component {
public:
    explicit PatternView(ForgeApp& a): app(a) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    bool piano = false;
private:
    ForgeApp& app;
    void edit(const juce::MouseEvent&, bool);
};
class EnergyView final : public juce::Component {
public:
    explicit EnergyView(ForgeApp& a): app(a) {}
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
private:
    ForgeApp& app;
    void edit(const juce::MouseEvent&);
};
class ForgeApp final : public juce::Component, private juce::Timer,
    private juce::AudioIODeviceCallback, private juce::MidiInputCallback {
public:
    ForgeApp();
    ~ForgeApp() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    void checkpoint();
    void changed();
    void syncControls();
    void selectStep(int track, int step);
    void smokeTest(const juce::File& folder);
    void finishSmokeTest(const juce::File& folder);
    Project project;
    Engine engine;
    int selectedTrack = 2, selectedStep = 0, editScene = 0, page = 0;
    std::atomic<bool> playing { false };
    std::atomic<int> requestedScene { 0 };
    std::string status = "READY  /  Original synthesis. Local procedural generation.";
private:
    friend class PatternView;
    friend class EnergyView;
    ForgeLook look;
    ProjectMailbox mailbox;
    PatternView grid;
    EnergyView curve;
    juce::AudioDeviceManager devices;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::DialogWindow> audioDialog;
    std::vector<Project> undoStack, redoStack;
    juce::File currentFile, recoveryFile;
    bool updating = false, dirty = false;
    std::uint64_t timerTicks = 0;
    std::atomic<float> audioPeak {0};
    std::array<float, 2048> scratchL {}, scratchR {};
    juce::TextButton play {"PLAY"}, stop {"STOP"}, panic {"PANIC"}, save {"SAVE"}, open {"OPEN"}, recover {"RECOVER"};
    juce::TextButton undo {"UNDO"}, redo {"REDO"}, audio {"AUDIO / MIDI"}, help {"GUIDE"};
    juce::TextButton generateButton {"GENERATE"}, mutateButton {"MUTATE"}, dnaButton {"GROOVE DNA"};
    juce::TextButton pianoButton {"PIANO"}, clearButton {"CLEAR"}, duplicate {"COPY TO NEXT"};
    juce::TextButton exportButton {"EXPORT WAV"}, cancelExport {"CANCEL"};
    juce::ToggleButton arrange {"FOLLOW ARRANGEMENT"}, stems {"Include stems"}, active {"ON"}, accent {"ACCENT"}, slide {"SLIDE"}, stepLock {"LOCK STEP"}, soundLock {"LOCK SOUND"};
    juce::ToggleButton recordMidi {"MIDI STEP REC"};
    juce::TextButton learnA {"LEARN A"}, learnB {"LEARN B"};
    juce::ComboBox style, key, scale, length, pages, sections, barsPerSection, sampleRate, bitDepth;
    juce::TextEditor seed;
    juce::Slider bpm, master, energy, darkness, complexity, acid, density, tension, swing;
    juce::Slider note, velocity, probability, microtiming, cutoffLock;
    juce::Slider tone, decay, drive, send, volume, pan, macroA, macroB, exportBars;
    std::array<juce::TextButton, patternCount> sceneButtons;
    std::vector<std::unique_ptr<juce::Label>> labels;
    std::thread exportThread;
    std::atomic<float> exportProgress { 0 };
    std::atomic<bool> exporting { false }, exportDone { false }, exportCancel { false };
    ExportReport exportReport;
    std::string exportPath;
    int learnTarget = 0, ccA = 74, ccB = 71;
    struct MidiEvent { int type = 0, a = 0, b = 0; };
    std::array<MidiEvent, 256> midiQueue {};
    std::atomic<unsigned> midiWrite {0}, midiRead {0}, midiDropped {0};
    void timerCallback() override;
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage&) override;
    void configureSlider(juce::Slider&, double min, double max, double step, std::function<void(double)>);
    void configureButton(juce::Button&, std::function<void()>);
    void configureCombo(juce::ComboBox&, const juce::StringArray&, std::function<void(int)>);
    void caption(juce::Component&, const juce::String&);
    void doUndo(bool redo);
    void chooseOpen();
    void chooseSave();
    void load(const juce::File&);
    void showAudio();
    void showGuide();
    void startExport();
    void startExportTo(const juce::File&);
    void updateStep(std::function<void(Step&)>);
};
}


