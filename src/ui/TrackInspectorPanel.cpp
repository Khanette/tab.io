#include "TrackInspectorPanel.h"
#include "../audio/BuiltInFx.h"

namespace notate {

TrackInspectorPanel::TrackInspectorPanel(AudioEngine& engineRef)
    : engine(engineRef) {
    tracksHeader.setText("TRACKS & MIXER", juce::dontSendNotification);
    tracksHeader.setFont(juce::Font(11.5f, juce::Font::bold));
    tracksHeader.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(tracksHeader);

    addTrackBtn.setWantsKeyboardFocus(false);
    addTrackBtn.onClick = [this]() {
        juce::PopupMenu menu;
        menu.addItem(1, i18n::tr("6-String Electric Guitar (Standard E)", "6 Telli Elektro Gitar (Standard E)"));
        menu.addItem(2, i18n::tr("6-String Guitar (Drop D)", "6 Telli Gitar (Drop D)"));
        menu.addItem(3, i18n::tr("7-String Guitar (Standard B)", "7 Telli Gitar (Standard B)"));
        menu.addItem(6, i18n::tr("8-String Guitar (Standard F#)", "8 Telli Gitar (Standard F#)"));
        menu.addSeparator();
        menu.addItem(4, i18n::tr("4-String Bass Guitar", "4 Telli Bas Gitar"));
        menu.addItem(7, i18n::tr("5-String Bass Guitar", "5 Telli Bas Gitar"));
        menu.addSeparator();
        menu.addItem(8, i18n::tr("Turkish Oud (D A E B F# C#)", "Türk Udu (Re La Mi Si Fa# Do#)"));
        menu.addItem(9, i18n::tr("Arabic Oud (C G D A F C)", "Arap Udu (Do Sol Re La Fa Do)"));
        menu.addSeparator();
        menu.addItem(5, i18n::tr("Drums / Percussion (GM Ch 10)", "Davul / Perküsyon (GM Ch 10)"));
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addTrackBtn),
            [this](int res) {
                if (!onAddTrackRequested) return;
                if (res == 1) onAddTrackRequested("guitar6");
                else if (res == 2) onAddTrackRequested("dropd");
                else if (res == 3) onAddTrackRequested("guitar7");
                else if (res == 6) onAddTrackRequested("guitar8");
                else if (res == 4) onAddTrackRequested("bass4");
                else if (res == 7) onAddTrackRequested("bass5");
                else if (res == 8) onAddTrackRequested("oud_tr");
                else if (res == 9) onAddTrackRequested("oud_ar");
                else if (res == 5) onAddTrackRequested("drums");
            });
    };
    addAndMakeVisible(addTrackBtn);

    trackSettingsBtn.setWantsKeyboardFocus(false);
    trackSettingsBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.5f));
    trackSettingsBtn.onClick = [this]() {
        if (onOpenTrackSettings)
            onOpenTrackSettings(activeTrackIndex);
    };
    addAndMakeVisible(trackSettingsBtn);

    delTrackBtn.setWantsKeyboardFocus(false);
    delTrackBtn.setColour(juce::TextButton::buttonColourId, theme::accentRed.darker(0.55f));
    delTrackBtn.setTooltip("Delete Active Track");
    delTrackBtn.onClick = [this]() {
        if (onDeleteTrackRequested)
            onDeleteTrackRequested(activeTrackIndex);
    };
    addAndMakeVisible(delTrackBtn);

    trackListBox.setModel(this);
    trackListBox.setRowHeight(38);
    trackListBox.setWantsKeyboardFocus(false);
    trackListBox.addMouseListener(this, true);
    addAndMakeVisible(trackListBox);

    trackNameLabel.setFont(juce::Font(14.0f, juce::Font::bold));
    trackNameLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    trackNameLabel.setEditable(false, true, false);
    trackNameLabel.onTextChange = [this]() {
        if (song && activeTrackIndex >= 0 && activeTrackIndex < static_cast<int>(song->tracks.size())) {
            song->tracks[static_cast<size_t>(activeTrackIndex)].name = trackNameLabel.getText();
            trackListBox.repaint();
            if (onTrackSettingsChanged) onTrackSettingsChanged();
        }
    };
    addAndMakeVisible(trackNameLabel);

    tuningCombo.setWantsKeyboardFocus(false);
    tuningCombo.addItem("Standard E (E A D G B e)", 1);
    tuningCombo.addItem("Drop D (D A D G B e)", 2);
    tuningCombo.addItem("Eb Standard (Eb Ab Db Gb Bb eb)", 3);
    tuningCombo.addItem("D Standard (D G C F A d)", 4);
    tuningCombo.addItem("Drop C (C G C F A d)", 5);
    tuningCombo.addItem("4-String Bass (E A D G)", 6);
    tuningCombo.addItem("Turkish Oud (C# F# B E A D)", 7);
    tuningCombo.addItem("Turkish Oud Alt-E (E A B E A D)", 8);
    tuningCombo.addItem("Arabic Oud (C F A D G C)", 9);
    tuningCombo.onChange = [this]() {
        if (!song || activeTrackIndex < 0 || activeTrackIndex >= static_cast<int>(song->tracks.size())) return;
        auto& tr = song->tracks[static_cast<size_t>(activeTrackIndex)];
        if (tr.isPercussion) return;
        switch (tuningCombo.getSelectedId()) {
            case 1: tr.stringTuning = { 64, 59, 55, 50, 45, 40 }; tr.clef = ClefType::TrebleGuitar; tr.isOud = false; break;
            case 2: tr.stringTuning = { 64, 59, 55, 50, 45, 38 }; tr.clef = ClefType::TrebleGuitar; tr.isOud = false; break;
            case 3: tr.stringTuning = { 63, 58, 54, 49, 44, 39 }; tr.clef = ClefType::TrebleGuitar; tr.isOud = false; break;
            case 4: tr.stringTuning = { 62, 57, 53, 48, 43, 38 }; tr.clef = ClefType::TrebleGuitar; tr.isOud = false; break;
            case 5: tr.stringTuning = { 62, 57, 53, 48, 43, 36 }; tr.clef = ClefType::TrebleGuitar; tr.isOud = false; break;
            case 6: tr.stringTuning = { 43, 38, 33, 28 };         tr.clef = ClefType::Bass;         tr.isOud = false; break;
            case 7: tr.stringTuning = { 62, 57, 52, 47, 42, 37 }; tr.clef = ClefType::TrebleGuitar; if (!tr.isOud) tr.articulation = ArticulationMap::createOud(); tr.isOud = true; tr.fretCount = 15; break;
            case 8: tr.stringTuning = { 62, 57, 52, 47, 45, 40 }; tr.clef = ClefType::TrebleGuitar; if (!tr.isOud) tr.articulation = ArticulationMap::createOud(); tr.isOud = true; tr.fretCount = 15; break;
            case 9: tr.stringTuning = { 60, 55, 50, 45, 41, 36 }; tr.clef = ClefType::TrebleGuitar; if (!tr.isOud) tr.articulation = ArticulationMap::createOud(); tr.isOud = true; tr.fretCount = 15; break;
            default: break;
        }
        int maxStr = std::max(1, tr.getStringCount());
        for (auto& meas : tr.measures) {
            for (auto& beat : meas.beats) {
                beat.notes.erase(std::remove_if(beat.notes.begin(), beat.notes.end(),
                    [maxStr](const Note& n) { return n.stringIndex >= maxStr; }), beat.notes.end());
                if (beat.notes.empty()) beat.isRest = true;
            }
        }
        refreshDisplay();
        if (onTrackSettingsChanged) onTrackSettingsChanged();
    };
    addAndMakeVisible(tuningCombo);

    muteBtn.setClickingTogglesState(true);
    muteBtn.setWantsKeyboardFocus(false);
    muteBtn.setColour(juce::TextButton::buttonOnColourId, theme::accentRed.darker(0.2f));
    muteBtn.onClick = [this]() {
        if (song && activeTrackIndex < static_cast<int>(song->tracks.size())) {
            song->tracks[static_cast<size_t>(activeTrackIndex)].muted = muteBtn.getToggleState();
            trackListBox.repaint();
            if (onMixerChanged) onMixerChanged();
        }
    };
    addAndMakeVisible(muteBtn);

    soloBtn.setClickingTogglesState(true);
    soloBtn.setWantsKeyboardFocus(false);
    soloBtn.setColour(juce::TextButton::buttonOnColourId, theme::accentAmber.darker(0.2f));
    soloBtn.onClick = [this]() {
        if (song && activeTrackIndex < static_cast<int>(song->tracks.size())) {
            song->tracks[static_cast<size_t>(activeTrackIndex)].soloed = soloBtn.getToggleState();
            trackListBox.repaint();
            if (onMixerChanged) onMixerChanged();
        }
    };
    addAndMakeVisible(soloBtn);

    volCaption.setText("Vol", juce::dontSendNotification);
    volCaption.setFont(juce::Font(11.0f));
    volCaption.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(volCaption);

    volumeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    volumeSlider.setRange(0.0, 1.5, 0.01);
    volumeSlider.setValue(0.85, juce::dontSendNotification);
    volumeSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 20);
    volumeSlider.setWantsKeyboardFocus(false);
    volumeSlider.onValueChange = [this]() {
        if (song && activeTrackIndex < static_cast<int>(song->tracks.size())) {
            song->tracks[static_cast<size_t>(activeTrackIndex)].volume = static_cast<float>(volumeSlider.getValue());
            if (onMixerChanged) onMixerChanged();
        }
    };
    addAndMakeVisible(volumeSlider);

    panCaption.setText("Pan", juce::dontSendNotification);
    panCaption.setFont(juce::Font(11.0f));
    panCaption.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(panCaption);

    panSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    panSlider.setRange(-1.0, 1.0, 0.02);
    panSlider.setValue(0.0, juce::dontSendNotification);
    panSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 20);
    panSlider.setWantsKeyboardFocus(false);
    panSlider.onValueChange = [this]() {
        if (song && activeTrackIndex < static_cast<int>(song->tracks.size())) {
            song->tracks[static_cast<size_t>(activeTrackIndex)].pan = static_cast<float>(panSlider.getValue());
            if (onMixerChanged) onMixerChanged();
        }
    };
    addAndMakeVisible(panSlider);

    // VST / VST3 Instrument rack
    vstiHeader.setText("VSTi / VST3 INSTRUMENT (REAL-TIME)", juce::dontSendNotification);
    vstiHeader.setFont(juce::Font(11.0f, juce::Font::bold));
    vstiHeader.setColour(juce::Label::textColourId, theme::accentCyan);
    addAndMakeVisible(vstiHeader);

    vstiLoadBtn.setWantsKeyboardFocus(false);
    vstiLoadBtn.onClick = [this]() {
        auto builtIns = BuiltInFxRegistry::getInstrumentDescriptions();
        if (!builtIns.isEmpty() && onQuickLoadInstrument) {
            juce::PopupMenu menu;
            menu.addSectionHeader(i18n::tr("Built-in Studio Instruments (Instant)", "Dahili Stüdyo Enstrümanları (Hazır)"));
            for (int bi = 0; bi < builtIns.size(); ++bi)
                menu.addItem(100 + bi, builtIns[bi].name);
            menu.addSeparator();
            menu.addItem(1, i18n::tr("Browse All VSTi / VST3 Instruments...", "Tüm VSTi / VST3 Enstrümanlara Göz At..."));

            int targetTrack = activeTrackIndex;
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&vstiLoadBtn),
                [this, targetTrack, builtIns](int chosen) {
                    if (chosen == 1) {
                        if (onRequestLoadPlugin) onRequestLoadPlugin(targetTrack, true, -1);
                    } else if (chosen >= 100 && chosen < 100 + builtIns.size()) {
                        if (onQuickLoadInstrument) onQuickLoadInstrument(targetTrack, builtIns[chosen - 100]);
                    }
                });
        } else if (onRequestLoadPlugin) {
            onRequestLoadPlugin(activeTrackIndex, true, -1);
        }
    };
    vstiGuiBtn.setWantsKeyboardFocus(false);
    vstiGuiBtn.setTooltip("Open VST3 Plugin Window");
    vstiGuiBtn.onClick = [this]() { engine.openTrackInstrumentEditor(activeTrackIndex); };
    vstiBypassBtn.setClickingTogglesState(true);
    vstiBypassBtn.setWantsKeyboardFocus(false);
    vstiBypassBtn.setTooltip("Bypass Instrument");
    vstiBypassBtn.onClick = [this]() {
        engine.setTrackInstrumentBypassed(activeTrackIndex, vstiBypassBtn.getToggleState());
    };
    vstiRemoveBtn.setWantsKeyboardFocus(false);
    vstiRemoveBtn.setTooltip("Unload Instrument");
    vstiRemoveBtn.onClick = [this]() {
        engine.removeTrackInstrument(activeTrackIndex);
        refreshDisplay();
    };

    addAndMakeVisible(vstiLoadBtn);
    addAndMakeVisible(vstiGuiBtn);
    addAndMakeVisible(vstiBypassBtn);
    addAndMakeVisible(vstiRemoveBtn);

    // VST / VST3 FX Chain
    fxHeader.setText("VST / VST3 FX CHAIN (AMP / CAB / FX)", juce::dontSendNotification);
    fxHeader.setFont(juce::Font(11.0f, juce::Font::bold));
    fxHeader.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(fxHeader);

    for (int i = 0; i < 4; ++i) {
        auto& row = fxRows[static_cast<size_t>(i)];
        row.loadBtn.setButtonText("+ FX Slot " + juce::String(i + 1));
        row.loadBtn.setWantsKeyboardFocus(false);
        row.loadBtn.addMouseListener(this, false);
        row.loadBtn.onClick = [this, i]() {
            if (suppressNextFxClick) {
                suppressNextFxClick = false;
                return;
            }
            auto builtIns = BuiltInFxRegistry::getDescriptions();
            if (!builtIns.isEmpty() && onQuickLoadFx) {
                juce::PopupMenu menu;
                menu.addSectionHeader(i18n::tr("Built-in Studio FX (Instant)", "Dahili Stüdyo FX (Hazır)"));
                for (int bi = 0; bi < builtIns.size(); ++bi)
                    menu.addItem(100 + bi, builtIns[bi].name);
                menu.addSeparator();
                menu.addItem(1, i18n::tr("Browse All VST2 / VST3 / Built-in FX...", "Tüm VST2 / VST3 / Dahili FX'lere Göz At..."));

                int targetTrack = activeTrackIndex;
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&fxRows[static_cast<size_t>(i)].loadBtn),
                    [this, targetTrack, i, builtIns](int chosen) {
                        if (chosen == 1) {
                            if (onRequestLoadPlugin) onRequestLoadPlugin(targetTrack, false, i);
                        } else if (chosen >= 100 && chosen < 100 + builtIns.size()) {
                            if (onQuickLoadFx) onQuickLoadFx(targetTrack, i, builtIns[chosen - 100]);
                        }
                    });
            } else if (onRequestLoadPlugin) {
                onRequestLoadPlugin(activeTrackIndex, false, i);
            }
        };
        row.guiBtn.setWantsKeyboardFocus(false);
        row.guiBtn.onClick = [this, i]() { engine.openTrackFxEditor(activeTrackIndex, i); };
        row.bypassBtn.setClickingTogglesState(true);
        row.bypassBtn.setWantsKeyboardFocus(false);
        row.bypassBtn.onClick = [this, i]() {
            engine.setTrackFxBypassed(activeTrackIndex, i, fxRows[static_cast<size_t>(i)].bypassBtn.getToggleState());
        };
        row.removeBtn.setWantsKeyboardFocus(false);
        row.removeBtn.onClick = [this, i]() {
            engine.removeTrackFx(activeTrackIndex, i);
            refreshDisplay();
        };

        addAndMakeVisible(row.loadBtn);
        addAndMakeVisible(row.guiBtn);
        addAndMakeVisible(row.bypassBtn);
        addAndMakeVisible(row.removeBtn);
    }

    articulationBtn.setWantsKeyboardFocus(false);
    articulationBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.45f));
    articulationBtn.onClick = [this]() {
        if (onOpenArticulationDialog)
            onOpenArticulationDialog(activeTrackIndex);
    };
    addAndMakeVisible(articulationBtn);

    applyLanguage();
}

TrackInspectorPanel::~TrackInspectorPanel() {
    trackListBox.removeMouseListener(this);
    for (auto& row : fxRows)
        row.loadBtn.removeMouseListener(this);
}

void TrackInspectorPanel::drawInstrumentIcon(juce::Graphics& g, const Track& tr, juce::Rectangle<float> bounds) {
    // Sleek dark icon well with subtle track-color frame
    g.setColour(theme::bgDarkest.withAlpha(0.88f));
    g.fillRoundedRectangle(bounds, 5.0f);
    g.setColour(tr.colour.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 5.0f, 1.0f);

    auto inner = bounds.reduced(3.5f);
    float cx = inner.getCentreX();
    float cy = inner.getCentreY();
    float w = inner.getWidth();
    float h = inner.getHeight();
    auto col = tr.colour.brighter(0.28f);

    juce::String lowName = tr.name.toLowerCase();
    bool isDrums    = tr.isPercussion;
    bool isOud      = !isDrums && (tr.isOud || lowName.contains("oud") || lowName == "ud" || lowName.startsWith("ud ") || lowName.contains(" ud") || lowName.contains("türk ud"));
    bool isBass     = !isDrums && !isOud && (tr.clef == ClefType::Bass || lowName.contains("bass") || lowName.contains("bas"));
    bool isKeys     = !isDrums && !isOud && (lowName.contains("piano") || lowName.contains("key") || lowName.contains("synth")
                                || lowName.contains("organ") || lowName.contains("klavye") || lowName.contains("piyano")
                                || lowName.contains("pad"));
    bool isVocals   = !isDrums && !isOud && (lowName.contains("vocal") || lowName.contains("voice") || lowName.contains("vokal") || lowName.contains("sing"));
    bool isAcoustic = !isDrums && !isOud && !isBass && !isKeys && !isVocals && (lowName.contains("acoustic") || lowName.contains("nylon")
                                || lowName.contains("classical") || lowName.contains("akustik") || lowName.contains("klasik"));

    if (isDrums) {
        // Stylized Drum Kit: Kick drum in center + snare/floor tom + crash cymbal + crossed sticks
        g.setColour(col.withAlpha(0.85f));
        // Cymbal stand & top crash
        g.drawLine(inner.getX() + w * 0.18f, inner.getBottom() - 1.0f, inner.getX() + w * 0.18f, inner.getY() + 3.5f, 1.1f);
        g.drawLine(inner.getX() + 0.5f, inner.getY() + 3.5f, inner.getX() + w * 0.38f, inner.getY() + 2.0f, 1.7f);
        // Right ride cymbal
        g.drawLine(inner.getRight() - w * 0.16f, inner.getBottom() - 1.0f, inner.getRight() - w * 0.16f, inner.getY() + 4.5f, 1.1f);
        g.drawLine(inner.getRight() - w * 0.36f, inner.getY() + 3.0f, inner.getRight() - 0.5f, inner.getY() + 5.0f, 1.7f);
        // Kick drum circle
        float kr = std::min(w, h) * 0.29f;
        float kcy = inner.getBottom() - kr - 0.5f;
        g.setColour(col.withAlpha(0.28f));
        g.fillEllipse(cx - kr, kcy - kr, kr * 2.0f, kr * 2.0f);
        g.setColour(col);
        g.drawEllipse(cx - kr, kcy - kr, kr * 2.0f, kr * 2.0f, 1.4f);
        // Kick resonant port dot
        g.fillEllipse(cx + kr * 0.25f, kcy + kr * 0.15f, 2.2f, 2.2f);
        // Rack toms above kick
        g.fillRoundedRectangle(cx - kr - 1.2f, kcy - kr - 4.2f, kr * 0.95f, 3.6f, 1.2f);
        g.fillRoundedRectangle(cx + 1.2f,      kcy - kr - 4.2f, kr * 0.95f, 3.6f, 1.2f);
        return;
    }

    if (isKeys) {
        // Miniature Piano Keyboard (5 white keys + 3 black keys)
        auto kb = inner.reduced(0.5f, 2.5f);
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.fillRoundedRectangle(kb, 1.8f);
        g.setColour(theme::bgDarkest);
        float kw = kb.getWidth() / 5.0f;
        for (int i = 1; i < 5; ++i)
            g.drawLine(kb.getX() + i * kw, kb.getY(), kb.getX() + i * kw, kb.getBottom(), 0.9f);
        float bw = kw * 0.62f;
        float bh = kb.getHeight() * 0.58f;
        for (int idx : { 0, 1, 3 })
            g.fillRect(kb.getX() + (idx + 1) * kw - bw * 0.5f, kb.getY(), bw, bh);
        g.setColour(col);
        g.drawRoundedRectangle(kb, 1.8f, 1.1f);
        return;
    }

    if (isVocals) {
        // Studio Condenser Microphone
        g.setColour(col);
        float mw = w * 0.36f;
        float mh = h * 0.54f;
        g.fillRoundedRectangle(cx - mw * 0.5f, inner.getY() + 1.0f, mw, mh, mw * 0.45f);
        // Cradle arc
        juce::Path cradle;
        cradle.addArc(cx - mw * 0.85f, inner.getY() + mh * 0.35f, mw * 1.7f, mh * 0.85f,
                      juce::MathConstants<float>::pi * 0.6f, juce::MathConstants<float>::pi * 1.4f, true);
        g.strokePath(cradle, juce::PathStrokeType(1.3f));
        g.drawLine(cx, inner.getY() + mh * 1.2f, cx, inner.getBottom() - 1.0f, 1.3f);
        g.drawLine(cx - w * 0.25f, inner.getBottom() - 1.0f, cx + w * 0.25f, inner.getBottom() - 1.0f, 1.4f);
        return;
    }

    // Diagonal Guitars / Oud rotated cleanly from bottom-left to top-right
    auto rot = juce::AffineTransform::rotation(-0.785398f, cx, cy); // -45 deg

    if (isOud) {
        // Iconic Pear-Shaped Oud / Ud silhouette with circular rosette & sharply bent-back pegbox!
        juce::Path pear;
        pear.startNewSubPath(cx - 8.6f, cy);
        pear.cubicTo(cx - 8.6f, cy - 5.4f, cx - 2.2f, cy - 5.6f, cx + 2.6f, cy - 1.5f);
        pear.lineTo(cx + 2.6f, cy + 1.5f);
        pear.cubicTo(cx - 2.2f, cy + 5.6f, cx - 8.6f, cy + 5.4f, cx - 8.6f, cy);
        pear.closeSubPath();
        g.setColour(col);
        g.fillPath(pear, rot);

        // Short fretless Oud neck + signature sharply angled-back pegbox!
        juce::Path neck;
        neck.addRectangle(cx + 2.2f, cy - 1.25f, 5.8f, 2.5f);
        neck.startNewSubPath(cx + 7.8f, cy - 1.25f);
        neck.lineTo(cx + 11.4f, cy + 1.8f); // Iconic bent-back pegbox angle
        neck.lineTo(cx + 10.1f, cy + 3.2f);
        neck.lineTo(cx + 7.2f, cy + 1.25f);
        neck.closeSubPath();
        g.setColour(juce::Colour(0xffe8d5b5));
        g.fillPath(neck, rot);

        // Decorative dark Oud soundhole rosette
        juce::Path rosette;
        rosette.addEllipse(cx - 4.4f, cy - 2.0f, 4.0f, 4.0f);
        g.setColour(theme::bgDarkest);
        g.fillPath(rosette, rot);
        g.setColour(juce::Colour(0xfff2c97d).withAlpha(0.85f));
        g.strokePath(rosette, juce::PathStrokeType(0.8f), rot);
        return;
    }

    if (isAcoustic) {
        // Classic figure-8 Acoustic / Classical Guitar with round soundhole
        juce::Path body;
        body.addEllipse(cx - 8.2f, cy - 4.4f, 8.0f, 8.8f); // Lower bout
        body.addEllipse(cx - 2.6f, cy - 3.5f, 6.2f, 7.0f); // Upper bout
        g.setColour(col.withAlpha(0.88f));
        g.fillPath(body, rot);

        // Neck + headstock
        juce::Path neck;
        neck.addRectangle(cx + 2.8f, cy - 1.2f, 7.4f, 2.4f);
        neck.addRoundedRectangle(cx + 9.4f, cy - 1.9f, 3.0f, 3.8f, 0.8f);
        g.setColour(col.brighter(0.18f));
        g.fillPath(neck, rot);

        // Dark soundhole
        juce::Path hole;
        hole.addEllipse(cx - 2.2f, cy - 1.7f, 3.4f, 3.4f);
        g.setColour(theme::bgDarkest);
        g.fillPath(hole, rot);
        return;
    }

    if (isBass) {
        // Sleek Long-Scale Double-Cutaway Bass Guitar
        juce::Path body;
        body.startNewSubPath(cx - 8.6f, cy);
        body.cubicTo(cx - 8.6f, cy - 4.4f, cx - 2.4f, cy - 4.8f, cx + 1.4f, cy - 3.4f); // Long upper bass horn
        body.lineTo(cx + 0.2f, cy - 1.3f);
        body.lineTo(cx + 0.2f, cy + 1.3f);
        body.lineTo(cx + 0.6f, cy + 3.0f);  // Shorter lower horn
        body.cubicTo(cx - 2.8f, cy + 4.5f, cx - 8.6f, cy + 4.2f, cx - 8.6f, cy);
        body.closeSubPath();
        g.setColour(col);
        g.fillPath(body, rot);

        // Extra-long bass neck + 4-in-line headstock
        juce::Path neck;
        neck.addRectangle(cx + 0.0f, cy - 1.05f, 9.6f, 2.1f);
        neck.addRoundedRectangle(cx + 9.2f, cy - 2.1f, 3.4f, 3.2f, 1.0f);
        g.setColour(juce::Colour(0xffe6edf7).withAlpha(0.9f));
        g.fillPath(neck, rot);

        // Split-coil bass pickup highlight
        juce::Path pu;
        pu.addRectangle(cx - 4.4f, cy - 2.2f, 1.6f, 4.4f);
        g.setColour(theme::bgDarkest);
        g.fillPath(pu, rot);
        return;
    }

    // Electric Guitar (6 / 7 / 8 string): Double-cutaway solid-body silhouette
    juce::Path body;
    body.startNewSubPath(cx - 8.2f, cy);
    body.cubicTo(cx - 8.2f, cy - 4.5f, cx - 3.0f, cy - 4.5f, cx + 1.0f, cy - 3.2f); // Upper horn
    body.lineTo(cx + 0.4f, cy - 1.3f);
    body.lineTo(cx + 0.4f, cy + 1.3f);
    body.lineTo(cx + 1.2f, cy + 3.1f);  // Lower horn
    body.cubicTo(cx - 2.8f, cy + 4.4f, cx - 8.2f, cy + 4.5f, cx - 8.2f, cy);
    body.closeSubPath();
    g.setColour(col);
    g.fillPath(body, rot);

    // Neck + angled electric headstock
    juce::Path neck;
    neck.addRectangle(cx + 0.2f, cy - 1.15f, 8.6f, 2.3f);
    neck.startNewSubPath(cx + 8.6f, cy - 1.3f);
    neck.lineTo(cx + 12.2f, cy - 2.4f);
    neck.lineTo(cx + 11.8f, cy + 1.5f);
    neck.lineTo(cx + 8.6f, cy + 1.2f);
    neck.closeSubPath();
    g.setColour(juce::Colour(0xffe6edf7).withAlpha(0.92f));
    g.fillPath(neck, rot);

    // Dual humbucker pickups
    juce::Path pickups;
    pickups.addRectangle(cx - 5.2f, cy - 2.2f, 1.5f, 4.4f);
    pickups.addRectangle(cx - 2.4f, cy - 2.2f, 1.5f, 4.4f);
    g.setColour(theme::bgDarkest.withAlpha(0.88f));
    g.fillPath(pickups, rot);

    // Subtle extended-range string count badge (7 / 8)
    int nStr = tr.getStringCount();
    if (nStr >= 7) {
        g.setColour(theme::accentAmber);
        g.setFont(juce::Font(9.0f, juce::Font::bold));
        g.drawText(juce::String(nStr), static_cast<int>(bounds.getRight() - 9.0f),
                   static_cast<int>(bounds.getBottom() - 10.0f), 8, 9, juce::Justification::centred);
    }
}

void TrackInspectorPanel::applyLanguage() {
    tracksHeader.setText(i18n::tr("TRACKS & MIXER", "KANALLAR"), juce::dontSendNotification);
    addTrackBtn.setButtonText(i18n::tr("+ Track", "+ Kanal"));
    trackSettingsBtn.setButtonText(i18n::tr("Settings", "Ayarlar"));
    trackSettingsBtn.setTooltip(i18n::tr("Track Settings (Tuning, Capo, Strings, Color, Type)",
                                         "Kanal Ayarları (Akort, Kapo, Tel, Renk, Tür)"));
    delTrackBtn.setButtonText(i18n::tr("Del", "Sil"));
    delTrackBtn.setTooltip(i18n::tr("Delete Active Track", "Aktif Kanalı Sil"));
    muteBtn.setButtonText(i18n::tr("Mute", "Sessiz"));
    soloBtn.setButtonText(i18n::tr("Solo", "Solo"));
    volCaption.setText(i18n::tr("Vol", "Ses"), juce::dontSendNotification);
    vstiHeader.setText(i18n::tr("VSTi / VST3 INSTRUMENT (REAL-TIME)", "VSTi / VST3 ENSTRÜMAN (GERÇEK ZAMANLI)"), juce::dontSendNotification);
    vstiGuiBtn.setTooltip(i18n::tr("Open VST Plugin Window", "VST Eklenti Penceresini Aç"));
    vstiBypassBtn.setTooltip(i18n::tr("Bypass Instrument", "Enstrümanı Bypass Et"));
    vstiRemoveBtn.setTooltip(i18n::tr("Unload Instrument", "Enstrümanı Kaldır"));
    fxHeader.setText(i18n::tr("VST / VST3 FX CHAIN (AMP / CAB / FX)", "VST / VST3 EFEKT ZİNCİRİ (AMP / CAB / FX)"), juce::dontSendNotification);
    articulationBtn.setButtonText(i18n::tr("Articulation & Keyswitches...", "Artikülasyon & Keyswitch..."));
    refreshDisplay();
}

void TrackInspectorPanel::setSongAndTrack(Song* songPtr, int activeTrackIdx) {
    song = songPtr;
    activeTrackIndex = activeTrackIdx;
    refreshDisplay();
}

void TrackInspectorPanel::refreshDisplay() {
    trackListBox.updateContent();
    if (!song || song->tracks.empty()) return;
    activeTrackIndex = std::clamp(activeTrackIndex, 0, static_cast<int>(song->tracks.size()) - 1);
    trackListBox.selectRow(activeTrackIndex, false, true);

    const auto& tr = song->tracks[static_cast<size_t>(activeTrackIndex)];
    trackNameLabel.setText(tr.name, juce::dontSendNotification);
    muteBtn.setToggleState(tr.muted, juce::dontSendNotification);
    soloBtn.setToggleState(tr.soloed, juce::dontSendNotification);
    volumeSlider.setValue(tr.volume, juce::dontSendNotification);
    panSlider.setValue(tr.pan, juce::dontSendNotification);

    bool canDelete = song->tracks.size() > 1;
    delTrackBtn.setEnabled(canDelete);
    delTrackBtn.setAlpha(canDelete ? 1.0f : 0.4f);

    if (tr.isPercussion) {
        tuningCombo.setEnabled(false);
        tuningCombo.setText(i18n::tr("Drums / GM Percussion (Ch ", "Davul / GM Perküsyon (Ch ")
                            + juce::String(tr.midiChannel) + ")", juce::dontSendNotification);
    } else {
        tuningCombo.setEnabled(true);
        // Sync quick tuning combo label to current track's actual strings + capo
        juce::String tuningSummary;
        for (int i = tr.getStringCount() - 1; i >= 0; --i) {
            tuningSummary += midiNoteToName(tr.stringTuning[static_cast<size_t>(i)]);
            if (i > 0) tuningSummary += " ";
        }
        if (tr.capo > 0)
            tuningSummary += "  [Capo " + juce::String(tr.capo) + "]";
        tuningCombo.setText(tuningSummary, juce::dontSendNotification);
    }

    // VST / VST3 Instrument slot display
    auto vstiName = engine.getTrackInstrumentName(activeTrackIndex);
    bool hasInst = vstiName.isNotEmpty();
    vstiLoadBtn.setButtonText(hasInst ? vstiName : i18n::tr("+ Load VSTi / VST3 Instrument...", "+ VSTi / VST3 Enstrüman Yükle..."));
    vstiLoadBtn.setColour(juce::TextButton::buttonColourId,
        hasInst ? theme::accentGreen.darker(0.55f) : theme::bgElevated);
    vstiGuiBtn.setEnabled(hasInst);
    vstiBypassBtn.setEnabled(hasInst);
    vstiBypassBtn.setToggleState(hasInst && engine.isTrackInstrumentBypassed(activeTrackIndex), juce::dontSendNotification);
    vstiRemoveBtn.setEnabled(hasInst);

    // FX Slots
    for (int i = 0; i < 4; ++i) {
        auto& row = fxRows[static_cast<size_t>(i)];
        auto fxName = engine.getTrackFxName(activeTrackIndex, i);
        bool hasFx = fxName.isNotEmpty();
        row.loadBtn.setButtonText(hasFx ? fxName : ("+ FX Slot " + juce::String(i + 1)));
        bool isBuiltInName = hasFx && BuiltInFxRegistry::isBuiltInName(fxName);
        row.loadBtn.setColour(juce::TextButton::buttonColourId,
            hasFx ? (isBuiltInName ? juce::Colour(0xff92400e) : theme::accentBlue.darker(0.55f)) : theme::bgElevated);
        row.guiBtn.setEnabled(hasFx);
        row.bypassBtn.setEnabled(hasFx);
        row.bypassBtn.setToggleState(hasFx && engine.isTrackFxBypassed(activeTrackIndex, i), juce::dontSendNotification);
        row.removeBtn.setEnabled(hasFx);
    }

    if (tr.isPercussion) {
        juce::String dmName = tr.articulation.drumMapPresetName.upToFirstOccurrenceOf("(", false, false).trim();
        if (dmName.isEmpty()) dmName = "General MIDI";
        articulationBtn.setButtonText(i18n::tr("Drum MIDI: ", "Davul MIDI: ") + dmName);
    } else {
        articulationBtn.setButtonText(i18n::tr("Articulation: ", "Artikülasyon: ") + tr.articulation.presetName.upToFirstOccurrenceOf("(", false, false).trim());
    }
    repaint();
}

void TrackInspectorPanel::updateMeters() {
    float nl = 0.0f, nr = 0.0f;
    engine.getTrackLevels(activeTrackIndex, nl, nr);
    if (std::abs(nl - meterL) > 0.01f || std::abs(nr - meterR) > 0.01f) {
        meterL = nl;
        meterR = nr;
        repaint();
    }
}

int TrackInspectorPanel::getNumRows() {
    return song ? static_cast<int>(song->tracks.size()) : 0;
}

void TrackInspectorPanel::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool rowIsSelected) {
    if (!song || row < 0 || row >= static_cast<int>(song->tracks.size())) return;
    const auto& tr = song->tracks[static_cast<size_t>(row)];
    const bool isBeingDragged = isDraggingTrackRow && (row == dragSourceRow);

    if (isBeingDragged)
        g.fillAll(theme::accentBlue.withAlpha(0.14f));
    else
        g.fillAll(rowIsSelected ? theme::accentBlue.withAlpha(0.26f) : (row % 2 == 0 ? theme::bgPanel.darker(0.08f) : theme::bgPanel));

    // Color accent strip
    g.setColour(isBeingDragged ? tr.colour.withAlpha(0.45f) : tr.colour);
    g.fillRect(0, 2, 4, height - 4);

    // Subtle 2x3 drag handle grip dots (⋮⋮)
    g.setColour((isBeingDragged || rowIsSelected) ? theme::textSecondary.withAlpha(0.85f) : theme::textSecondary.withAlpha(0.38f));
    float gx = 7.5f;
    float gyStart = static_cast<float>(height) * 0.5f - 5.5f;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 2; ++c)
            g.fillEllipse(gx + c * 3.8f, gyStart + r * 4.5f, 2.0f, 2.0f);
    }

    // Custom vector Instrument Icon badge
    auto iconRect = juce::Rectangle<float>(18.0f, (static_cast<float>(height) - 26.0f) * 0.5f, 26.0f, 26.0f);
    drawInstrumentIcon(g, tr, iconRect);

    // Track Name & Loaded VST subtitle
    const int textX = 50;
    const int textW = std::max(40, width - textX - 48);
    g.setColour(isBeingDragged ? theme::textPrimary.withAlpha(0.55f) : theme::textPrimary);
    g.setFont(juce::Font(12.8f, rowIsSelected ? juce::Font::bold : juce::Font::plain));
    g.drawText(tr.name, textX, 3, textW, 17, juce::Justification::left, true);

    auto instName = engine.getTrackInstrumentName(row);
    g.setColour((instName.isNotEmpty() ? theme::accentGreen : theme::textSecondary.withAlpha(0.72f))
                .withMultipliedAlpha(isBeingDragged ? 0.55f : 1.0f));
    g.setFont(juce::Font(10.6f));
    juce::String typeTag = tr.isPercussion ? "[DRUMS] "
        : (tr.isOud ? i18n::tr("[OUD] ", "[UD] ")
        : (tr.clef == ClefType::Bass ? "[BASS] " : ""));
    g.drawText(typeTag + (instName.isNotEmpty() ? ("VST: " + instName) : i18n::tr("No VST loaded", "VST yüklü değil")),
               textX, 20, textW, 14, juce::Justification::left, true);

    // M / S badges
    int badgeY = (height - 18) / 2;
    if (tr.muted) {
        g.setColour(theme::accentRed);
        g.fillRoundedRectangle(static_cast<float>(width - 42), static_cast<float>(badgeY), 18.0f, 18.0f, 3.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(10.0f, juce::Font::bold));
        g.drawText("M", width - 42, badgeY, 18, 18, juce::Justification::centred);
    }
    if (tr.soloed) {
        g.setColour(theme::accentAmber);
        g.fillRoundedRectangle(static_cast<float>(width - 22), static_cast<float>(badgeY), 18.0f, 18.0f, 3.0f);
        g.setColour(juce::Colours::black);
        g.setFont(juce::Font(10.0f, juce::Font::bold));
        g.drawText("S", width - 22, badgeY, 18, 18, juce::Justification::centred);
    }

    // Drag-and-drop visual feedback: subtle border on dragged row + glowing insertion line at target slot
    if (isBeingDragged) {
        g.setColour(theme::accentBlue.withAlpha(0.7f));
        g.drawRect(1, 1, width - 2, height - 2, 1);
    }

    const int numTracks = static_cast<int>(song->tracks.size());
    if (isDraggingTrackRow && dragInsertIndex >= 0) {
        auto drawDropLine = [&](float lineY) {
            g.setColour(theme::accentBlue);
            g.fillRect(6.0f, lineY - 1.25f, static_cast<float>(width) - 12.0f, 2.5f);
            g.fillEllipse(4.0f, lineY - 3.0f, 6.0f, 6.0f);
            g.fillEllipse(static_cast<float>(width) - 10.0f, lineY - 3.0f, 6.0f, 6.0f);
        };
        if (dragInsertIndex == row)
            drawDropLine(1.5f);
        else if (dragInsertIndex == row + 1 && row == numTracks - 1)
            drawDropLine(static_cast<float>(height) - 1.5f);
    }
}

void TrackInspectorPanel::mouseDown(const juce::MouseEvent& e) {
    // 1) Check if user started interacting with one of the 4 FX slot buttons (drag-reorder or right-click menu)
    for (int i = 0; i < 4; ++i) {
        if (e.eventComponent == &fxRows[static_cast<size_t>(i)].loadBtn) {
            suppressNextFxClick = false;
            bool hasFx = engine.getTrackFxName(activeTrackIndex, i).isNotEmpty();
            if (e.mods.isRightButtonDown() && hasFx) {
                juce::PopupMenu menu;
                menu.addItem(1, i18n::tr("Move FX Up", "FX'i Yukarı Taşı"), i > 0);
                menu.addItem(2, i18n::tr("Move FX Down", "FX'i Aşağı Taşı"), i < 3);
                menu.addSeparator();
                menu.addItem(3, i18n::tr("Open Plugin Window", "Eklenti Penceresini Aç"));
                menu.addItem(4, i18n::tr("Bypass FX", "FX Bypass"), true, engine.isTrackFxBypassed(activeTrackIndex, i));
                menu.addItem(5, i18n::tr("Remove FX", "FX'i Kaldır"));
                int trIdx = activeTrackIndex;
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&fxRows[static_cast<size_t>(i)].loadBtn),
                    [this, trIdx, i](int res) {
                        if (res == 1 && onMoveFxRequested) onMoveFxRequested(trIdx, i, i - 1);
                        else if (res == 2 && onMoveFxRequested) onMoveFxRequested(trIdx, i, i + 1);
                        else if (res == 3) engine.openTrackFxEditor(trIdx, i);
                        else if (res == 4) {
                            engine.setTrackFxBypassed(trIdx, i, !engine.isTrackFxBypassed(trIdx, i));
                            refreshDisplay();
                        } else if (res == 5) {
                            engine.removeTrackFx(trIdx, i);
                            refreshDisplay();
                        }
                    });
                return;
            }
            if (e.mods.isLeftButtonDown() && hasFx) {
                auto rel = e.getEventRelativeTo(this);
                dragFxSourceSlot = i;
                dragFxStartY = rel.y;
                dragFxCurrentY = rel.y;
                dragFxTargetSlot = i;
                isDraggingFxSlot = false;
            }
            return;
        }
    }

    // 2) Track list drag-and-drop
    if (!song || song->tracks.size() <= 1) return;
    if (!e.mods.isLeftButtonDown() || e.mods.isRightButtonDown()) return;
    if (e.eventComponent == &trackListBox.getVerticalScrollBar()
        || e.eventComponent == &trackListBox.getHorizontalScrollBar())
        return;

    auto rel = e.getEventRelativeTo(&trackListBox);
    if (!trackListBox.getLocalBounds().contains(rel.getPosition()))
        return;

    int row = trackListBox.getRowContainingPosition(rel.x, rel.y);
    if (row >= 0 && row < static_cast<int>(song->tracks.size())) {
        dragSourceRow = row;
        dragStartY = rel.y;
        dragInsertIndex = -1;
        isDraggingTrackRow = false;
    }
}

void TrackInspectorPanel::mouseDrag(const juce::MouseEvent& e) {
    // 1) FX Slot drag-and-drop
    if (dragFxSourceSlot >= 0) {
        if (!e.mods.isLeftButtonDown()) return;
        auto rel = e.getEventRelativeTo(this);
        dragFxCurrentY = rel.y;

        if (!isDraggingFxSlot && std::abs(rel.y - dragFxStartY) >= 5) {
            isDraggingFxSlot = true;
            suppressNextFxClick = true;
            fxRows[static_cast<size_t>(dragFxSourceSlot)].loadBtn.setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        }
        if (!isDraggingFxSlot) return;

        // Find closest FX slot 0..3 by vertical center
        int bestSlot = dragFxSourceSlot;
        int bestDist = 100000;
        for (int s = 0; s < 4; ++s) {
            int cy = fxRows[static_cast<size_t>(s)].loadBtn.getBounds().getCentreY();
            int d = std::abs(rel.y - cy);
            if (d < bestDist) {
                bestDist = d;
                bestSlot = s;
            }
        }
        dragFxTargetSlot = bestSlot;
        repaint();
        return;
    }

    // 2) Track list drag-and-drop
    if (dragSourceRow < 0 || !song || song->tracks.size() <= 1) return;
    if (!e.mods.isLeftButtonDown()) return;

    auto rel = e.getEventRelativeTo(&trackListBox);
    if (!isDraggingTrackRow && std::abs(rel.y - dragStartY) >= 5) {
        isDraggingTrackRow = true;
        trackListBox.setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }

    if (!isDraggingTrackRow) return;

    // Gentle auto-scroll when dragging near top or bottom edges of the list
    if (auto* vp = trackListBox.getViewport()) {
        int vy = vp->getViewPositionY();
        if (rel.y < 14 && vy > 0)
            vp->setViewPosition(vp->getViewPositionX(), std::max(0, vy - 8));
        else if (rel.y > trackListBox.getHeight() - 14)
            vp->setViewPosition(vp->getViewPositionX(), vy + 8);
    }

    int rowH = std::max(1, trackListBox.getRowHeight());
    int scrollY = trackListBox.getViewport() ? trackListBox.getViewport()->getViewPositionY() : 0;
    float contentY = static_cast<float>(rel.y + scrollY);
    int numTracks = static_cast<int>(song->tracks.size());
    int slot = std::clamp(static_cast<int>(std::round(contentY / static_cast<float>(rowH))), 0, numTracks);

    if (slot != dragInsertIndex) {
        dragInsertIndex = slot;
        trackListBox.repaint();
    }
}

void TrackInspectorPanel::mouseUp(const juce::MouseEvent&) {
    // 1) Complete FX Slot drag-and-drop
    if (dragFxSourceSlot >= 0) {
        int fromSlot = dragFxSourceSlot;
        int toSlot = dragFxTargetSlot;
        bool wasDragging = isDraggingFxSlot;

        fxRows[static_cast<size_t>(fromSlot)].loadBtn.setMouseCursor(juce::MouseCursor::NormalCursor);
        dragFxSourceSlot = -1;
        dragFxTargetSlot = -1;
        isDraggingFxSlot = false;

        if (wasDragging) {
            suppressNextFxClick = true; // Prevent TextButton::clicked() from popping up the FX menu after drag
            if (toSlot >= 0 && toSlot < 4 && toSlot != fromSlot && onMoveFxRequested)
                onMoveFxRequested(activeTrackIndex, fromSlot, toSlot);
        }
        repaint();
        return;
    }

    // 2) Complete Track list drag-and-drop
    if (dragSourceRow < 0) return;

    int fromRow = dragSourceRow;
    int insertSlot = dragInsertIndex;
    bool wasDragging = isDraggingTrackRow;

    dragSourceRow = -1;
    dragInsertIndex = -1;
    isDraggingTrackRow = false;
    trackListBox.setMouseCursor(juce::MouseCursor::NormalCursor);

    if (wasDragging && song && insertSlot >= 0) {
        int numTracks = static_cast<int>(song->tracks.size());
        int destRow = (insertSlot > fromRow) ? (insertSlot - 1) : insertSlot;
        destRow = std::clamp(destRow, 0, std::max(0, numTracks - 1));
        if (destRow != fromRow && onMoveTrackRequested) {
            onMoveTrackRequested(fromRow, destRow);
            return;
        }
    }
    trackListBox.repaint();
}

void TrackInspectorPanel::listBoxItemClicked(int row, const juce::MouseEvent& e) {
    if (row != activeTrackIndex) {
        activeTrackIndex = row;
        if (onTrackSelected) onTrackSelected(row);
        refreshDisplay();
    }
    if (e.mods.isRightButtonDown() && song && row >= 0 && row < static_cast<int>(song->tracks.size())) {
        juce::PopupMenu menu;
        menu.addItem(1, i18n::tr("Track Settings...", "Kanal Ayarları..."));
        menu.addItem(2, i18n::tr("Articulation & Keyswitches...", "Artikülasyon & Keyswitch..."), !song->tracks[static_cast<size_t>(row)].isPercussion);
        menu.addSeparator();
        menu.addItem(3, i18n::tr("Duplicate Track", "Kanalı Çoğalt"));
        menu.addItem(4, i18n::tr("Move Track Up", "Kanalı Yukarı Taşı"), row > 0);
        menu.addItem(5, i18n::tr("Move Track Down", "Kanalı Aşağı Taşı"), row + 1 < static_cast<int>(song->tracks.size()));
        menu.addSeparator();
        menu.addItem(6, i18n::tr("Delete Track", "Kanalı Sil"), song->tracks.size() > 1);
        menu.showMenuAsync(juce::PopupMenu::Options(), [this, row](int res) {
            if (res == 1 && onOpenTrackSettings) onOpenTrackSettings(row);
            else if (res == 2 && onOpenArticulationDialog) onOpenArticulationDialog(row);
            else if (res == 3 && onDuplicateTrackRequested) onDuplicateTrackRequested(row);
            else if (res == 4 && onMoveTrackRequested) onMoveTrackRequested(row, row - 1);
            else if (res == 5 && onMoveTrackRequested) onMoveTrackRequested(row, row + 1);
            else if (res == 6 && onDeleteTrackRequested) onDeleteTrackRequested(row);
        });
    }
}

void TrackInspectorPanel::listBoxItemDoubleClicked(int row, const juce::MouseEvent&) {
    if (onOpenTrackSettings)
        onOpenTrackSettings(row);
}

void TrackInspectorPanel::paint(juce::Graphics& g) {
    g.fillAll(theme::bgPanel);
    g.setColour(theme::borderSubtle);
    g.drawLine(0.0f, 0.0f, 0.0f, static_cast<float>(getHeight()), 1.0f);

    // Draw Stereo Track Meter right under Pan slider
    auto meterRect = juce::Rectangle<float>(12.0f, static_cast<float>(panSlider.getBottom() + 6),
                                            static_cast<float>(getWidth() - 24), 10.0f);
    g.setColour(theme::bgDarkest);
    g.fillRoundedRectangle(meterRect, 3.0f);
    float wL = meterRect.getWidth() * std::clamp(meterL, 0.0f, 1.0f);
    float wR = meterRect.getWidth() * std::clamp(meterR, 0.0f, 1.0f);
    g.setColour(meterL > 0.9f ? theme::accentRed : theme::accentGreen);
    g.fillRect(meterRect.getX(), meterRect.getY() + 1.0f, wL, 3.5f);
    g.setColour(meterR > 0.9f ? theme::accentRed : theme::accentCyan);
    g.fillRect(meterRect.getX(), meterRect.getY() + 5.5f, wR, 3.5f);
}

void TrackInspectorPanel::paintOverChildren(juce::Graphics& g) {
    // Subtle 2x3 drag handle grip dots on every loaded FX slot so users immediately know slots are draggable
    for (int i = 0; i < 4; ++i) {
        if (engine.getTrackFxName(activeTrackIndex, i).isEmpty()) continue;
        auto b = fxRows[static_cast<size_t>(i)].loadBtn.getBounds().toFloat();
        float gx = b.getX() + 6.5f;
        float gy0 = b.getCentreY() - 4.5f;
        g.setColour(juce::Colours::white.withAlpha((isDraggingFxSlot && i == dragFxSourceSlot) ? 0.9f : 0.45f));
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 2; ++c)
                g.fillEllipse(gx + c * 3.4f, gy0 + r * 3.8f, 1.8f, 1.8f);
        }
    }

    // Visual drag-and-drop feedback for FX slot reordering
    if (isDraggingFxSlot && dragFxSourceSlot >= 0 && dragFxSourceSlot < 4) {
        auto srcB = fxRows[static_cast<size_t>(dragFxSourceSlot)].loadBtn.getBounds().toFloat();
        g.setColour(theme::bgDarkest.withAlpha(0.45f));
        g.fillRoundedRectangle(srcB, 4.0f);

        if (dragFxTargetSlot >= 0 && dragFxTargetSlot < 4) {
            auto dstRow = fxRows[static_cast<size_t>(dragFxTargetSlot)].loadBtn.getBounds().toFloat();
            auto fullRow = dstRow.withRight(static_cast<float>(fxRows[static_cast<size_t>(dragFxTargetSlot)].removeBtn.getRight()));
            if (dragFxTargetSlot != dragFxSourceSlot) {
                g.setColour(theme::accentCyan.withAlpha(0.18f));
                g.fillRoundedRectangle(fullRow, 4.0f);
                g.setColour(theme::accentCyan);
                g.drawRoundedRectangle(fullRow.reduced(0.5f), 4.0f, 1.8f);

                // Insertion indicator line on top (moving up) or bottom (moving down)
                float lineY = (dragFxTargetSlot < dragFxSourceSlot) ? (fullRow.getY() - 1.5f) : (fullRow.getBottom() + 1.5f);
                g.fillRect(fullRow.getX() + 4.0f, lineY - 1.25f, fullRow.getWidth() - 8.0f, 2.5f);
                g.fillEllipse(fullRow.getX() + 1.0f, lineY - 3.0f, 6.0f, 6.0f);
                g.fillEllipse(fullRow.getRight() - 7.0f, lineY - 3.0f, 6.0f, 6.0f);
            }
        }

        // Floating translucent ghost pill tracking cursor Y
        juce::String fxName = engine.getTrackFxName(activeTrackIndex, dragFxSourceSlot);
        float ghostH = srcB.getHeight();
        float ghostY = std::clamp(static_cast<float>(dragFxCurrentY) - ghostH * 0.5f,
                                  static_cast<float>(fxRows[0].loadBtn.getY() - 6),
                                  static_cast<float>(fxRows[3].loadBtn.getBottom() + 6 - ghostH));
        auto ghostR = juce::Rectangle<float>(srcB.getX() + 4.0f, ghostY, srcB.getWidth() - 8.0f, ghostH);
        g.setColour(theme::accentBlue.withAlpha(0.82f));
        g.fillRoundedRectangle(ghostR, 5.0f);
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.drawRoundedRectangle(ghostR, 5.0f, 1.2f);
        g.setFont(juce::Font(11.5f, juce::Font::bold));
        g.drawText(fxName, ghostR.reduced(8.0f, 0.0f), juce::Justification::centred, true);
    }
}

void TrackInspectorPanel::resized() {
    auto r = getLocalBounds().reduced(10, 6);
    const bool compact = r.getHeight() < 515;

    // Top row: header + Add / Settings / Del buttons
    auto topRow = r.removeFromTop(22);
    delTrackBtn.setBounds(topRow.removeFromRight(36));
    topRow.removeFromRight(4);
    trackSettingsBtn.setBounds(topRow.removeFromRight(58));
    topRow.removeFromRight(4);
    addTrackBtn.setBounds(topRow.removeFromRight(62));
    topRow.removeFromRight(4);
    tracksHeader.setBounds(topRow);
    r.removeFromTop(4);

    // Compute remaining fixed controls height so Articulation button & all 4 FX slots NEVER clip to 0px
    const int fxRowH = compact ? 22 : 25;
    const int fxGap = compact ? 3 : 4;
    const int vstiRowH = compact ? 24 : 27;
    const int fixedBelowList =
        (compact ? 6 : 8) + 22 + 4 + 22 + 5 + 20 + 3 + 20 + (compact ? 18 : 22)
        + 16 + 3 + vstiRowH + (compact ? 6 : 10)
        + 16 + 3 + 4 * (fxRowH + fxGap)
        + (compact ? 4 : 6) + 26;

    int listH = std::clamp(r.getHeight() - fixedBelowList, 68, 170);
    trackListBox.setBounds(r.removeFromTop(listH));
    r.removeFromTop(compact ? 6 : 8);

    // Track name & Mute/Solo
    auto nameRow = r.removeFromTop(22);
    soloBtn.setBounds(nameRow.removeFromRight(42)); nameRow.removeFromRight(4);
    muteBtn.setBounds(nameRow.removeFromRight(44)); nameRow.removeFromRight(6);
    trackNameLabel.setBounds(nameRow);
    r.removeFromTop(4);

    // Tuning selector
    tuningCombo.setBounds(r.removeFromTop(22));
    r.removeFromTop(5);

    // Volume & Pan sliders
    auto volRow = r.removeFromTop(20);
    volCaption.setBounds(volRow.removeFromLeft(28));
    volumeSlider.setBounds(volRow);
    r.removeFromTop(3);

    auto panRow = r.removeFromTop(20);
    panCaption.setBounds(panRow.removeFromLeft(28));
    panSlider.setBounds(panRow);
    r.removeFromTop(compact ? 18 : 22); // Space for track stereo meter

    // VST3 Instrument slot
    vstiHeader.setBounds(r.removeFromTop(16));
    r.removeFromTop(3);
    auto vstiRow = r.removeFromTop(vstiRowH);
    vstiRemoveBtn.setBounds(vstiRow.removeFromRight(24)); vstiRow.removeFromRight(3);
    vstiBypassBtn.setBounds(vstiRow.removeFromRight(24)); vstiRow.removeFromRight(3);
    vstiGuiBtn.setBounds(vstiRow.removeFromRight(36));    vstiRow.removeFromRight(4);
    vstiLoadBtn.setBounds(vstiRow);
    r.removeFromTop(compact ? 6 : 10);

    // FX Chain (4 slots)
    fxHeader.setBounds(r.removeFromTop(16));
    r.removeFromTop(3);
    for (int i = 0; i < 4; ++i) {
        auto fxRow = r.removeFromTop(fxRowH);
        auto& slot = fxRows[static_cast<size_t>(i)];
        slot.removeBtn.setBounds(fxRow.removeFromRight(24)); fxRow.removeFromRight(3);
        slot.bypassBtn.setBounds(fxRow.removeFromRight(24)); fxRow.removeFromRight(3);
        slot.guiBtn.setBounds(fxRow.removeFromRight(36));    fxRow.removeFromRight(4);
        slot.loadBtn.setBounds(fxRow);
        r.removeFromTop(fxGap);
    }

    r.removeFromTop(compact ? 4 : 6);
    articulationBtn.setBounds(r.removeFromTop(std::max(24, std::min(28, r.getHeight()))));
}

} // namespace notate
