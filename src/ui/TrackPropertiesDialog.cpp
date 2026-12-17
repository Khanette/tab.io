#include "TrackPropertiesDialog.h"

namespace notate {

TrackPropertiesDialogComponent::TrackPropertiesDialogComponent(
    const Track& currentTrack,
    std::function<void(const Track&)> onApplyCallback)
    : editedTrack(currentTrack),
      onApply(std::move(onApplyCallback)),
      selectedColour(currentTrack.colour) {

    paletteColours = {
        juce::Colour(0xff4ea8de), // Sky Blue
        juce::Colour(0xffe76f51), // Coral
        juce::Colour(0xfff4a261), // Orange
        juce::Colour(0xffe9c46a), // Gold
        juce::Colour(0xff2a9d8f), // Teal
        juce::Colour(0xff22c55e), // Green
        juce::Colour(0xff8b5cf6), // Violet
        juce::Colour(0xffec4899), // Pink
        juce::Colour(0xffef4444), // Red
        juce::Colour(0xff06b6d4)  // Cyan
    };

    nameLbl.setText(i18n::tr("Track Name:", "Kanal Adı:"), juce::dontSendNotification);
    nameEditor.setText(editedTrack.name, false);

    colorLbl.setText(i18n::tr("Track Color:", "Kanal Rengi:"), juce::dontSendNotification);
    for (int i = 0; i < kColorCount; ++i) {
        auto& b = colorButtons[static_cast<size_t>(i)];
        b.setButtonText("");
        b.setColour(juce::TextButton::buttonColourId, paletteColours[static_cast<size_t>(i)]);
        b.setColour(juce::TextButton::buttonOnColourId, paletteColours[static_cast<size_t>(i)]);
        b.onClick = [this, i]() {
            selectedColour = paletteColours[static_cast<size_t>(i)];
            repaint();
        };
        addAndMakeVisible(b);
    }

    typeLbl.setText(i18n::tr("Instrument / Clef:", "Enstrüman / Anahtar:"), juce::dontSendNotification);
    typeCombo.addItem(i18n::tr("Guitar (Treble 8vb)", "Gitar (Sol Anahtarı 8vb)"), 1);
    typeCombo.addItem(i18n::tr("Bass Guitar (Bass Clef)", "Bas Gitar (Fa Anahtarı)"), 2);
    typeCombo.addItem(i18n::tr("Drums / Percussion (GM Ch 10)", "Davul / Perküsyon (GM Ch 10)"), 3);
    typeCombo.addItem(i18n::tr("Oud / Ud (Fretless, Treble 8vb)", "Ud / Oud (Perdesiz, Sol Anahtarı 8vb)"), 4);
    if (editedTrack.isPercussion)
        typeCombo.setSelectedId(3, juce::dontSendNotification);
    else if (editedTrack.isOud)
        typeCombo.setSelectedId(4, juce::dontSendNotification);
    else if (editedTrack.clef == ClefType::Bass)
        typeCombo.setSelectedId(2, juce::dontSendNotification);
    else
        typeCombo.setSelectedId(1, juce::dontSendNotification);

    typeCombo.onChange = [this]() {
        int id = typeCombo.getSelectedId();
        if (id == 3) {
            editedTrack.isPercussion = true;
            editedTrack.isOud = false;
            editedTrack.clef = ClefType::Percussion;
            editedTrack.midiChannel = 10;
            editedTrack.fretCount = 87;
            editedTrack.stringTuning = { 49, 42, 48, 38, 45, 36 };
            midiChSlider.setValue(10, juce::dontSendNotification);
        } else if (id == 4) {
            bool wasOud = editedTrack.isOud;
            bool wasPerc = editedTrack.isPercussion;
            editedTrack.isPercussion = false;
            editedTrack.isOud = true;
            editedTrack.clef = ClefType::TrebleGuitar;
            if (!wasOud || wasPerc) {
                editedTrack.stringTuning = { 62, 57, 52, 47, 42, 37 }; // Standard Turkish Oud (D A E B F# C#)
                editedTrack.fretCount = 15;
                editedTrack.articulation = ArticulationMap::createOud();
                fretsSlider.setValue(15, juce::dontSendNotification);
                if (editedTrack.midiChannel == 10) {
                    editedTrack.midiChannel = 1;
                    midiChSlider.setValue(1, juce::dontSendNotification);
                }
            }
            stringsCombo.setSelectedId(std::clamp(static_cast<int>(editedTrack.stringTuning.size()), 4, 8), juce::dontSendNotification);
        } else if (id == 2) {
            bool wasPerc = editedTrack.isPercussion;
            bool wasOud = editedTrack.isOud;
            editedTrack.isPercussion = false;
            editedTrack.isOud = false;
            editedTrack.clef = ClefType::Bass;
            if (wasPerc || wasOud || editedTrack.stringTuning.size() > 5) {
                editedTrack.stringTuning = { 43, 38, 33, 28 };
                editedTrack.fretCount = 24;
                fretsSlider.setValue(24, juce::dontSendNotification);
                if (editedTrack.midiChannel == 10) {
                    editedTrack.midiChannel = 2;
                    midiChSlider.setValue(2, juce::dontSendNotification);
                }
            }
            stringsCombo.setSelectedId(std::clamp(static_cast<int>(editedTrack.stringTuning.size()), 4, 8), juce::dontSendNotification);
        } else {
            bool wasPerc = editedTrack.isPercussion;
            bool wasOud = editedTrack.isOud;
            editedTrack.isPercussion = false;
            editedTrack.isOud = false;
            editedTrack.clef = ClefType::TrebleGuitar;
            if (wasPerc || wasOud || editedTrack.stringTuning.size() < 6) {
                editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40 };
                editedTrack.fretCount = 24;
                fretsSlider.setValue(24, juce::dontSendNotification);
                if (editedTrack.midiChannel == 10) {
                    editedTrack.midiChannel = 1;
                    midiChSlider.setValue(1, juce::dontSendNotification);
                }
            }
            stringsCombo.setSelectedId(std::clamp(static_cast<int>(editedTrack.stringTuning.size()), 4, 8), juce::dontSendNotification);
        }
        syncStringTuningEditorsFromTrack();
        updateModeVisibility();
    };

    stringsLbl.setText(i18n::tr("Strings:", "Tel Sayısı:"), juce::dontSendNotification);
    for (int s = 4; s <= 8; ++s)
        stringsCombo.addItem(juce::String(s) + i18n::tr(" Strings", " Tel"), s);
    stringsCombo.setSelectedId(std::clamp(static_cast<int>(editedTrack.stringTuning.size()), 4, 8), juce::dontSendNotification);
    stringsCombo.onChange = [this]() {
        if (editedTrack.isPercussion) return;
        int n = std::clamp(stringsCombo.getSelectedId(), 4, 8);
        if (n == 4 && editedTrack.clef == ClefType::Bass)
            editedTrack.stringTuning = { 43, 38, 33, 28 };
        else if (n == 5 && editedTrack.clef == ClefType::Bass)
            editedTrack.stringTuning = { 43, 38, 33, 28, 23 };
        else if (n == 6)
            editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40 };
        else if (n == 7)
            editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40, 35 };
        else if (n == 8)
            editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40, 35, 30 };
        else {
            while (static_cast<int>(editedTrack.stringTuning.size()) < n) {
                int last = editedTrack.stringTuning.empty() ? 40 : editedTrack.stringTuning.back();
                editedTrack.stringTuning.push_back(std::max(18, last - 5));
            }
            editedTrack.stringTuning.resize(static_cast<size_t>(n));
        }
        syncStringTuningEditorsFromTrack();
        updateModeVisibility();
    };

    tuningPresetLbl.setText(i18n::tr("Tuning Preset:", "Akort Ön Ayarı:"), juce::dontSendNotification);
    tuningPresetCombo.addItem(i18n::tr("-- Select Preset --", "-- Hazır Akort Seç --"), 1);
    tuningPresetCombo.addItem("6-Str Standard E (E A D G B e)", 2);
    tuningPresetCombo.addItem("6-Str Drop D (D A D G B e)", 3);
    tuningPresetCombo.addItem("6-Str Eb Standard (Eb Ab Db Gb Bb eb)", 4);
    tuningPresetCombo.addItem("6-Str D Standard (D G C F A d)", 5);
    tuningPresetCombo.addItem("6-Str Drop C (C G C F A d)", 6);
    tuningPresetCombo.addItem("6-Str C Standard (C F Bb Eb G c)", 7);
    tuningPresetCombo.addItem("6-Str Drop B (B F# B E G# c#)", 8);
    tuningPresetCombo.addItem("6-Str Open G (D G D G B d)", 9);
    tuningPresetCombo.addItem("6-Str Open D (D A D F# A d)", 10);
    tuningPresetCombo.addItem("6-Str DADGAD (D A D G A d)", 11);
    tuningPresetCombo.addItem("7-Str Standard B (B E A D G B e)", 12);
    tuningPresetCombo.addItem("7-Str Drop A (A E A D G B e)", 13);
    tuningPresetCombo.addItem("8-Str Standard F# (F# B E A D G B e)", 14);
    tuningPresetCombo.addItem("8-Str Drop E (E B E A D G B e)", 15);
    tuningPresetCombo.addItem("4-Str Bass Standard (E A D G)", 16);
    tuningPresetCombo.addItem("4-Str Bass Drop D (D A D G)", 17);
    tuningPresetCombo.addItem("5-Str Bass Standard (B E A D G)", 18);
    tuningPresetCombo.addItem("Turkish Oud Standard (C# F# B E A D)", 19);
    tuningPresetCombo.addItem("Turkish Oud Alt-E (E A B E A D)", 20);
    tuningPresetCombo.addItem("Turkish Oud Alt-D (D G B E A D)", 21);
    tuningPresetCombo.addItem("Arabic Oud Standard (C F A D G C)", 22);
    tuningPresetCombo.addItem("Arabic Oud 5-Course (F A D G C)", 23);
    tuningPresetCombo.setSelectedId(1, juce::dontSendNotification);
    tuningPresetCombo.onChange = [this]() {
        int id = tuningPresetCombo.getSelectedId();
        if (id >= 2)
            applyTuningPreset(id);
    };

    customTuningHeader.setText(i18n::tr("CUSTOM PER-STRING TUNING (HIGH -> LOW)", "ÖZEL TEL AKORDU (İNCE -> KALIN)"),
                               juce::dontSendNotification);
    customTuningHeader.setFont(juce::Font(11.0f, juce::Font::bold));
    customTuningHeader.setColour(juce::Label::textColourId, theme::accentCyan);

    for (int i = 0; i < 8; ++i) {
        auto& lbl = stringIdxLabels[static_cast<size_t>(i)];
        lbl.setText(i18n::tr("Str ", "Tel ") + juce::String(i + 1), juce::dontSendNotification);
        lbl.setFont(juce::Font(11.0f, juce::Font::bold));
        lbl.setColour(juce::Label::textColourId, theme::textSecondary);
        lbl.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(lbl);

        auto& cb = stringNoteCombos[static_cast<size_t>(i)];
        populateStringNoteCombo(cb);
        cb.onChange = [this, i]() {
            if (editedTrack.isPercussion) return;
            if (i < static_cast<int>(editedTrack.stringTuning.size())) {
                int id = stringNoteCombos[static_cast<size_t>(i)].getSelectedId();
                if (id >= 1)
                    editedTrack.stringTuning[static_cast<size_t>(i)] = id + 11; // id 1 -> MIDI 12 (C0)
            }
        };
        addAndMakeVisible(cb);
    }

    capoLbl.setText(i18n::tr("Capo (Fret):", "Kapo (Perde):"), juce::dontSendNotification);
    capoSlider.setSliderStyle(juce::Slider::IncDecButtons);
    capoSlider.setRange(0, 12, 1);
    capoSlider.setValue(editedTrack.capo, juce::dontSendNotification);
    capoSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 38, 22);

    fretsLbl.setText(i18n::tr("Fret Count:", "Perde Sayısı:"), juce::dontSendNotification);
    fretsSlider.setSliderStyle(juce::Slider::IncDecButtons);
    fretsSlider.setRange(12, 24, 1);
    fretsSlider.setValue(std::clamp(editedTrack.fretCount, 12, 24), juce::dontSendNotification);
    fretsSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 38, 22);

    midiChLbl.setText(i18n::tr("MIDI Channel:", "MIDI Kanalı:"), juce::dontSendNotification);
    midiChSlider.setSliderStyle(juce::Slider::IncDecButtons);
    midiChSlider.setRange(1, 16, 1);
    midiChSlider.setValue(std::clamp(editedTrack.midiChannel, 1, 16), juce::dontSendNotification);
    midiChSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 38, 22);

    artPresetLbl.setText(i18n::tr("Articulation Preset:", "Artikülasyon Ön Ayarı:"), juce::dontSendNotification);
    artPresetCombo.addItem(i18n::tr("(Keep Current Settings)", "(Mevcut Ayarı Koru)"), 1);
    artPresetCombo.addItem("Orange Tree Evolution (Velocity + Legato)", 2);
    artPresetCombo.addItem("Orange Tree Evolution (MIDI Guitar Ch 1-6 + KS)", 3);
    artPresetCombo.addItem("Orange Tree Evolution Bass", 4);
    artPresetCombo.addItem("Shreddage 3.5 - 6-String (Telos/Stratus/Rogue: KS C0/C#0)", 5);
    artPresetCombo.addItem("Shreddage 3.5 - 6-String Vel Split (C0: 1-58 PM / 64-119 Sus)", 6);
    artPresetCombo.addItem("Shreddage 3.5 - 7/8-String (Hydra/Argent/Serpent: KS C-1/C#-1)", 7);
    artPresetCombo.addItem("Shreddage 3.5 - 7/8-String Vel Split (C-1: 1-58 PM / 64-119 Sus)", 8);
    artPresetCombo.addItem("Shreddage 3.5 - Power Chords 6-String (D#0 Sus / E0 PM)", 9);
    artPresetCombo.addItem("Shreddage 3.5 Bass (Abyss / Precision - KS C-1/C#-1)", 10);
    artPresetCombo.addItem("Ample Guitar Electric (AGP/AGG/AGF/AGTC - C0..F0)", 11);
    artPresetCombo.addItem("Ample Guitar Acoustic (AGM/AGT/AGL/AGH - C0..F0)", 12);
    artPresetCombo.addItem("Ample Metal Eclipse (AME - C0..F0, Tight PM)", 13);
    artPresetCombo.addItem("Ample Metal Hellrazer (AMH 9-String - C-1..F-1)", 14);
    artPresetCombo.addItem("Ample Bass (ABP/ABJ/ABY/AMR - C-1..F-1)", 15);
    artPresetCombo.addItem("Odin II / Metal Guitar", 16);
    artPresetCombo.addItem("Standard (Pitch Bend + CC)", 17);
    artPresetCombo.addItem("Oud / Ud (Kontakt +1 Oct, Natural Dynamics)", 18);
    artPresetCombo.setSelectedId(1, juce::dontSendNotification);

    drumNoteHint.setFont(juce::Font(11.5f));
    drumNoteHint.setColour(juce::Label::textColourId, theme::accentAmber);
    drumNoteHint.setText(i18n::tr(
        "Drums Mode (GM Percussion Ch 10): Type 2-digit GM drum numbers directly on the tab (36=Kick, 38=Snare, 42=Closed HH, 46=Open HH, 49=Crash, 51=Ride) or click pads in the bottom Drum Map.",
        "Davul Modu (GM Perküsyon Ch 10): Tab üzerine doğrudan 2 haneli GM davul sayıları yazabilir (36=Kick, 38=Trampet, 42=Kapalı HH, 46=Açık HH, 49=Crash, 51=Ride) veya alttaki Davul Şemasına tıklayabilirsiniz."),
        juce::dontSendNotification);

    cancelBtn.setButtonText(i18n::tr("Cancel", "İptal"));
    cancelBtn.onClick = [this]() {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(0);
    };

    applyBtn.setButtonText(i18n::tr("Apply Settings", "Ayarları Uygula"));
    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.3f));
    applyBtn.onClick = [this]() {
        if (onApply) onApply(buildUpdatedTrack());
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };

    for (auto* c : std::initializer_list<juce::Component*>{
        &nameLbl, &nameEditor, &colorLbl,
        &typeLbl, &typeCombo, &stringsLbl, &stringsCombo,
        &tuningPresetLbl, &tuningPresetCombo, &customTuningHeader,
        &capoLbl, &capoSlider, &fretsLbl, &fretsSlider,
        &midiChLbl, &midiChSlider, &artPresetLbl, &artPresetCombo,
        &drumNoteHint, &cancelBtn, &applyBtn
    }) {
        addAndMakeVisible(c);
    }

    syncStringTuningEditorsFromTrack();
    updateModeVisibility();
    setSize(620, 470);
}

void TrackPropertiesDialogComponent::populateStringNoteCombo(juce::ComboBox& cb) {
    cb.clear(juce::dontSendNotification);
    for (int midi = 12; midi <= 84; ++midi)
        cb.addItem(midiNoteToName(midi), midi - 11);
}

void TrackPropertiesDialogComponent::syncStringTuningEditorsFromTrack() {
    int count = static_cast<int>(editedTrack.stringTuning.size());
    for (int i = 0; i < 8; ++i) {
        bool vis = (!editedTrack.isPercussion && i < count);
        stringIdxLabels[static_cast<size_t>(i)].setVisible(vis);
        stringNoteCombos[static_cast<size_t>(i)].setVisible(vis);
        if (vis) {
            int midi = std::clamp(editedTrack.stringTuning[static_cast<size_t>(i)], 12, 84);
            stringNoteCombos[static_cast<size_t>(i)].setSelectedId(midi - 11, juce::dontSendNotification);
        }
    }
}

void TrackPropertiesDialogComponent::updateModeVisibility() {
    bool isDrums = editedTrack.isPercussion;
    stringsLbl.setEnabled(!isDrums);
    stringsCombo.setEnabled(!isDrums);
    tuningPresetLbl.setEnabled(!isDrums);
    tuningPresetCombo.setEnabled(!isDrums);
    customTuningHeader.setVisible(!isDrums);
    capoLbl.setEnabled(!isDrums);
    capoSlider.setEnabled(!isDrums);
    fretsLbl.setEnabled(!isDrums);
    fretsSlider.setEnabled(!isDrums);
    artPresetLbl.setEnabled(!isDrums);
    artPresetCombo.setEnabled(!isDrums);
    drumNoteHint.setVisible(isDrums);
    syncStringTuningEditorsFromTrack();
    resized();
    repaint();
}

void TrackPropertiesDialogComponent::applyTuningPreset(int presetId) {
    if (editedTrack.isPercussion) return;
    switch (presetId) {
        case 2:  editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 3:  editedTrack.stringTuning = { 64, 59, 55, 50, 45, 38 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 4:  editedTrack.stringTuning = { 63, 58, 54, 49, 44, 39 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 5:  editedTrack.stringTuning = { 62, 57, 53, 48, 43, 38 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 6:  editedTrack.stringTuning = { 62, 57, 53, 48, 43, 36 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 7:  editedTrack.stringTuning = { 60, 55, 51, 46, 41, 36 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 8:  editedTrack.stringTuning = { 61, 56, 52, 47, 42, 35 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 9:  editedTrack.stringTuning = { 62, 59, 55, 50, 43, 38 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 10: editedTrack.stringTuning = { 62, 57, 54, 50, 45, 38 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 11: editedTrack.stringTuning = { 62, 57, 55, 50, 45, 38 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 12: editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40, 35 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 13: editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40, 33 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 14: editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40, 35, 30 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 15: editedTrack.stringTuning = { 64, 59, 55, 50, 45, 40, 35, 28 }; editedTrack.clef = ClefType::TrebleGuitar; break;
        case 16: editedTrack.stringTuning = { 43, 38, 33, 28 }; editedTrack.clef = ClefType::Bass; editedTrack.isOud = false; break;
        case 17: editedTrack.stringTuning = { 43, 38, 33, 26 }; editedTrack.clef = ClefType::Bass; editedTrack.isOud = false; break;
        case 18: editedTrack.stringTuning = { 43, 38, 33, 28, 23 }; editedTrack.clef = ClefType::Bass; editedTrack.isOud = false; break;
        case 19: editedTrack.stringTuning = { 62, 57, 52, 47, 42, 37 }; editedTrack.clef = ClefType::TrebleGuitar; if (!editedTrack.isOud) editedTrack.articulation = ArticulationMap::createOud(); editedTrack.isOud = true; editedTrack.fretCount = 15; fretsSlider.setValue(15, juce::dontSendNotification); break;
        case 20: editedTrack.stringTuning = { 62, 57, 52, 47, 45, 40 }; editedTrack.clef = ClefType::TrebleGuitar; if (!editedTrack.isOud) editedTrack.articulation = ArticulationMap::createOud(); editedTrack.isOud = true; editedTrack.fretCount = 15; fretsSlider.setValue(15, juce::dontSendNotification); break;
        case 21: editedTrack.stringTuning = { 62, 57, 52, 47, 43, 38 }; editedTrack.clef = ClefType::TrebleGuitar; if (!editedTrack.isOud) editedTrack.articulation = ArticulationMap::createOud(); editedTrack.isOud = true; editedTrack.fretCount = 15; fretsSlider.setValue(15, juce::dontSendNotification); break;
        case 22: editedTrack.stringTuning = { 60, 55, 50, 45, 41, 36 }; editedTrack.clef = ClefType::TrebleGuitar; if (!editedTrack.isOud) editedTrack.articulation = ArticulationMap::createOud(); editedTrack.isOud = true; editedTrack.fretCount = 15; fretsSlider.setValue(15, juce::dontSendNotification); break;
        case 23: editedTrack.stringTuning = { 60, 55, 50, 45, 41 };     editedTrack.clef = ClefType::TrebleGuitar; if (!editedTrack.isOud) editedTrack.articulation = ArticulationMap::createOud(); editedTrack.isOud = true; editedTrack.fretCount = 15; fretsSlider.setValue(15, juce::dontSendNotification); break;
        default: break;
    }
    if (presetId >= 2 && presetId <= 15) editedTrack.isOud = false;
    typeCombo.setSelectedId(editedTrack.isOud ? 4 : (editedTrack.clef == ClefType::Bass ? 2 : 1), juce::dontSendNotification);
    stringsCombo.setSelectedId(static_cast<int>(editedTrack.stringTuning.size()), juce::dontSendNotification);
    syncStringTuningEditorsFromTrack();
    resized();
}

Track TrackPropertiesDialogComponent::buildUpdatedTrack() const {
    Track out = editedTrack;
    auto trimmedName = nameEditor.getText().trim();
    if (trimmedName.isNotEmpty())
        out.name = trimmedName;
    out.colour = selectedColour;
    out.midiChannel = static_cast<int>(midiChSlider.getValue());
    if (out.isPercussion) {
        out.clef = ClefType::Percussion;
        out.capo = 0;
        out.fretCount = 87;
        out.stringTuning = { 49, 42, 48, 38, 45, 36 };
    } else {
        out.capo = static_cast<int>(capoSlider.getValue());
        out.fretCount = static_cast<int>(fretsSlider.getValue());
        switch (artPresetCombo.getSelectedId()) {
            case 2:  out.articulation = ArticulationMap::createOrangeTreeEvolutionVelocity(); break;
            case 3:  out.articulation = ArticulationMap::createOrangeTreeEvolutionMidiGuitar(); break;
            case 4:  out.articulation = ArticulationMap::createOrangeTreeEvolutionBass(); break;
            case 5:  out.articulation = ArticulationMap::createShreddage35Factory(); break;
            case 6:  out.articulation = ArticulationMap::createShreddage35VelSplit6Str(); break;
            case 7:  out.articulation = ArticulationMap::createShreddage35Keyswitch(); break;
            case 8:  out.articulation = ArticulationMap::createShreddage35VelSplit8Str(); break;
            case 9:  out.articulation = ArticulationMap::createShreddage35PowerChords(); break;
            case 10: out.articulation = ArticulationMap::createShreddage35Bass(); break;
            case 11: out.articulation = ArticulationMap::createAmpleGuitarElectric(); break;
            case 12: out.articulation = ArticulationMap::createAmpleGuitarAcoustic(); break;
            case 13: out.articulation = ArticulationMap::createAmpleMetalEclipse(); break;
            case 14: out.articulation = ArticulationMap::createAmpleMetalHellrazer(); break;
            case 15: out.articulation = ArticulationMap::createAmpleBass(); break;
            case 16: out.articulation = ArticulationMap::createOdinII(); break;
            case 17: out.articulation = ArticulationMap::createStandard(); break;
            case 18: out.articulation = ArticulationMap::createOud(); break;
            default: break;
        }
    }
    return out;
}

void TrackPropertiesDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);

    // Highlight selected color swatch with crisp white ring
    for (int i = 0; i < kColorCount; ++i) {
        if (paletteColours[static_cast<size_t>(i)] == selectedColour) {
            auto b = colorButtons[static_cast<size_t>(i)].getBounds().toFloat().expanded(2.5f);
            g.setColour(juce::Colours::white);
            g.drawRoundedRectangle(b, 5.0f, 2.0f);
            break;
        }
    }
}

void TrackPropertiesDialogComponent::resized() {
    auto r = getLocalBounds().reduced(16);

    auto row = [&](int h = 26) {
        auto band = r.removeFromTop(h);
        r.removeFromTop(8);
        return band;
    };

    // Track Name
    auto rName = row(28);
    nameLbl.setBounds(rName.removeFromLeft(135));
    nameEditor.setBounds(rName);

    // Track Color Swatches
    auto rCol = row(28);
    colorLbl.setBounds(rCol.removeFromLeft(135));
    for (int i = 0; i < kColorCount; ++i) {
        colorButtons[static_cast<size_t>(i)].setBounds(rCol.removeFromLeft(28).reduced(2));
        rCol.removeFromLeft(6);
    }

    // Instrument Type + Strings
    auto rType = row(28);
    typeLbl.setBounds(rType.removeFromLeft(135));
    typeCombo.setBounds(rType.removeFromLeft(245));
    rType.removeFromLeft(14);
    stringsLbl.setBounds(rType.removeFromLeft(74));
    stringsCombo.setBounds(rType);

    // Tuning Preset
    auto rTune = row(28);
    tuningPresetLbl.setBounds(rTune.removeFromLeft(135));
    tuningPresetCombo.setBounds(rTune);

    // Custom Per-String Tuning (or Drum Hint)
    auto customArea = r.removeFromTop(84);
    r.removeFromTop(8);
    if (editedTrack.isPercussion) {
        drumNoteHint.setBounds(customArea.reduced(4));
    } else {
        customTuningHeader.setBounds(customArea.removeFromTop(18));
        customArea.removeFromTop(4);
        int n = std::clamp(static_cast<int>(editedTrack.stringTuning.size()), 1, 8);
        int cellW = std::min(72, (customArea.getWidth() - (n - 1) * 6) / n);
        auto lblRow = customArea.removeFromTop(18);
        auto cbRow = customArea.removeFromTop(26);
        for (int i = 0; i < n; ++i) {
            stringIdxLabels[static_cast<size_t>(i)].setBounds(lblRow.removeFromLeft(cellW));
            stringNoteCombos[static_cast<size_t>(i)].setBounds(cbRow.removeFromLeft(cellW));
            lblRow.removeFromLeft(6);
            cbRow.removeFromLeft(6);
        }
    }

    // Capo + Frets + MIDI Channel
    auto rMisc = row(28);
    capoLbl.setBounds(rMisc.removeFromLeft(88));
    capoSlider.setBounds(rMisc.removeFromLeft(90));
    rMisc.removeFromLeft(14);
    fretsLbl.setBounds(rMisc.removeFromLeft(86));
    fretsSlider.setBounds(rMisc.removeFromLeft(90));
    rMisc.removeFromLeft(14);
    midiChLbl.setBounds(rMisc.removeFromLeft(92));
    midiChSlider.setBounds(rMisc.removeFromLeft(90));

    // Articulation Preset Quick Select
    auto rArt = row(28);
    artPresetLbl.setBounds(rArt.removeFromLeft(135));
    artPresetCombo.setBounds(rArt);

    // Footer buttons
    auto footer = r.removeFromBottom(32);
    applyBtn.setBounds(footer.removeFromRight(140));
    footer.removeFromRight(10);
    cancelBtn.setBounds(footer.removeFromRight(92));
}

} // namespace notate
