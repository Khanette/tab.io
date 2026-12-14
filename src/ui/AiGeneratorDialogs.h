#pragma once

#include "../model/AiTabComposer.h"
#include "../model/ScaleLibrary.h"
#include "../model/TabModel.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace notate {

struct AiGenHostBridge {
    std::function<const Song&()> getLiveSong;
    std::function<int()> getActiveTrackIndex;
    std::function<void(int& outStartM, int& outEndM, bool& outHasSelection)> getSelectionRange;
    std::function<void(int trackIndex,
                       int appendNewMeasuresCount,
                       const std::vector<std::pair<int, Measure>>& filledMeasures,
                       int rootPc,
                       int scaleIndex,
                       bool syncFretboardScale,
                       const juce::String& summaryText)> applyGeneratedMeasures;
    std::function<void(int startMeasure)> playFromMeasure;
    std::function<void()> stopPlayback;
    std::function<bool()> isPlaying;
    std::function<void()> undoLastEdit;
    std::function<void()> closeWindow;
};

// ============================================================================
// AI RIFF GENERATOR DIALOG (Guitar / Bass / Oud + Companion Track Sync)
// ============================================================================
class AiRiffDialogComponent : public juce::Component,
                              private juce::Timer {
public:
    explicit AiRiffDialogComponent(AiGenHostBridge hostBridge);
    ~AiRiffDialogComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void populateScaleAndStyleCombos();
    void updateProviderControls();
    void updateRangeAndCompanionSummary();
    void setControlsEnabled(bool enabled);
    void startFetchModels();
    void startGeneration(bool isRegenerate);
    void updatePlayButtonState();
    std::vector<int> resolveTargetMeasures(int& outAppendCount) const;

    AiGenHostBridge host;
    int trackIndex = 0;

    bool hasRegenContext = false;
    Song preGenSongBackup;
    int lastRunTrackIndex = 0;
    int lastRunAppendCount = 0;
    std::vector<int> lastRunTargets;

    juce::Label titleLabel;
    juce::Label trackInfoBadge;

    juce::Label providerLbl;
    juce::ComboBox providerCombo;

    juce::Label keyScaleLbl;
    juce::ComboBox keyCombo;
    juce::ComboBox scaleCombo;

    juce::Label styleLbl;
    juce::ComboBox styleCombo;

    juce::Label densityLbl;
    juce::ComboBox densityCombo;

    juce::Label rangeLbl;
    juce::ComboBox rangeModeCombo;
    juce::Slider startBarSlider;
    juce::Label dashLbl;
    juce::Slider endBarSlider;
    juce::ComboBox appendCountCombo;

    juce::ToggleButton followCompanionToggle;
    juce::Label companionBadge;
    juce::ToggleButton syncScaleToggle;

    juce::Label promptLbl;
    juce::TextEditor promptEditor;

    juce::Label modelLbl;
    juce::ComboBox modelCombo;
    juce::TextButton fetchModelsBtn;

    juce::Label endpointLbl;
    juce::TextEditor endpointEditor;
    juce::TextEditor customModelEditor;

    juce::Label apiKeyLbl;
    juce::TextEditor apiKeyEditor;

    juce::TextEditor resultBox;
    juce::Label statusLabel;

    juce::TextButton generateBtn;
    juce::TextButton regenBtn;
    juce::TextButton playBtn;
    juce::TextButton undoBtn;
    juce::TextButton closeBtn;

    std::unique_ptr<std::thread> workerThread;
    std::atomic<bool> isWorking { false };
    std::atomic<bool> isFetchingModels { false };
    std::atomic<bool> workDone { false };
    std::atomic<bool> fetchDone { false };
    int pendingAppendCount = 0;
    int pendingTrackIndex = 0;
    int pendingRootPc = 4;
    int pendingScaleIndex = 1;
    AiTabComposer::Result latestResult;
    juce::StringArray fetchedModels;
    juce::String fetchError;
};

// ============================================================================
// AI STRUM & CHORD PROGRESSION GENERATOR DIALOG
// ============================================================================
class AiStrumDialogComponent : public juce::Component,
                               private juce::Timer {
public:
    explicit AiStrumDialogComponent(AiGenHostBridge hostBridge);
    ~AiStrumDialogComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void populateScaleCombo();
    void updateProviderControls();
    void updateRangeSummary();
    void setControlsEnabled(bool enabled);
    void startFetchModels();
    void startGeneration(bool isRegenerate);
    void updatePlayButtonState();
    std::vector<int> resolveTargetMeasures(int& outAppendCount) const;

    AiGenHostBridge host;
    int trackIndex = 0;

    bool hasRegenContext = false;
    Song preGenSongBackup;
    int lastRunTrackIndex = 0;
    int lastRunAppendCount = 0;
    std::vector<int> lastRunTargets;

    juce::Label titleLabel;
    juce::Label trackInfoBadge;

    juce::Label providerLbl;
    juce::ComboBox providerCombo;

    juce::Label keyScaleLbl;
    juce::ComboBox keyCombo;
    juce::ComboBox scaleCombo;

    juce::Label vibeLbl;
    juce::ComboBox vibeCombo;

    juce::Label customChordsLbl;
    juce::TextEditor customChordsEditor;

    juce::Label patternLbl;
    juce::ComboBox patternCombo;
    juce::ComboBox chordRateCombo;

    juce::Label voicingLbl;
    juce::ComboBox voicingCombo;
    juce::ComboBox strumSpeedCombo;

    juce::Label rangeLbl;
    juce::ComboBox rangeModeCombo;
    juce::Slider startBarSlider;
    juce::Label dashLbl;
    juce::Slider endBarSlider;
    juce::ComboBox appendCountCombo;

    juce::ToggleButton followCompanionToggle;
    juce::Label companionBadge;
    juce::ToggleButton showDiagramsToggle;
    juce::ToggleButton syncScaleToggle;

    juce::Label promptLbl;
    juce::TextEditor promptEditor;

    juce::Label modelLbl;
    juce::ComboBox modelCombo;
    juce::TextButton fetchModelsBtn;

    juce::Label endpointLbl;
    juce::TextEditor endpointEditor;
    juce::TextEditor customModelEditor;

    juce::Label apiKeyLbl;
    juce::TextEditor apiKeyEditor;

    juce::TextEditor resultBox;
    juce::Label statusLabel;

    juce::TextButton generateBtn;
    juce::TextButton regenBtn;
    juce::TextButton playBtn;
    juce::TextButton undoBtn;
    juce::TextButton closeBtn;

    std::unique_ptr<std::thread> workerThread;
    std::atomic<bool> isWorking { false };
    std::atomic<bool> isFetchingModels { false };
    std::atomic<bool> workDone { false };
    std::atomic<bool> fetchDone { false };
    int pendingAppendCount = 0;
    int pendingTrackIndex = 0;
    int pendingRootPc = 4;
    int pendingScaleIndex = 1;
    AiTabComposer::Result latestResult;
    juce::StringArray fetchedModels;
    juce::String fetchError;
};

} // namespace notate
