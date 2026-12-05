#pragma once

#include "../model/TabModel.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace notate {

class TrackPropertiesDialogComponent : public juce::Component {
public:
    TrackPropertiesDialogComponent(const Track& currentTrack,
                                   std::function<void(const Track&)> onApplyCallback);
    ~TrackPropertiesDialogComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void populateStringNoteCombo(juce::ComboBox& cb);
    void syncStringTuningEditorsFromTrack();
    void updateModeVisibility();
    void applyTuningPreset(int presetId);
    Track buildUpdatedTrack() const;

    Track editedTrack;
    std::function<void(const Track&)> onApply;

    // Basic info
    juce::Label nameLbl;
    juce::TextEditor nameEditor;

    juce::Label colorLbl;
    static constexpr int kColorCount = 10;
    std::array<juce::Colour, kColorCount> paletteColours;
    std::array<juce::TextButton, kColorCount> colorButtons;
    juce::Colour selectedColour;

    // Instrument / Clef / Strings
    juce::Label typeLbl;
    juce::ComboBox typeCombo;

    juce::Label stringsLbl;
    juce::ComboBox stringsCombo;

    juce::Label tuningPresetLbl;
    juce::ComboBox tuningPresetCombo;

    // Per-string custom tuning editors (up to 8 strings)
    juce::Label customTuningHeader;
    std::array<juce::Label, 8> stringIdxLabels;
    std::array<juce::ComboBox, 8> stringNoteCombos;

    // Capo, Frets, MIDI Channel, Articulation
    juce::Label capoLbl;
    juce::Slider capoSlider;

    juce::Label fretsLbl;
    juce::Slider fretsSlider;

    juce::Label midiChLbl;
    juce::Slider midiChSlider;

    juce::Label artPresetLbl;
    juce::ComboBox artPresetCombo;

    juce::Label drumNoteHint;

    juce::TextButton cancelBtn;
    juce::TextButton applyBtn;
};

} // namespace notate
