#pragma once

#include "../audio/AudioEngine.h"
#include "../model/TabModel.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <memory>
#include <thread>

namespace notate {

class WavExportDialogComponent : public juce::Component,
                                 private juce::Timer {
public:
    WavExportDialogComponent(AudioEngine& engine,
                             const Song& songRef,
                             std::function<void(const juce::File&, const WavExportResult&)> onExportFinished = {});
    ~WavExportDialogComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void browseOutputFile();
    void startExport();
    void cancelExport();
    void setControlsEnabled(bool enabled);
    juce::String buildVstSummaryText() const;

    AudioEngine& audioEngine;
    Song songSnapshot;
    std::function<void(const juce::File&, const WavExportResult&)> finishedCallback;

    juce::Label titleLabel;
    juce::Label vstSummaryLabel;

    juce::Label fileLabel;
    juce::TextEditor filePathEditor;
    juce::TextButton browseBtn { "Gozat..." };

    juce::Label sampleRateLabel;
    juce::ComboBox sampleRateCombo;

    juce::Label bitDepthLabel;
    juce::ComboBox bitDepthCombo;

    juce::Label modeLabel;
    juce::ComboBox modeCombo;

    juce::Label rangeLabel;
    juce::ComboBox rangeCombo;
    juce::Slider startMeasureSlider;
    juce::Slider endMeasureSlider;
    juce::Label rangeDashLabel;

    juce::Label tailLabel;
    juce::Slider tailSlider;

    juce::ToggleButton normalizeToggle { "Ses seviyesini normalize et (-0.5 dB peak)" };
    juce::ToggleButton metronomeToggle { "Metronom tik sesini WAV dosyasina dahil et" };

    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label statusLabel;

    juce::TextButton exportBtn { "WAV Olarak Disa Aktar" };
    juce::TextButton revealBtn { "Klasorde Goster" };
    juce::TextButton closeBtn { "Kapat" };

    std::unique_ptr<juce::FileChooser> fileChooser;

    // Background render thread state
    std::unique_ptr<std::thread> workerThread;
    std::atomic<bool> isRendering { false };
    std::atomic<bool> workerFinished { false };
    std::atomic<bool> cancelFlag { false };
    std::atomic<double> atomicProgress { 0.0 };

    juce::CriticalSection phaseLock;
    juce::String latestPhaseText;
    WavExportResult latestResult;
    juce::File lastExportedFile;
};

} // namespace notate
