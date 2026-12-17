#pragma once

#include "../model/TabModel.h"
#include "../model/DrumMap.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace notate {

class ArticulationDialogComponent : public juce::Component {
public:
    ArticulationDialogComponent(ArticulationMap currentMap,
                                std::function<void(const ArticulationMap&)> onApplyCallback,
                                std::function<void(int ksMidiNote, int testVelocity, bool nonLatching)> onTestKeyswitchCallback = {});
    ~ArticulationDialogComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void populateNoteCombo(juce::ComboBox& cb);
    void setupRangeSlider(juce::Slider& s, juce::Label& valueLbl);
    void updateVelocityRangeLabels();
    void updatePresetHint(const juce::String& presetName);
    void shiftAllKeyswitches(int semitones);
    void triggerKeyswitchTest(const juce::ComboBox& cb, int testVelocity);
    void loadFromMap(const ArticulationMap& m);
    ArticulationMap collectMap() const;

    ArticulationMap map;
    std::function<void(const ArticulationMap&)> onApply;
    std::function<void(int ksMidiNote, int testVelocity, bool nonLatching)> onTestKeyswitch;

    // Header
    juce::Label presetLbl { {}, "VST Articulation Preset:" };
    juce::ComboBox presetCombo;

    // Left Column: Velocity Bands & Engine Behavior
    juce::Label leftHeader { {}, "VELOCITY BANDS & ENGINE RULES (EVOLUTION / SHREDDAGE 3)" };
    juce::ToggleButton useVelRangesToggle { "Trigger Articulations by Velocity Bands (Evolution / S3 TACT)" };

    juce::Label deadVelLbl { {}, "Dead Note (X):" };
    juce::Slider deadVelRange;
    juce::Label deadVelVal;

    juce::Label pmVelLbl { {}, "Palm Mute (P.M.):" };
    juce::Slider pmVelRange;
    juce::Label pmVelVal;

    juce::Label susVelLbl { {}, "Sustain (Normal):" };
    juce::Slider susVelRange;
    juce::Label susVelVal;

    juce::Label squealVelLbl { {}, "Squeal / P.H.:" };
    juce::Slider squealVelRange;
    juce::Label squealVelVal;

    juce::ToggleButton nonLatchingKsToggle { "Non-Latching Keyswitches (Hold across NoteOn)" };
    juce::ToggleButton legatoHopoToggle    { "Native Legato Overlap for H/P (Hammer/Pull)" };
    juce::ToggleButton legatoSlideToggle   { "Native Legato Overlap for Slides" };
    juce::ToggleButton midiGuitarToggle    { "MIDI Guitar Mode (Strings 1-6 -> Ch 1-6, Kontakt Omni)" };
    juce::ToggleButton sustainPedalToggle  { "Send Sustain Pedal (CC#64) for Let Ring" };

    juce::Label octaveLbl { {}, "MIDI Octave Shift:" };
    juce::ComboBox octaveCombo;

    // Right Column: Keyswitches & CC
    juce::Label rightHeader { {}, "KEYSWITCHES, BEND & VIBRATO" };
    juce::TextButton ksOctDownBtn { "KS -1 Oct" };
    juce::TextButton ksOctUpBtn   { "KS +1 Oct" };

    juce::Label pbRangeLbl { {}, "Pitch Bend Range (Semitones):" };
    juce::Slider pbRangeSlider;

    juce::Label sustainLbl { {}, "Sustain Keyswitch:" };
    juce::ComboBox sustainCombo;
    juce::TextButton sustainTestBtn { "Test" };

    juce::Label pmLbl { {}, "Palm Mute Keyswitch:" };
    juce::ComboBox pmCombo;
    juce::TextButton pmTestBtn { "Test" };

    juce::Label deadLbl { {}, "Dead Note (X) Keyswitch:" };
    juce::ComboBox deadCombo;
    juce::TextButton deadTestBtn { "Test" };

    juce::Label hopoLbl { {}, "Hammer-On / Pull-Off KS:" };
    juce::ComboBox hopoCombo;
    juce::TextButton hopoTestBtn { "Test" };

    juce::Label slideLbl { {}, "Slide Keyswitch:" };
    juce::ComboBox slideCombo;
    juce::TextButton slideTestBtn { "Test" };

    juce::Label harmLbl { {}, "Natural Harmonic KS:" };
    juce::ComboBox harmCombo;
    juce::TextButton harmTestBtn { "Test" };

    juce::Label pinchHarmLbl { {}, "Pinch Harmonic / Squeal KS:" };
    juce::ComboBox pinchHarmCombo;
    juce::TextButton pinchHarmTestBtn { "Test" };

    juce::Label downstrokeKsLbl { {}, "Downstrum Pick KS:" };
    juce::ComboBox downstrokeKsCombo;

    juce::Label upstrokeKsLbl { {}, "Upstrum Pick KS:" };
    juce::ComboBox upstrokeKsCombo;

    juce::Label strumSpreadLbl { {}, "Strum Spread (Quarters):" };
    juce::Slider strumSpreadSlider;

    juce::Label pmGateLbl { {}, "Palm Mute Gate Length:" };
    juce::Slider pmGateSlider;

    juce::Label vibDepthLbl { {}, "Vibrato Depth (CC#1):" };
    juce::Slider vibDepthSlider;

    // Footer
    juce::Label hintLabel;
    juce::TextButton applyBtn { "Apply & Close" };
};

//==============================================================================
// Drum MIDI Register Mapper Dialog (GM Standard, GetGood Drums, SD3, AD2, Custom)
//==============================================================================
class DrumMapDialogComponent : public juce::Component {
public:
    DrumMapDialogComponent(ArticulationMap currentMap,
                           std::function<void(const ArticulationMap&)> onApplyCallback,
                           std::function<void(int midiNote)> onTestMidiNoteCallback);
    ~DrumMapDialogComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct PieceRow : public juce::Component {
        PieceRow(const DrumPieceInfo& infoIn,
                 std::function<void(int gmNote, int newOutNote)> onChangeCb,
                 std::function<void(int gmNote)> onTestCb);

        void setMappedNote(int outNote, int octaveOffset);
        int getMappedNote() const;
        void paint(juce::Graphics& g) override;
        void resized() override;

        DrumPieceInfo info;
        juce::ComboBox noteCombo;
        juce::TextButton minusBtn { "-" };
        juce::TextButton plusBtn  { "+" };
        juce::TextButton testBtn  { "Test" };
        juce::Label effectiveLbl;
        int currentOctaveOffset = 0;
        std::function<void(int, int)> onChange;
        std::function<void(int)> onTest;
    };

    void applyPresetByIndex(int presetIdx);
    void refreshRowsFromState();
    void updatePresetHint();
    int detectMatchingPresetIndex() const;
    ArticulationMap buildResultMap() const;

    ArticulationMap map;
    std::map<int, int> workingMap;
    int workingOctaveOffset = 0;
    juce::String workingPresetName;
    std::function<void(const ArticulationMap&)> onApply;
    std::function<void(int)> onTestMidiNote;

    juce::Label presetLbl;
    juce::ComboBox presetCombo;
    juce::TextButton resetGmBtn;

    juce::Label octaveLbl;
    juce::ComboBox octaveCombo;
    juce::Label presetHintLbl;

    juce::Label colGmHdr, colPieceHdr, colOutHdr, colTestHdr;
    juce::Viewport rowsViewport;
    juce::Component rowsContainer;
    std::vector<std::unique_ptr<PieceRow>> pieceRows;

    juce::Label footerHintLbl;
    juce::TextButton applyBtn;
};

} // namespace notate
