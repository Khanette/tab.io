#include "ArticulationDialog.h"

namespace notate {

ArticulationDialogComponent::ArticulationDialogComponent(ArticulationMap currentMap,
                                                         std::function<void(const ArticulationMap&)> onApplyCallback)
    : map(std::move(currentMap)), onApply(std::move(onApplyCallback)) {
    presetCombo.addItem("Orange Tree Evolution (Velocity + Legato)", 1);
    presetCombo.addItem("Orange Tree Evolution (MIDI Guitar Ch 1-6 + KS)", 2);
    presetCombo.addItem("Orange Tree Evolution Bass (Rick / Roundwound)", 3);
    presetCombo.addItem("Shreddage 3 (TACT Keyswitches C-1..A-1 + Legato)", 4);
    presetCombo.addItem("Shreddage 3 (TACT Velocity Split + KS)", 5);
    presetCombo.addItem("Ample Guitar (Keyswitches C0-G0)", 6);
    presetCombo.addItem("Odin II / Metal Guitar", 7);
    presetCombo.addItem("Standard (Pitch Bend + CC)", 8);
    presetCombo.addItem("Oud / Ud (Natural Dynamics + Fretless Bend)", 9);
    presetCombo.onChange = [this]() {
        switch (presetCombo.getSelectedId()) {
            case 1: loadFromMap(ArticulationMap::createOrangeTreeEvolutionVelocity()); break;
            case 2: loadFromMap(ArticulationMap::createOrangeTreeEvolutionMidiGuitar()); break;
            case 3: loadFromMap(ArticulationMap::createOrangeTreeEvolutionBass()); break;
            case 4: loadFromMap(ArticulationMap::createShreddage3()); break;
            case 5: loadFromMap(ArticulationMap::createShreddage3Velocity()); break;
            case 6: loadFromMap(ArticulationMap::createAmpleGuitar()); break;
            case 7: loadFromMap(ArticulationMap::createOdinII()); break;
            case 8: loadFromMap(ArticulationMap::createStandard()); break;
            case 9: loadFromMap(ArticulationMap::createOud()); break;
            default: break;
        }
    };

    presetLbl.setText(i18n::tr("VST Articulation Preset:", "VST Artikülasyon Ön Ayarı:"), juce::dontSendNotification);
    leftHeader.setText(i18n::tr("VELOCITY BANDS & ENGINE RULES (EVOLUTION / SHREDDAGE 3)",
                                "VELOCİTY ARALIKLARI & MOTOR KURALLARI (EVOLUTION / SHREDDAGE 3)"),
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

    pbRangeSlider.setRange(1, 24, 1);
    pbRangeSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);

    strumSpreadSlider.setRange(0.008, 0.085, 0.002);
    strumSpreadSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);

    pmGateSlider.setRange(0.15, 0.90, 0.01);
    pmGateSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);

    vibDepthSlider.setRange(10, 127, 1);
    vibDepthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 22);

    for (auto* cb : { &sustainCombo, &pmCombo, &deadCombo, &hopoCombo, &slideCombo, &harmCombo, &pinchHarmCombo, &downstrokeKsCombo, &upstrokeKsCombo })
        populateNoteCombo(*cb);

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
        &presetLbl, &presetCombo, &leftHeader, &rightHeader,
        &useVelRangesToggle,
        &deadVelLbl, &deadVelRange, &deadVelVal,
        &pmVelLbl, &pmVelRange, &pmVelVal,
        &susVelLbl, &susVelRange, &susVelVal,
        &squealVelLbl, &squealVelRange, &squealVelVal,
        &nonLatchingKsToggle, &legatoHopoToggle, &legatoSlideToggle, &midiGuitarToggle, &sustainPedalToggle,
        &octaveLbl, &octaveCombo,
        &pbRangeLbl, &pbRangeSlider,
        &sustainLbl, &sustainCombo, &pmLbl, &pmCombo, &deadLbl, &deadCombo,
        &hopoLbl, &hopoCombo, &slideLbl, &slideCombo, &harmLbl, &harmCombo, &pinchHarmLbl, &pinchHarmCombo,
        &downstrokeKsLbl, &downstrokeKsCombo, &upstrokeKsLbl, &upstrokeKsCombo,
        &strumSpreadLbl, &strumSpreadSlider,
        &pmGateLbl, &pmGateSlider, &vibDepthLbl, &vibDepthSlider,
        &hintLabel, &applyBtn
    }) {
        addAndMakeVisible(c);
    }

    loadFromMap(map);
    setSize(780, 585);
}

void ArticulationDialogComponent::populateNoteCombo(juce::ComboBox& cb) {
    cb.addItem(i18n::tr("Disabled (None)", "Devre Dışı (Yok)"), 1);
    for (int midi = 0; midi <= 60; ++midi)
        cb.addItem("Kontakt " + midiNoteToKontaktName(midi) + "  /  " + midiNoteToName(midi)
                   + " (MIDI " + juce::String(midi) + ")", midi + 2);
}

void ArticulationDialogComponent::updatePresetHint(const juce::String& presetName) {
    if (presetName.containsIgnoreCase("Shreddage")) {
        hintLabel.setText(i18n::tr(
            "Shreddage 3 (TACT): Latching KS C-1 Sustain, C#-1 Mute, D-1 Slide, G-1 Choke, G#-1 Harmonics, A-1 Pinch; Legato overlap HO/PO, CC#1 Vibrato, CC#64 Let Ring, Pitch Bend +-2.",
            "Shreddage 3 (TACT): Latching KS C-1 Sustain, C#-1 Palm Mute, D-1 Slide, G-1 Choke, G#-1 Harmonik, A-1 Pinch; Legato örtüşmeli H/P, CC#1 Vibrato, CC#64 Let Ring, Pitch Bend +-2."),
            juce::dontSendNotification);
    } else if (presetName.containsIgnoreCase("Orange Tree")) {
        hintLabel.setText(i18n::tr(
            "Orange Tree Evolution: Matches Evolution Mapping velocity ranges (Dead/PM/Sustain/Squeal) + Legato overlap. For per-string routing, enable MIDI Guitar Mode + Kontakt Omni.",
            "Orange Tree Evolution: Evolution Mapping velocity aralıklarıyla (Dead/PM/Sustain/Squeal) + Legato örtüşmesiyle uyumludur. Tel bazlı kanal için MIDI Guitar Mode + Kontakt Omni açın."),
            juce::dontSendNotification);
    } else {
        hintLabel.setText(i18n::tr(
            "Tip: Kontakt displays Middle C (MIDI 60) as C3 (1 octave below C4). Both Kontakt and standard MIDI note names are shown in the Keyswitch dropdowns.",
            "İpucu: Kontakt orta Do'yu (MIDI 60) C3 olarak gösterir. Keyswitch listesinde hem Kontakt hem standart MIDI nota adları birlikte gösterilir."),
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
    rightHeader.setBounds(rightCol.removeFromTop(20));
    rightCol.removeFromTop(6);

    auto ksRow = [&](juce::Label& l, juce::Component& c) {
        auto line = rightCol.removeFromTop(25);
        l.setBounds(line.removeFromLeft(185));
        c.setBounds(line);
        rightCol.removeFromTop(7);
    };
    ksRow(pbRangeLbl, pbRangeSlider);
    ksRow(sustainLbl, sustainCombo);
    ksRow(pmLbl, pmCombo);
    ksRow(deadLbl, deadCombo);
    ksRow(hopoLbl, hopoCombo);
    ksRow(slideLbl, slideCombo);
    ksRow(harmLbl, harmCombo);
    ksRow(pinchHarmLbl, pinchHarmCombo);
    ksRow(downstrokeKsLbl, downstrokeKsCombo);
    ksRow(upstrokeKsLbl, upstrokeKsCombo);
    ksRow(strumSpreadLbl, strumSpreadSlider);
    ksRow(pmGateLbl, pmGateSlider);
    ksRow(vibDepthLbl, vibDepthSlider);
}

} // namespace notate
