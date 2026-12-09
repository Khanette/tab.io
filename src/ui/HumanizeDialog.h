#pragma once

#include "../model/TabModel.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace notate {

struct HumanizeSettings {
    int scopeMode = 0;            // 0 = Selected Measures, 1 = Current Measure, 2 = Active Track, 3 = All Tracks (Selected), 4 = Entire Song
    float velocityAmount = 12.0f; // +- velocity jitter (0..30)
    float grooveAccentPct = 40.0f;// Beat/backbeat accent & off-beat softening (0..100%)
    float timingJitterMs = 12.0f; // +- micro-timing jitter in ms (0..35)
    float pocketBiasMs = 2.0f;    // Rush (-15) .. Laid-back (+15) ms
    float gateVarPct = 8.0f;      // +- note duration/gate variation (0..25%)
    float chordSpreadMs = 6.0f;   // Per-string micro-spread on chords (0..18 ms)
    bool preserveLegato = true;   // Keep H/P, slides, and tied notes clean
};

class HumanizeDialogComponent : public juce::Component {
public:
    HumanizeDialogComponent(Song& songRef,
                            int activeTrackIdx,
                            int selStartMeasure,
                            int selEndMeasure,
                            bool hasSelection,
                            std::function<void(const juce::String& statusMsg)> onAppliedCallback);

    void paint(juce::Graphics& g) override;
    void resized() override;

    static int applyHumanizeToSong(Song& song,
                                   int activeTrackIdx,
                                   int selStartM,
                                   int selEndM,
                                   const HumanizeSettings& cfg,
                                   bool resetOnly,
                                   int& outTracksTouched,
                                   int& outMeasuresTouched);

private:
    void applyPreset(int presetId);
    void updateTargetSummary();
    void runAction(bool resetOnly);
    HumanizeSettings gatherSettings() const;

    Song& song;
    int activeTrackIndex = 0;
    int selStartM = 0;
    int selEndM = 0;
    bool hasInitialSelection = false;
    std::function<void(const juce::String&)> onApplied;

    juce::Label titleLabel;
    juce::Label subtitleLabel;

    juce::Label presetLbl;
    juce::ComboBox presetCombo;

    juce::Label scopeLbl;
    juce::ComboBox scopeCombo;

    juce::Label velLbl;
    juce::Slider velSlider;

    juce::Label grooveLbl;
    juce::Slider grooveSlider;

    juce::Label timingLbl;
    juce::Slider timingSlider;

    juce::Label pocketLbl;
    juce::Slider pocketSlider;

    juce::Label gateLbl;
    juce::Slider gateSlider;

    juce::Label chordSpreadLbl;
    juce::Slider chordSpreadSlider;

    juce::ToggleButton preserveLegatoToggle;

    juce::Label summaryBadge;
    juce::Label feedbackLabel;

    juce::TextButton applyBtn;
    juce::TextButton resetBtn;
    juce::TextButton closeBtn;
};

} // namespace notate
