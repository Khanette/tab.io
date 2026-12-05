#pragma once

#include "../model/AiTabComposer.h"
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

class AiFillDialogComponent : public juce::Component,
                              private juce::Timer {
public:
    struct HostBridge {
        std::function<const Song&()> getLiveSong;
        std::function<int()> getActiveTrackIndex;
        std::function<void(int& outStartM, int& outEndM, bool& outHasSelection)> getSelectionRange;
        std::function<juce::Image()> captureScoreSnapshot;
        std::function<void(int trackIndex,
                           int appendNewMeasuresCount,
                           const std::vector<std::pair<int, Measure>>& filledMeasures,
                           const juce::String& summaryText)> applyMeasures;
        std::function<void(int startMeasure)> playFromMeasure;
        std::function<void()> stopPlayback;
        std::function<bool()> isPlaying;
        std::function<void()> undoLastEdit;
        std::function<void()> closeWindow;
    };

    explicit AiFillDialogComponent(HostBridge hostBridge);
    ~AiFillDialogComponent() override;

    // Called by MainComponent whenever the user edits the tab or switches track while this window is open
    void refreshFromLiveSong(bool syncRangeFromSelection = false);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateModeControls();
    void updateProviderControls();
    void setControlsEnabled(bool enabled);
    void startFetchModels();
    void startGeneration(bool isRegenerate);
    void applyLatestResult();
    void updatePlayButtonState();
    juce::String buildContextSummary() const;

    HostBridge host;
    int trackIndex = 0;
    std::vector<int> detectedEmptyMeasures;

    // Preserved pre-AI context so "Tekrar Uret" cleanly generates a fresh take on the SAME gap!
    bool hasRegenContext = false;
    Song preAiSongBackup;
    int lastRunTrackIndex = 0;
    int lastRunAppendCount = 0;
    std::vector<int> lastRunTargets;

    juce::Label titleLabel;
    juce::Label contextSummaryLabel;

    juce::Label providerLabel;
    juce::ComboBox providerCombo;

    juce::Label modeLabel;
    juce::ComboBox modeCombo;
    juce::Slider startMeasureSlider;
    juce::Label rangeDashLabel;
    juce::Slider endMeasureSlider;
    juce::ComboBox appendCountCombo;

    juce::Label styleLabel;
    juce::ComboBox styleCombo;

    juce::Label promptLabel;
    juce::TextEditor promptEditor;

    juce::Label modelLabel;
    juce::ComboBox modelCombo;
    juce::TextButton fetchModelsBtn { "Modelleri Getir" };

    juce::Label endpointLabel;
    juce::TextEditor endpointEditor;
    juce::TextEditor customModelEditor;

    juce::Label creativityLabel;
    juce::Slider creativitySlider;

    juce::ToggleButton visionToggle   { "Send score image (Gemini Vision - sees written notes)" };
    juce::ToggleButton tracksToggle   { "Reference other tracks (match bass / rhythm harmony)" };
    juce::ToggleButton autoApplyToggle{ "Auto-apply to tab when generated (you can edit while open)" };

    juce::Label apiKeyLabel;
    juce::TextEditor apiKeyEditor;

    juce::TextEditor resultBox;
    juce::Label statusLabel;

    juce::TextButton generateBtn   { "Fill with AI" };
    juce::TextButton regenBtn      { "Regenerate" };
    juce::TextButton playPreviewBtn{ "Play" };
    juce::TextButton undoBtn       { "Geri Al" };
    juce::TextButton applyBtn      { "Uygula" };
    juce::TextButton closeBtn      { "Kapat" };

    // Background worker (generation or model fetching)
    std::unique_ptr<std::thread> workerThread;
    std::atomic<bool> isGenerating { false };
    std::atomic<bool> isFetchingModels { false };
    std::atomic<bool> workerFinished { false };
    std::atomic<bool> fetchFinished { false };
    int pendingAppendCount = 0;
    int pendingTargetTrack = 0;
    int animTick = 0;
    bool lastPlayingState = false;

    juce::CriticalSection resultLock;
    AiTabComposer::Result latestResult;
    juce::StringArray fetchedModels;
    juce::String fetchError;
};

} // namespace notate
