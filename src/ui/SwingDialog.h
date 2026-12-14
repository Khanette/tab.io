#pragma once

#include "../model/TabModel.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace notate {

struct SwingSettings {
    // 0 = Selected Notes Only (exact beat selection), 1 = Bar Range (Active Track),
    // 2 = Current Measure Only, 3 = Active Track (All Bars),
    // 4 = All Tracks (Bar Range), 5 = Entire Song (All Tracks)
    int scopeMode = 0;
    int startMeasure = 0;
    int endMeasure = 0;
    int subdivision = 8;          // 8 = 8th-Note Swing, 16 = 16th-Note Swing
    float swingRatioPct = 66.5f;  // 50.0% (Straight) .. 75.0% (Heavy Dotted Shuffle)
    int upbeatVelocityDelta = -6; // -20 .. +20 velocity feel on swung off-beats
    bool autoGrooveGate = true;   // Lengthen on-beat & tighten off-beat cleanly
    bool skipWrittenTriplets = true;
};

class SwingGridVisualizer : public juce::Component {
public:
    SwingGridVisualizer() = default;

    void setParams(int subDiv, float ratioPct, int upbeatVelDelta, double tempoBpm);
    void paint(juce::Graphics& g) override;

private:
    int subdivision = 8;
    float swingRatioPct = 66.5f;
    int upbeatVel = -6;
    double bpm = 120.0;
};

class SwingDialogComponent : public juce::Component,
                             private juce::Timer {
public:
    SwingDialogComponent(Song& songRef,
                         int activeTrackIdx,
                         int selStartM,
                         int selStartB,
                         int selEndM,
                         int selEndB,
                         bool hasSelection,
                         std::function<void(const juce::String& statusMsg)> onAppliedCallback,
                         std::function<void(int startMeasure)> onPlayFromMeasureCallback,
                         std::function<void()> onStopPlaybackCallback,
                         std::function<bool()> isPlayingCallback);
    ~SwingDialogComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    static int applySwingToSong(Song& song,
                                int activeTrackIdx,
                                int selStartM,
                                int selStartB,
                                int selEndM,
                                int selEndB,
                                const SwingSettings& cfg,
                                bool resetToStraight,
                                int& outTracksTouched,
                                int& outMeasuresTouched);

private:
    void timerCallback() override;
    void applyPreset(int presetId);
    void updateSubdivisionButtons();
    void updateScopeControls();
    void updateTargetSummary();
    void updatePlayBtn();
    void runAction(bool resetToStraight);
    SwingSettings gatherSettings() const;

    Song& song;
    int activeTrackIndex = 0;
    int selStartMeasure = 0;
    int selStartBeat = 0;
    int selEndMeasure = 0;
    int selEndBeat = 0;
    bool hasInitialSelection = false;
    int activeSubdivision = 8;

    std::function<void(const juce::String&)> onApplied;
    std::function<void(int)> onPlayFromMeasure;
    std::function<void()> onStopPlayback;
    std::function<bool()> isPlayingFn;

    juce::Label titleLabel;
    juce::Label subtitleLabel;

    juce::Label presetLbl;
    juce::ComboBox presetCombo;

    juce::Label scopeLbl;
    juce::ComboBox scopeCombo;
    juce::Label barRangeLbl;
    juce::Slider startBarSlider;
    juce::Label dashLbl;
    juce::Slider endBarSlider;

    juce::Label subDivLbl;
    juce::TextButton sub8Btn;
    juce::TextButton sub16Btn;

    SwingGridVisualizer visualizer;

    juce::Label ratioLbl;
    juce::Slider ratioSlider;

    juce::Label accentLbl;
    juce::Slider accentSlider;

    juce::ToggleButton autoGateToggle;
    juce::ToggleButton skipTripletsToggle;

    juce::Label summaryBadge;
    juce::Label feedbackLabel;

    juce::TextButton playBtn;
    juce::TextButton applyBtn;
    juce::TextButton resetBtn;
    juce::TextButton closeBtn;
};

} // namespace notate
