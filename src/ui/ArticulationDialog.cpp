#include "ArticulationDialog.h"

namespace notate {

ArticulationDialogComponent::ArticulationDialogComponent(ArticulationMap currentMap,
                                                         std::function<void(const ArticulationMap&)> onApplyCallback,
                                                         std::function<void(int ksMidiNote, int testVelocity, bool nonLatching)> onTestKeyswitchCallback)
    : map(std::move(currentMap)), onApply(std::move(onApplyCallback)), onTestKeyswitch(std::move(onTestKeyswitchCallback)) {
    presetCombo.addItem("Orange Tree Evolution (Velocity + Legato)", 1);
    presetCombo.addItem("Orange Tree Evolution (MIDI Guitar Ch 1-6 + KS)", 2);
    presetCombo.addItem("Orange Tree Evolution Bass (Rick / Roundwound)", 3);
    presetCombo.addItem("Shreddage 3.5 - 6-String (Telos/Stratus/Rogue: KS C0/C#0)", 4);
    presetCombo.addItem("Shreddage 3.5 - 6-String Vel Split (C0: 1-58 PM / 64-119 Sus)", 5);
    presetCombo.addItem("Shreddage 3.5 - 7/8-String (Hydra/Argent/Serpent: KS C-1/C#-1)", 6);
    presetCombo.addItem("Shreddage 3.5 - 7/8-String Vel Split (C-1: 1-58 PM / 64-119 Sus)", 7);
    presetCombo.addItem("Shreddage 3.5 - Power Chords 6-String (D#0 Sus / E0 PM)", 8);
    presetCombo.addItem("Shreddage 3.5 Bass (Abyss / Precision - KS C-1/C#-1)", 9);
    presetCombo.addItem("Ample Guitar Electric (AGP/AGG/AGF/AGTC - C0..F0)", 10);
    presetCombo.addItem("Ample Guitar Acoustic (AGM/AGT/AGL/AGH - C0..F0)", 11);
    presetCombo.addItem("Ample Metal Eclipse (AME - C0..F0, Tight PM)", 12);
    presetCombo.addItem("Ample Metal Hellrazer (AMH 9-String - C-1..F-1)", 13);
    presetCombo.addItem("Ample Bass (ABP/ABJ/ABY/AMR - C-1..F-1)", 14);
    presetCombo.addItem("Odin II / Metal Guitar", 15);
    presetCombo.addItem("Standard (Pitch Bend + CC)", 16);
    presetCombo.addItem("Oud / Ud (Kontakt +1 Oct, Natural Dynamics)", 17);
    presetCombo.onChange = [this]() {
        switch (presetCombo.getSelectedId()) {
            case 1:  loadFromMap(ArticulationMap::createOrangeTreeEvolutionVelocity()); break;
            case 2:  loadFromMap(ArticulationMap::createOrangeTreeEvolutionMidiGuitar()); break;
            case 3:  loadFromMap(ArticulationMap::createOrangeTreeEvolutionBass()); break;
            case 4:  loadFromMap(ArticulationMap::createShreddage35Factory()); break;
            case 5:  loadFromMap(ArticulationMap::createShreddage35VelSplit6Str()); break;
            case 6:  loadFromMap(ArticulationMap::createShreddage35Keyswitch()); break;
            case 7:  loadFromMap(ArticulationMap::createShreddage35VelSplit8Str()); break;
            case 8:  loadFromMap(ArticulationMap::createShreddage35PowerChords()); break;
            case 9:  loadFromMap(ArticulationMap::createShreddage35Bass()); break;
            case 10: loadFromMap(ArticulationMap::createAmpleGuitarElectric()); break;
            case 11: loadFromMap(ArticulationMap::createAmpleGuitarAcoustic()); break;
            case 12: loadFromMap(ArticulationMap::createAmpleMetalEclipse()); break;
            case 13: loadFromMap(ArticulationMap::createAmpleMetalHellrazer()); break;
            case 14: loadFromMap(ArticulationMap::createAmpleBass()); break;
            case 15: loadFromMap(ArticulationMap::createOdinII()); break;
            case 16: loadFromMap(ArticulationMap::createStandard()); break;
            case 17: loadFromMap(ArticulationMap::createOud()); break;
            default: break;
        }
    };

    presetLbl.setText(i18n::tr("VST Articulation Preset:", "VST Artikülasyon Ön Ayarı:"), juce::dontSendNotification);
    leftHeader.setText(i18n::tr("VELOCITY BANDS & ENGINE RULES (EVOLUTION / SHREDDAGE 3.5 / AMPLE)",
                                "VELOCİTY ARALIKLARI & MOTOR KURALLARI (EVOLUTION / SHREDDAGE 3.5 / AMPLE)"),
                       juce::dontSendNotification);
    rightHeader.setText(i18n::tr("KEYSWITCHES (KONTAKT / MIDI), BEND & VIBRATO",
                                 "KEYSWITCHLER (KONTAKT / MIDI), BEND & VİBRATO"),
                        juce::dontSendNotification);
    applyBtn.setButtonText(i18n::tr("Apply & Close", "Uygula ve Kapat"));

    leftHeader.setFont(juce::Font(11.5f, juce::Font::bold));
    leftHeader.setColour(juce::Label::textColourId, theme::accentCyan);
    rightHeader.setFont(juce::Font(11.5f, juce::Font::bold));
    rightHeader.setColour(juce::Label::textColourId, theme::accentAmber);

    setupRangeSlider(deadVelRange, deadVelVal);
    setupRangeSlider(pmVelRange, pmVelVal);
    setupRangeSlider(susVelRange, susVelVal);
    setupRangeSlider(squealVelRange, squealVelVal);

    useVelRangesToggle.onClick = [this]() {
        bool en = useVelRangesToggle.getToggleState();
        deadVelRange.setEnabled(en);
        pmVelRange.setEnabled(en);
        susVelRange.setEnabled(en);
        squealVelRange.setEnabled(en);
    };

    octaveCombo.addItem("-1 Octave (-12 semitones)", 1);
    octaveCombo.addItem("0 (Standard Guitar Pitch)", 2);
    octaveCombo.addItem("+1 Octave (+12 semitones)", 3);

    pbRangeSlider.setRange(1, 48, 1);
    pbRangeSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);

    strumSpreadSlider.setRange(0.008, 0.085, 0.002);
    strumSpreadSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);

    pmGateSlider.setRange(0.15, 0.90, 0.01);
    pmGateSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);

    vibDepthSlider.setRange(10, 127, 1);
    vibDepthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);

    for (auto* cb : { &sustainCombo, &pmCombo, &deadCombo, &hopoCombo, &slideCombo, &harmCombo, &pinchHarmCombo, &downstrokeKsCombo, &upstrokeKsCombo })
        populateNoteCombo(*cb);

    ksOctDownBtn.setColour(juce::TextButton::buttonColourId, theme::bgElevated);
    ksOctUpBtn.setColour(juce::TextButton::buttonColourId, theme::bgElevated);
    ksOctDownBtn.setTooltip(i18n::tr("Shift all active keyswitches down 1 octave (-12 semitones)", "Tüm aktif keyswitchleri 1 oktav aşağı kaydır (-12 yarım ton)"));
    ksOctUpBtn.setTooltip(i18n::tr("Shift all active keyswitches up 1 octave (+12 semitones)", "Tüm aktif keyswitchleri 1 oktav yukarı kaydır (+12 yarım ton)"));
    ksOctDownBtn.onClick = [this]() { shiftAllKeyswitches(-12); };
    ksOctUpBtn.onClick   = [this]() { shiftAllKeyswitches(+12); };

    auto styleTestBtn = [&](juce::TextButton& b, std::function<void()> fn) {
        b.setButtonText(i18n::tr("Test", "Test"));
        b.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.35f));
        b.setTooltip(i18n::tr("Send this keyswitch + open low E test note to your VST live",
                              "Bu keyswitch + açık kalın Mi test notasını VST'ye canlı gönder"));
        b.onClick = std::move(fn);
    };
    styleTestBtn(sustainTestBtn, [this]() {
        int v = useVelRangesToggle.getToggleState()
            ? static_cast<int>(std::round((susVelRange.getMinValue() + susVelRange.getMaxValue()) * 0.5)) : 100;
        triggerKeyswitchTest(sustainCombo, v);
    });
    styleTestBtn(pmTestBtn, [this]() {
        int v = useVelRangesToggle.getToggleState()
            ? static_cast<int>(std::round((pmVelRange.getMinValue() + pmVelRange.getMaxValue()) * 0.5)) : 45;
        triggerKeyswitchTest(pmCombo, v);
    });
    styleTestBtn(deadTestBtn, [this]() {
        int v = useVelRangesToggle.getToggleState()
            ? static_cast<int>(std::round((deadVelRange.getMinValue() + deadVelRange.getMaxValue()) * 0.5)) : 15;
        triggerKeyswitchTest(deadCombo, v);
    });
    styleTestBtn(hopoTestBtn, [this]() {
        int v = useVelRangesToggle.getToggleState()
            ? static_cast<int>(std::round((susVelRange.getMinValue() + susVelRange.getMaxValue()) * 0.5)) : 92;
        triggerKeyswitchTest(hopoCombo, v);
    });
    styleTestBtn(slideTestBtn, [this]() {
        int v = useVelRangesToggle.getToggleState()
            ? static_cast<int>(std::round((susVelRange.getMinValue() + susVelRange.getMaxValue()) * 0.5)) : 96;
        triggerKeyswitchTest(slideCombo, v);
    });
    styleTestBtn(harmTestBtn, [this]() {
        int v = useVelRangesToggle.getToggleState()
            ? static_cast<int>(std::round((susVelRange.getMinValue() + susVelRange.getMaxValue()) * 0.5)) : 96;
        triggerKeyswitchTest(harmCombo, v);
    });
    styleTestBtn(pinchHarmTestBtn, [this]() {
        int v = useVelRangesToggle.getToggleState()
            ? static_cast<int>(std::round(squealVelRange.getMaxValue())) : 127;
        triggerKeyswitchTest(pinchHarmCombo, v);
    });

    hintLabel.setFont(juce::Font(11.0f));
    hintLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    hintLabel.setText("Tip: Match Evolution's Mapping tab velocity ranges (Mute / Palm Mute / Sustain / Squeal). For exact tab strings, enable MIDI Guitar Mode in Evolution + Kontakt Omni.",
                      juce::dontSendNotification);

    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.3f));
    applyBtn.onClick = [this]() {
        if (onApply) onApply(collectMap());
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };

    for (auto* c : std::initializer_list<juce::Component*>{
        &presetLbl, &presetCombo, &leftHeader, &rightHeader, &ksOctDownBtn, &ksOctUpBtn,
        &useVelRangesToggle,
        &deadVelLbl, &deadVelRange, &deadVelVal,
        &pmVelLbl, &pmVelRange, &pmVelVal,
        &susVelLbl, &susVelRange, &susVelVal,
        &squealVelLbl, &squealVelRange, &squealVelVal,
        &nonLatchingKsToggle, &legatoHopoToggle, &legatoSlideToggle, &midiGuitarToggle, &sustainPedalToggle,
        &octaveLbl, &octaveCombo,
        &pbRangeLbl, &pbRangeSlider,
        &sustainLbl, &sustainCombo, &sustainTestBtn,
        &pmLbl, &pmCombo, &pmTestBtn,
        &deadLbl, &deadCombo, &deadTestBtn,
        &hopoLbl, &hopoCombo, &hopoTestBtn,
        &slideLbl, &slideCombo, &slideTestBtn,
        &harmLbl, &harmCombo, &harmTestBtn,
        &pinchHarmLbl, &pinchHarmCombo, &pinchHarmTestBtn,
        &downstrokeKsLbl, &downstrokeKsCombo, &upstrokeKsLbl, &upstrokeKsCombo,
        &strumSpreadLbl, &strumSpreadSlider,
        &pmGateLbl, &pmGateSlider, &vibDepthLbl, &vibDepthSlider,
        &hintLabel, &applyBtn
    }) {
        addAndMakeVisible(c);
    }

    loadFromMap(map);
    setSize(850, 600);
}

void ArticulationDialogComponent::shiftAllKeyswitches(int semitones) {
    for (auto* cb : { &sustainCombo, &pmCombo, &deadCombo, &hopoCombo, &slideCombo, &harmCombo, &pinchHarmCombo, &downstrokeKsCombo, &upstrokeKsCombo }) {
        int id = cb->getSelectedId();
        if (id > 1) {
            int curMidi = id - 2;
            int nextMidi = std::clamp(curMidi + semitones, 0, 60);
            cb->setSelectedId(nextMidi + 2, juce::dontSendNotification);
        }
    }
}

void ArticulationDialogComponent::triggerKeyswitchTest(const juce::ComboBox& cb, int testVelocity) {
    if (!onTestKeyswitch) return;
    int id = cb.getSelectedId();
    int ksMidi = (id <= 1) ? -1 : (id - 2);
    onTestKeyswitch(ksMidi, std::clamp(testVelocity, 1, 127), nonLatchingKsToggle.getToggleState());
}

void ArticulationDialogComponent::populateNoteCombo(juce::ComboBox& cb) {
    cb.addItem(i18n::tr("Disabled (None)", "Devre Dışı (Yok)"), 1);
    for (int midi = 0; midi <= 60; ++midi)
        cb.addItem("Kontakt " + midiNoteToKontaktName(midi) + "  /  " + midiNoteToName(midi)
                   + " (MIDI " + juce::String(midi) + ")", midi + 2);
}

void ArticulationDialogComponent::updatePresetHint(const juce::String& presetName) {
    if (presetName.containsIgnoreCase("Shreddage")) {
        if (presetName.containsIgnoreCase("7/8-String") || presetName.containsIgnoreCase("Bass")) {
            hintLabel.setText(i18n::tr(
                "Shreddage 3.5 (7/8-String / Bass - C-1..A-1, MIDI 12..21): Click 'Test' next to Palm Mute while watching Kontakt's keyboard; use 'KS +1 Oct' if your snapshot maps to C0.",
                "Shreddage 3.5 (7/8 Telli / Bas - C-1..A-1, MIDI 12..21): Kontakt klavyesine bakarak Palm Mute yanındaki 'Test' butonuna basın; snapshot'ınız C0 kullanıyorsa 'KS +1 Oct' kullanın."),
                juce::dontSendNotification);
        } else if (presetName.containsIgnoreCase("Power Chord")) {
            hintLabel.setText(i18n::tr(
                "Shreddage 3.5 (Power Chords 6-String): D#0 (27) Power Chord Sustain, E0 (28) Power Chord Mute, G0 (31) Choke. Click 'Test' to verify live in Kontakt.",
                "Shreddage 3.5 (Power Chords 6 Telli): D#0 (27) Power Chord Sustain, E0 (28) Power Chord Mute, G0 (31) Choke. Kontakt'ta canlı görmek için 'Test'e basın."),
                juce::dontSendNotification);
        } else {
            hintLabel.setText(i18n::tr(
                "Shreddage 3.5 (6-String Telos/Stratus/Rogue - C0..A0, MIDI 24..33): C0 Sustain, C#0 Palm Mute (Vel 20-58), G0 Choke. Click 'Test' to see the red keyswitch light up in Kontakt; use KS -1/+1 Oct if needed.",
                "Shreddage 3.5 (6 Telli Telos/Stratus/Rogue - C0..A0, MIDI 24..33): C0 Sustain, C#0 Palm Mute (Vel 20-58), G0 Choke. Kontakt'ta kırmızı tuşun yandığını görmek için 'Test'e basın; gerekirse KS -1/+1 Oct kullanın."),
                juce::dontSendNotification);
        }
    } else if (presetName.containsIgnoreCase("Ample")) {
        if (presetName.containsIgnoreCase("Hellrazer") || presetName.containsIgnoreCase("Ample Bass")) {
            hintLabel.setText(i18n::tr(
                "Ample Sound (Low-Range C-1..F-1, MIDI 12..17): C-1 Sustain, C#-1 Harmonic, D-1 Palm Mute (Vel 1-20 = Dead Note), E-1 Legato Slide, F-1 HO/PO + CC#64 Let Ring.",
                "Ample Sound (Alt Oktav C-1..F-1, MIDI 12..17): C-1 Sustain, C#-1 Harmonik, D-1 Palm Mute (Vel 1-20 = Dead Note), E-1 Legato Slide, F-1 HO/PO + CC#64 Let Ring."),
                juce::dontSendNotification);
        } else {
            hintLabel.setText(i18n::tr(
                "Ample Guitar / Metal (C0..F0, MIDI 24..29): C0 Sustain (Vel 42-124), C#0 Harmonic (Vel 127 = Pinch), D0 Palm Mute (Vel 1-20 = Dead Note), E0 Legato Slide, F0 HO/PO + CC#64 Let Ring.",
                "Ample Guitar / Metal (C0..F0, MIDI 24..29): C0 Sustain (Vel 42-124), C#0 Harmonik (Vel 127 = Pinch), D0 Palm Mute (Vel 1-20 = Dead Note), E0 Legato Slide, F0 HO/PO + CC#64 Let Ring."),
                juce::dontSendNotification);
        }
    } else if (presetName.containsIgnoreCase("Orange Tree")) {
        hintLabel.setText(i18n::tr(
            "Orange Tree Evolution: Matches Evolution Mapping velocity ranges (Dead/PM/Sustain/Squeal) + Legato overlap. For per-string routing, enable MIDI Guitar Mode + Kontakt Omni.",
            "Orange Tree Evolution: Evolution Mapping velocity aralıklarıyla (Dead/PM/Sustain/Squeal) + Legato örtüşmesiyle uyumludur. Tel bazlı kanal için MIDI Guitar Mode + Kontakt Omni açın."),
            juce::dontSendNotification);
    } else {
        hintLabel.setText(i18n::tr(
            "Tip: Click 'Test' next to any Keyswitch while watching your VST keyboard to confirm the exact MIDI note. Use KS -1/+1 Oct to shift all keyswitches by an octave.",
            "İpucu: VST klavyenize bakarken herhangi bir Keyswitch yanındaki 'Test'e basarak tam MIDI notasını doğrulayabilirsiniz. KS -1/+1 Oct ile tüm keyswitchleri 1 oktav kaydırabilirsiniz."),
            juce::dontSendNotification);
    }
}

void ArticulationDialogComponent::setupRangeSlider(juce::Slider& s, juce::Label& valueLbl) {
    s.setSliderStyle(juce::Slider::TwoValueHorizontal);
    s.setRange(1.0, 127.0, 1.0);
    s.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    s.onValueChange = [this]() { updateVelocityRangeLabels(); };

    valueLbl.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::bold));
    valueLbl.setColour(juce::Label::textColourId, theme::accentCyan);
    valueLbl.setJustificationType(juce::Justification::centredRight);
}

void ArticulationDialogComponent::updateVelocityRangeLabels() {
    auto fmt = [](const juce::Slider& s) {
        return juce::String(static_cast<int>(s.getMinValue())) + "-" + juce::String(static_cast<int>(s.getMaxValue()));
    };
    deadVelVal.setText(fmt(deadVelRange), juce::dontSendNotification);
    pmVelVal.setText(fmt(pmVelRange), juce::dontSendNotification);
    susVelVal.setText(fmt(susVelRange), juce::dontSendNotification);
    squealVelVal.setText(fmt(squealVelRange), juce::dontSendNotification);
}

void ArticulationDialogComponent::loadFromMap(const ArticulationMap& m) {
    map = m;

    // Match preset combo if name matches
    for (int i = 0; i < presetCombo.getNumItems(); ++i) {
        if (presetCombo.getItemText(i) == m.presetName) {
            presetCombo.setSelectedItemIndex(i, juce::dontSendNotification);
            break;
        }
    }

    useVelRangesToggle.setToggleState(m.useVelocityArticulationRanges, juce::dontSendNotification);
    deadVelRange.setMinAndMaxValues(m.deadNoteVelMin, m.deadNoteVelMax, juce::dontSendNotification);
    pmVelRange.setMinAndMaxValues(m.palmMuteVelMin, m.palmMuteVelMax, juce::dontSendNotification);
    susVelRange.setMinAndMaxValues(m.sustainVelMin, m.sustainVelMax, juce::dontSendNotification);
    squealVelRange.setMinAndMaxValues(m.squealVelMin, m.squealVelMax, juce::dontSendNotification);
    updateVelocityRangeLabels();

    deadVelRange.setEnabled(m.useVelocityArticulationRanges);
    pmVelRange.setEnabled(m.useVelocityArticulationRanges);
    susVelRange.setEnabled(m.useVelocityArticulationRanges);
    squealVelRange.setEnabled(m.useVelocityArticulationRanges);

    nonLatchingKsToggle.setToggleState(m.nonLatchingKeyswitches, juce::dontSendNotification);
    legatoHopoToggle.setToggleState(m.useNativeLegatoHopo, juce::dontSendNotification);
    legatoSlideToggle.setToggleState(m.useNativeLegatoSlide, juce::dontSendNotification);
    midiGuitarToggle.setToggleState(m.midiGuitarModePerString, juce::dontSendNotification);
    sustainPedalToggle.setToggleState(m.useSustainPedalForLetRing, juce::dontSendNotification);

    octaveCombo.setSelectedId(m.midiOctaveOffset < 0 ? 1 : (m.midiOctaveOffset > 0 ? 3 : 2), juce::dontSendNotification);

    auto setNote = [](juce::ComboBox& cb, int midi) {
        cb.setSelectedId(midi < 0 ? 1 : (midi + 2), juce::dontSendNotification);
    };
    pbRangeSlider.setValue(m.pitchBendRangeSemitones, juce::dontSendNotification);
    setNote(sustainCombo, m.sustainKeyswitch);
    setNote(pmCombo, m.palmMuteKeyswitch);
    setNote(deadCombo, m.deadNoteKeyswitch);
    setNote(hopoCombo, m.hammerOnKeyswitch);
    setNote(slideCombo, m.slideKeyswitch);
    setNote(harmCombo, m.harmonicKeyswitch);
    setNote(pinchHarmCombo, m.pinchHarmonicKeyswitch);
    setNote(downstrokeKsCombo, m.downstrokeKeyswitch);
    setNote(upstrokeKsCombo, m.upstrokeKeyswitch);
    strumSpreadSlider.setValue(m.strumSpreadQuarters, juce::dontSendNotification);
    pmGateSlider.setValue(m.palmMuteGateFactor, juce::dontSendNotification);
    vibDepthSlider.setValue(m.vibratoDepth, juce::dontSendNotification);
    updatePresetHint(m.presetName);
}

ArticulationMap ArticulationDialogComponent::collectMap() const {
    ArticulationMap out = map;
    if (presetCombo.getSelectedId() > 0)
        out.presetName = presetCombo.getText();

    out.useVelocityArticulationRanges = useVelRangesToggle.getToggleState();
    out.deadNoteVelMin = static_cast<int>(deadVelRange.getMinValue());
    out.deadNoteVelMax = static_cast<int>(deadVelRange.getMaxValue());
    out.palmMuteVelMin = static_cast<int>(pmVelRange.getMinValue());
    out.palmMuteVelMax = static_cast<int>(pmVelRange.getMaxValue());
    out.sustainVelMin  = static_cast<int>(susVelRange.getMinValue());
    out.sustainVelMax  = static_cast<int>(susVelRange.getMaxValue());
    out.squealVelMin   = static_cast<int>(squealVelRange.getMinValue());
    out.squealVelMax   = static_cast<int>(squealVelRange.getMaxValue());

    out.nonLatchingKeyswitches = nonLatchingKsToggle.getToggleState();
    out.useNativeLegatoHopo    = legatoHopoToggle.getToggleState();
    out.useNativeLegatoSlide   = legatoSlideToggle.getToggleState();
    out.midiGuitarModePerString = midiGuitarToggle.getToggleState();
    out.useSustainPedalForLetRing = sustainPedalToggle.getToggleState();

    int octId = octaveCombo.getSelectedId();
    out.midiOctaveOffset = (octId == 1) ? -1 : ((octId == 3) ? 1 : 0);

    auto getNote = [](const juce::ComboBox& cb) {
        int id = cb.getSelectedId();
        return id <= 1 ? -1 : (id - 2);
    };
    out.pitchBendRangeSemitones = static_cast<int>(pbRangeSlider.getValue());
    out.sustainKeyswitch        = getNote(sustainCombo);
    out.palmMuteKeyswitch       = getNote(pmCombo);
    out.deadNoteKeyswitch       = getNote(deadCombo);
    out.hammerOnKeyswitch       = getNote(hopoCombo);
    out.slideKeyswitch          = getNote(slideCombo);
    out.harmonicKeyswitch       = getNote(harmCombo);
    out.pinchHarmonicKeyswitch  = getNote(pinchHarmCombo);
    out.downstrokeKeyswitch     = getNote(downstrokeKsCombo);
    out.upstrokeKeyswitch       = getNote(upstrokeKsCombo);
    out.strumSpreadQuarters     = static_cast<float>(strumSpreadSlider.getValue());
    out.palmMuteGateFactor      = static_cast<float>(pmGateSlider.getValue());
    out.vibratoDepth            = static_cast<int>(vibDepthSlider.getValue());
    return out;
}

void ArticulationDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
    g.setColour(theme::borderSubtle);
    g.drawLine(static_cast<float>(getWidth() / 2), 54.0f, static_cast<float>(getWidth() / 2), static_cast<float>(getHeight() - 58), 1.0f);
}

void ArticulationDialogComponent::resized() {
    auto r = getLocalBounds().reduced(16);

    // Top Preset Bar
    auto topBar = r.removeFromTop(28);
    presetLbl.setBounds(topBar.removeFromLeft(165));
    presetCombo.setBounds(topBar);
    r.removeFromTop(12);

    // Footer
    auto footer = r.removeFromBottom(36);
    applyBtn.setBounds(footer.removeFromRight(140));
    footer.removeFromRight(12);
    hintLabel.setBounds(footer);
    r.removeFromBottom(10);

    // Two Columns
    auto leftCol = r.removeFromLeft(r.getWidth() / 2 - 12);
    r.removeFromLeft(24);
    auto rightCol = r;

    // Left column: Velocity Ranges + Evolution switches
    leftHeader.setBounds(leftCol.removeFromTop(20));
    leftCol.removeFromTop(6);
    useVelRangesToggle.setBounds(leftCol.removeFromTop(24));
    leftCol.removeFromTop(6);

    auto velRow = [&](juce::Label& l, juce::Slider& s, juce::Label& v) {
        auto line = leftCol.removeFromTop(24);
        l.setBounds(line.removeFromLeft(116));
        v.setBounds(line.removeFromRight(58));
        s.setBounds(line);
        leftCol.removeFromTop(6);
    };
    velRow(deadVelLbl, deadVelRange, deadVelVal);
    velRow(pmVelLbl, pmVelRange, pmVelVal);
    velRow(susVelLbl, susVelRange, susVelVal);
    velRow(squealVelLbl, squealVelRange, squealVelVal);

    leftCol.removeFromTop(6);
    nonLatchingKsToggle.setBounds(leftCol.removeFromTop(24)); leftCol.removeFromTop(4);
    legatoHopoToggle.setBounds(leftCol.removeFromTop(24));    leftCol.removeFromTop(4);
    legatoSlideToggle.setBounds(leftCol.removeFromTop(24));   leftCol.removeFromTop(4);
    midiGuitarToggle.setBounds(leftCol.removeFromTop(24));    leftCol.removeFromTop(4);
    sustainPedalToggle.setBounds(leftCol.removeFromTop(24));  leftCol.removeFromTop(10);

    auto octRow = leftCol.removeFromTop(26);
    octaveLbl.setBounds(octRow.removeFromLeft(126));
    octaveCombo.setBounds(octRow);

    // Right column: Keyswitches & CC
    auto rHeadRow = rightCol.removeFromTop(22);
    ksOctUpBtn.setBounds(rHeadRow.removeFromRight(68));
    rHeadRow.removeFromRight(5);
    ksOctDownBtn.setBounds(rHeadRow.removeFromRight(68));
    rHeadRow.removeFromRight(6);
    rightHeader.setBounds(rHeadRow);
    rightCol.removeFromTop(6);

    auto ksRow = [&](juce::Label& l, juce::Component& c) {
        auto line = rightCol.removeFromTop(25);
        l.setBounds(line.removeFromLeft(166));
        c.setBounds(line);
        rightCol.removeFromTop(7);
    };
    auto ksTestRow = [&](juce::Label& l, juce::ComboBox& cb, juce::TextButton& btn) {
        auto line = rightCol.removeFromTop(25);
        l.setBounds(line.removeFromLeft(166));
        btn.setBounds(line.removeFromRight(46));
        line.removeFromRight(5);
        cb.setBounds(line);
        rightCol.removeFromTop(7);
    };
    ksRow(pbRangeLbl, pbRangeSlider);
    ksTestRow(sustainLbl, sustainCombo, sustainTestBtn);
    ksTestRow(pmLbl, pmCombo, pmTestBtn);
    ksTestRow(deadLbl, deadCombo, deadTestBtn);
    ksTestRow(hopoLbl, hopoCombo, hopoTestBtn);
    ksTestRow(slideLbl, slideCombo, slideTestBtn);
    ksTestRow(harmLbl, harmCombo, harmTestBtn);
    ksTestRow(pinchHarmLbl, pinchHarmCombo, pinchHarmTestBtn);
    ksRow(downstrokeKsLbl, downstrokeKsCombo);
    ksRow(upstrokeKsLbl, upstrokeKsCombo);
    ksRow(strumSpreadLbl, strumSpreadSlider);
    ksRow(pmGateLbl, pmGateSlider);
    ksRow(vibDepthLbl, vibDepthSlider);
}

//==============================================================================
// DrumMapDialogComponent
//==============================================================================
static juce::String formatDrumMidiLabel(int midi) {
    int m = std::clamp(midi, 0, 127);
    return juce::String(m).paddedLeft(' ', 3) + "  |  " + midiNoteToKontaktName(m) + " (Kontakt) / " + midiNoteToName(m);
}

DrumMapDialogComponent::PieceRow::PieceRow(const DrumPieceInfo& infoIn,
                                           std::function<void(int, int)> onChangeCb,
                                           std::function<void(int)> onTestCb)
    : info(infoIn), onChange(std::move(onChangeCb)), onTest(std::move(onTestCb)) {
    for (int n = 0; n <= 127; ++n)
        noteCombo.addItem(formatDrumMidiLabel(n), n + 1);
    noteCombo.setWantsKeyboardFocus(false);
    noteCombo.onChange = [this]() {
        int outN = std::clamp(noteCombo.getSelectedId() - 1, 0, 127);
        int eff = std::clamp(outN + currentOctaveOffset * 12, 0, 127);
        effectiveLbl.setText(currentOctaveOffset == 0 ? "" : ("-> " + juce::String(eff) + " (" + midiNoteToKontaktName(eff) + ")"),
                             juce::dontSendNotification);
        if (onChange) onChange(info.midiNote, outN);
    };

    minusBtn.setWantsKeyboardFocus(false);
    minusBtn.onClick = [this]() {
        int cur = getMappedNote();
        if (cur > 0) {
            noteCombo.setSelectedId(cur, juce::sendNotificationSync);
        }
    };
    plusBtn.setWantsKeyboardFocus(false);
    plusBtn.onClick = [this]() {
        int cur = getMappedNote();
        if (cur < 127) {
            noteCombo.setSelectedId(cur + 2, juce::sendNotificationSync);
        }
    };

    testBtn.setButtonText(i18n::tr("Test", "Test"));
    testBtn.setWantsKeyboardFocus(false);
    testBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.35f));
    testBtn.onClick = [this]() {
        if (onTest) onTest(info.midiNote);
    };

    effectiveLbl.setFont(juce::Font(10.5f, juce::Font::bold));
    effectiveLbl.setColour(juce::Label::textColourId, theme::accentAmber);
    effectiveLbl.setJustificationType(juce::Justification::centredLeft);

    addAndMakeVisible(minusBtn);
    addAndMakeVisible(noteCombo);
    addAndMakeVisible(plusBtn);
    addAndMakeVisible(effectiveLbl);
    addAndMakeVisible(testBtn);
}

void DrumMapDialogComponent::PieceRow::setMappedNote(int outNote, int octaveOffset) {
    currentOctaveOffset = octaveOffset;
    int clamped = std::clamp(outNote, 0, 127);
    noteCombo.setSelectedId(clamped + 1, juce::dontSendNotification);
    int eff = std::clamp(clamped + octaveOffset * 12, 0, 127);
    effectiveLbl.setText(octaveOffset == 0 ? "" : ("-> " + juce::String(eff) + " (" + midiNoteToKontaktName(eff) + ")"),
                         juce::dontSendNotification);
    repaint();
}

int DrumMapDialogComponent::PieceRow::getMappedNote() const {
    return std::clamp(noteCombo.getSelectedId() - 1, 0, 127);
}

void DrumMapDialogComponent::PieceRow::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    bool remapped = (getMappedNote() != info.midiNote) || (currentOctaveOffset != 0);
    g.setColour(remapped ? theme::bgElevated.brighter(0.05f) : theme::bgPanel);
    g.fillRoundedRectangle(b.reduced(0.0f, 1.0f), 4.0f);

    // Category color strip
    auto catCol = getDrumCategoryColour(info.category);
    g.setColour(catCol);
    g.fillRoundedRectangle(2.0f, 4.0f, 4.0f, b.getHeight() - 8.0f, 2.0f);

    // GM TAB number badge
    auto gmRect = juce::Rectangle<float>(12.0f, 4.0f, 42.0f, b.getHeight() - 8.0f);
    g.setColour(theme::bgDarkest);
    g.fillRoundedRectangle(gmRect, 3.0f);
    g.setColour(catCol.brighter(0.2f));
    g.setFont(juce::Font(12.0f, juce::Font::bold));
    g.drawText(juce::String(info.midiNote), gmRect.toNearestInt(), juce::Justification::centred);

    // Piece name
    g.setColour(theme::textPrimary);
    g.setFont(juce::Font(12.2f, juce::Font::bold));
    juce::String pieceName = i18n::isTurkish() ? juce::String::fromUTF8(info.nameTr) : juce::String(info.nameEn);
    g.drawText(pieceName, 62, 0, 198, getHeight(), juce::Justification::centredLeft, true);

    // Arrow
    g.setColour(remapped ? theme::accentAmber : theme::textSecondary);
    g.setFont(juce::Font(12.0f, juce::Font::bold));
    g.drawText("->", 260, 0, 22, getHeight(), juce::Justification::centred);
}

void DrumMapDialogComponent::PieceRow::resized() {
    auto r = getLocalBounds().reduced(6, 3);
    r.removeFromLeft(280);
    testBtn.setBounds(r.removeFromRight(54));
    r.removeFromRight(6);
    if (currentOctaveOffset != 0) {
        effectiveLbl.setVisible(true);
        effectiveLbl.setBounds(r.removeFromRight(84));
        r.removeFromRight(4);
    } else {
        effectiveLbl.setVisible(false);
    }
    minusBtn.setBounds(r.removeFromLeft(24));
    r.removeFromLeft(3);
    plusBtn.setBounds(r.removeFromRight(24));
    r.removeFromRight(3);
    noteCombo.setBounds(r);
}

DrumMapDialogComponent::DrumMapDialogComponent(ArticulationMap currentMap,
                                               std::function<void(const ArticulationMap&)> onApplyCallback,
                                               std::function<void(int)> onTestMidiNoteCallback)
    : map(std::move(currentMap)),
      workingMap(map.drumNoteMap),
      workingOctaveOffset(map.drumMidiOctaveOffset),
      workingPresetName(map.drumMapPresetName),
      onApply(std::move(onApplyCallback)),
      onTestMidiNote(std::move(onTestMidiNoteCallback)) {

    presetLbl.setText(i18n::tr("Drum MIDI Preset:", "Davul MIDI Ön Ayarı:"), juce::dontSendNotification);
    presetLbl.setFont(juce::Font(12.5f, juce::Font::bold));
    addAndMakeVisible(presetLbl);

    const auto& presets = getDrumMidiPresets();
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        presetCombo.addItem(i18n::isTurkish() ? presets[static_cast<size_t>(i)].nameTr
                                              : presets[static_cast<size_t>(i)].nameEn,
                            i + 1);
    }
    const int customId = static_cast<int>(presets.size()) + 1;
    presetCombo.addItem(i18n::tr("Custom (User Edited)", "Özel (Kullanıcı Düzenlemesi)"), customId);
    presetCombo.onChange = [this, customId]() {
        int sel = presetCombo.getSelectedId();
        if (sel >= 1 && sel < customId) {
            applyPresetByIndex(sel - 1);
        } else {
            workingPresetName = "Custom";
            updatePresetHint();
        }
    };
    addAndMakeVisible(presetCombo);

    resetGmBtn.setButtonText(i18n::tr("Reset to GM", "GM'ye Sıfırla"));
    resetGmBtn.setWantsKeyboardFocus(false);
    resetGmBtn.onClick = [this]() {
        presetCombo.setSelectedId(1, juce::sendNotificationSync);
    };
    addAndMakeVisible(resetGmBtn);

    octaveLbl.setText(i18n::tr("Global Octave Shift:", "Genel Oktav Kaydırma:"), juce::dontSendNotification);
    octaveLbl.setFont(juce::Font(12.0f));
    addAndMakeVisible(octaveLbl);

    octaveCombo.addItem(i18n::tr("-1 Octave (-12 semitones)", "-1 Oktav (-12 yarım ton)"), 1);
    octaveCombo.addItem(i18n::tr("0 (Preset Default)", "0 (Ön Ayar Varsayılanı)"), 2);
    octaveCombo.addItem(i18n::tr("+1 Octave (+12 semitones)", "+1 Oktav (+12 yarım ton)"), 3);
    octaveCombo.setSelectedId(workingOctaveOffset < 0 ? 1 : (workingOctaveOffset > 0 ? 3 : 2), juce::dontSendNotification);
    octaveCombo.onChange = [this]() {
        int id = octaveCombo.getSelectedId();
        workingOctaveOffset = (id == 1) ? -1 : ((id == 3) ? +1 : 0);
        refreshRowsFromState();
    };
    addAndMakeVisible(octaveCombo);

    presetHintLbl.setFont(juce::Font(11.3f));
    presetHintLbl.setColour(juce::Label::textColourId, theme::accentCyan.brighter(0.15f));
    addAndMakeVisible(presetHintLbl);

    auto styleHdr = [](juce::Label& l, const juce::String& txt) {
        l.setText(txt, juce::dontSendNotification);
        l.setFont(juce::Font(11.0f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, theme::textSecondary);
    };
    styleHdr(colGmHdr,    i18n::tr("TAB #", "TAB #"));
    styleHdr(colPieceHdr, i18n::tr("DRUM PIECE (GM)", "DAVUL PARÇASI (GM)"));
    styleHdr(colOutHdr,   i18n::tr("OUTPUT VST MIDI NOTE (EDITABLE)", "ÇIKIŞ VST MIDI NOTASI (DÜZENLENEBİLİR)"));
    styleHdr(colTestHdr,  i18n::tr("AUDITION", "DİNLE"));
    addAndMakeVisible(colGmHdr);
    addAndMakeVisible(colPieceHdr);
    addAndMakeVisible(colOutHdr);
    addAndMakeVisible(colTestHdr);

    const auto& kit = getGmDrumKitTable();
    for (const auto& piece : kit) {
        auto row = std::make_unique<PieceRow>(
            piece,
            [this, customId](int gmNote, int newOutNote) {
                if (newOutNote == gmNote)
                    workingMap.erase(gmNote);
                else
                    workingMap[gmNote] = newOutNote;

                int matched = detectMatchingPresetIndex();
                if (matched >= 0) {
                    presetCombo.setSelectedId(matched + 1, juce::dontSendNotification);
                    workingPresetName = getDrumMidiPresets()[static_cast<size_t>(matched)].nameEn;
                } else {
                    presetCombo.setSelectedId(customId, juce::dontSendNotification);
                    workingPresetName = "Custom";
                }
                updatePresetHint();
            },
            [this](int gmNote) {
                if (!onTestMidiNote) return;
                int outN = gmNote;
                auto it = workingMap.find(gmNote);
                if (it != workingMap.end()) outN = it->second;
                int eff = std::clamp(outN + workingOctaveOffset * 12, 0, 127);
                onTestMidiNote(eff);
            });
        rowsContainer.addAndMakeVisible(*row);
        pieceRows.push_back(std::move(row));
    }

    rowsViewport.setViewedComponent(&rowsContainer, false);
    rowsViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(rowsViewport);

    footerHintLbl.setFont(juce::Font(11.0f));
    footerHintLbl.setColour(juce::Label::textColourId, theme::textSecondary);
    footerHintLbl.setText(i18n::tr(
        "TAB notation stays standard GM (36 Kick, 38 Snare, 42 HH). Outgoing playback, pad clicks & MIDI export use the mapped register above.",
        "TAB numaraları standart GM kalır (36 Kick, 38 Trampet, 42 HH). Çalma, pad önizleme ve MIDI dışa aktarım yukarıdaki register'ı kullanır."),
        juce::dontSendNotification);
    addAndMakeVisible(footerHintLbl);

    applyBtn.setButtonText(i18n::tr("Apply & Close", "Uygula ve Kapat"));
    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.3f));
    applyBtn.onClick = [this]() {
        if (onApply) onApply(buildResultMap());
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };
    addAndMakeVisible(applyBtn);

    int initialMatch = detectMatchingPresetIndex();
    if (initialMatch >= 0)
        presetCombo.setSelectedId(initialMatch + 1, juce::dontSendNotification);
    else
        presetCombo.setSelectedId(customId, juce::dontSendNotification);

    refreshRowsFromState();
    updatePresetHint();
    setSize(730, 620);
}

int DrumMapDialogComponent::detectMatchingPresetIndex() const {
    const auto& presets = getDrumMidiPresets();
    const auto& kit = getGmDrumKitTable();
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        const auto& p = presets[static_cast<size_t>(i)];
        bool allMatch = true;
        for (const auto& piece : kit) {
            int gm = piece.midiNote;
            int expected = gm;
            auto pit = p.gmToOutNote.find(gm);
            if (pit != p.gmToOutNote.end()) expected = pit->second;

            int actual = gm;
            auto wit = workingMap.find(gm);
            if (wit != workingMap.end()) actual = wit->second;

            if (actual != expected) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) return i;
    }
    return -1;
}

void DrumMapDialogComponent::applyPresetByIndex(int presetIdx) {
    const auto& presets = getDrumMidiPresets();
    if (presetIdx < 0 || presetIdx >= static_cast<int>(presets.size())) return;
    const auto& p = presets[static_cast<size_t>(presetIdx)];
    workingMap = p.gmToOutNote;
    workingPresetName = p.nameEn;
    workingOctaveOffset = 0;
    octaveCombo.setSelectedId(2, juce::dontSendNotification);
    refreshRowsFromState();
    updatePresetHint();
}

void DrumMapDialogComponent::refreshRowsFromState() {
    for (auto& row : pieceRows) {
        int gm = row->info.midiNote;
        int outN = gm;
        auto it = workingMap.find(gm);
        if (it != workingMap.end()) outN = it->second;
        row->setMappedNote(outN, workingOctaveOffset);
        row->resized();
    }
}

void DrumMapDialogComponent::updatePresetHint() {
    const auto& presets = getDrumMidiPresets();
    int sel = presetCombo.getSelectedId();
    if (sel >= 1 && sel <= static_cast<int>(presets.size())) {
        const auto& p = presets[static_cast<size_t>(sel - 1)];
        presetHintLbl.setText(i18n::isTurkish() ? p.hintTr : p.hintEn, juce::dontSendNotification);
    } else {
        presetHintLbl.setText(i18n::tr(
            "Custom Drum MIDI Register: edit any piece below and click 'Test' to hear your loaded drum VST live.",
            "Özel Davul MIDI Register'ı: aşağıdaki herhangi bir parçayı düzenleyip 'Test' ile yüklü davul VST'nizde anında dinleyin."),
            juce::dontSendNotification);
    }
}

ArticulationMap DrumMapDialogComponent::buildResultMap() const {
    ArticulationMap out = map;
    out.drumNoteMap = workingMap;
    out.drumMidiOctaveOffset = workingOctaveOffset;
    out.drumMapPresetName = workingPresetName.isNotEmpty() ? workingPresetName : juce::String("General MIDI (Standard - Default)");
    return out;
}

void DrumMapDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
    auto b = getLocalBounds().reduced(12);
    g.setColour(theme::borderSubtle);
    g.drawLine(static_cast<float>(b.getX()), 108.0f, static_cast<float>(b.getRight()), 108.0f, 1.0f);
    g.drawLine(static_cast<float>(b.getX()), static_cast<float>(getHeight() - 56),
               static_cast<float>(b.getRight()), static_cast<float>(getHeight() - 56), 1.0f);
}

void DrumMapDialogComponent::resized() {
    auto r = getLocalBounds().reduced(14);

    auto topRow = r.removeFromTop(28);
    presetLbl.setBounds(topRow.removeFromLeft(138));
    resetGmBtn.setBounds(topRow.removeFromRight(106));
    topRow.removeFromRight(8);
    presetCombo.setBounds(topRow);
    r.removeFromTop(6);

    auto octRow = r.removeFromTop(24);
    octaveLbl.setBounds(octRow.removeFromLeft(138));
    octaveCombo.setBounds(octRow.removeFromLeft(225));
    r.removeFromTop(4);

    presetHintLbl.setBounds(r.removeFromTop(30));
    r.removeFromTop(8);

    // Footer
    auto footer = r.removeFromBottom(38);
    applyBtn.setBounds(footer.removeFromRight(138).reduced(0, 3));
    footer.removeFromRight(10);
    footerHintLbl.setBounds(footer);
    r.removeFromBottom(8);

    // Column headers
    auto hdr = r.removeFromTop(20);
    colGmHdr.setBounds(hdr.removeFromLeft(62));
    colPieceHdr.setBounds(hdr.removeFromLeft(222));
    colTestHdr.setBounds(hdr.removeFromRight(76));
    colOutHdr.setBounds(hdr);
    r.removeFromTop(4);

    rowsViewport.setBounds(r);
    const int rowH = 30;
    const int contentW = std::max(560, rowsViewport.getWidth() - 16);
    rowsContainer.setSize(contentW, std::max(100, static_cast<int>(pieceRows.size()) * rowH + 6));
    for (size_t i = 0; i < pieceRows.size(); ++i)
        pieceRows[i]->setBounds(0, static_cast<int>(i) * rowH, contentW, rowH);
}

} // namespace notate
