#include "ChordDialog.h"

namespace notate {

//==============================================================================
// InteractiveDiagramBox (Guitar Pro Vertical Clickable Chord Box)
//==============================================================================
ChordDialogComponent::InteractiveDiagramBox::InteractiveDiagramBox(const Track& trackRef)
    : track(trackRef) {
    frets.assign(static_cast<size_t>(std::max(1, track.getStringCount())), -1);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void ChordDialogComponent::InteractiveDiagramBox::setState(const std::vector<int>& fretsIn, int baseFretIn, int rootPcIn) {
    frets = fretsIn;
    int nStr = std::max(1, track.getStringCount());
    if (static_cast<int>(frets.size()) != nStr)
        frets.resize(static_cast<size_t>(nStr), -1);
    baseFret = std::clamp(baseFretIn, 1, std::max(1, track.fretCount - 4));
    rootPc = ((rootPcIn % 12) + 12) % 12;
    repaint();
}

void ChordDialogComponent::InteractiveDiagramBox::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::bgDarkest);
    g.fillRoundedRectangle(b, 6.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(b, 6.0f, 1.0f);

    int nStr = std::clamp(track.getStringCount(), 4, 8);
    constexpr int numFretRows = 5;

    float padL = 44.0f;
    float padR = 24.0f;
    float padTop = 34.0f;
    float padBot = 28.0f;
    gridRect = juce::Rectangle<float>(padL, padTop,
                                      std::max(80.0f, b.getWidth() - padL - padR),
                                      std::max(100.0f, b.getHeight() - padTop - padBot));

    float strStep = gridRect.getWidth() / static_cast<float>(std::max(1, nStr - 1));
    float fretStep = gridRect.getHeight() / static_cast<float>(numFretRows);

    // Subtle dark slate fingerboard surface
    g.setColour(juce::Colour(0xff232732));
    g.fillRect(gridRect);

    // Horizontal fret wires
    for (int r = 0; r <= numFretRows; ++r) {
        float y = gridRect.getY() + static_cast<float>(r) * fretStep;
        if (r == 0 && baseFret == 1) {
            g.setColour(juce::Colour(0xffe8ecf4));
            g.fillRect(gridRect.getX() - 2.0f, y - 3.5f, gridRect.getWidth() + 4.0f, 5.0f);
        } else {
            g.setColour(theme::borderSubtle.brighter(0.25f));
            g.drawLine(gridRect.getX(), y, gridRect.getRight(), y, r == 0 ? 1.8f : 1.2f);
        }
    }

    // Left fret numbers (e.g. 5fr)
    g.setColour(theme::accentAmber);
    g.setFont(juce::Font(13.0f, juce::Font::bold));
    if (baseFret > 1) {
        g.drawText(juce::String(baseFret) + "fr", 4, static_cast<int>(gridRect.getY() + 2),
                   static_cast<int>(padL - 10), static_cast<int>(fretStep), juce::Justification::centredRight);
    } else {
        g.setColour(theme::textSecondary.withAlpha(0.65f));
        g.setFont(juce::Font(11.0f));
        for (int r = 0; r < numFretRows; ++r) {
            g.drawText(juce::String(baseFret + r), 4, static_cast<int>(gridRect.getY() + r * fretStep),
                       static_cast<int>(padL - 12), static_cast<int>(fretStep), juce::Justification::centredRight);
        }
    }

    // Vertical strings (left col 0 = lowest string nStr-1 .. right col nStr-1 = highest string 0)
    for (int col = 0; col < nStr; ++col) {
        int sIdx = (nStr - 1) - col;
        float x = gridRect.getX() + static_cast<float>(col) * strStep;
        float thick = 1.1f + static_cast<float>(sIdx) * 0.25f;
        g.setColour(juce::Colour(0xffbfc7d6).withAlpha(0.72f));
        g.drawLine(x, gridRect.getY(), x, gridRect.getBottom(), thick);

        // Open string note name at bottom (capo-aware)
        g.setColour(theme::textSecondary);
        g.setFont(juce::Font(11.5f, juce::Font::bold));
        g.drawText(midiNoteToName(track.getMidiNoteFor(sIdx, 0)),
                   static_cast<int>(x - 16), static_cast<int>(gridRect.getBottom() + 5),
                   32, 18, juce::Justification::centred);
    }

    // Barre bar indicator if applicable
    int barreF = detectBarreFret(frets);
    if (barreF >= baseFret && barreF < baseFret + numFretRows) {
        int firstCol = nStr, lastCol = -1;
        for (int s = 0; s < nStr; ++s) {
            if (frets[static_cast<size_t>(s)] == barreF) {
                int col = (nStr - 1) - s;
                firstCol = std::min(firstCol, col);
                lastCol = std::max(lastCol, col);
            }
        }
        if (lastCol > firstCol) {
            float by = gridRect.getY() + (static_cast<float>(barreF - baseFret) + 0.5f) * fretStep;
            g.setColour(theme::accentBlue.withAlpha(0.45f));
            g.fillRoundedRectangle(gridRect.getX() + firstCol * strStep - 8.0f, by - 7.5f,
                                   static_cast<float>(lastCol - firstCol) * strStep + 16.0f, 15.0f, 7.5f);
        }
    }

    // Top O / X markers & Finger Dots
    for (int col = 0; col < nStr; ++col) {
        int sIdx = (nStr - 1) - col;
        float x = gridRect.getX() + static_cast<float>(col) * strStep;
        int f = (sIdx < static_cast<int>(frets.size())) ? frets[static_cast<size_t>(sIdx)] : -1;

        float topY = gridRect.getY() - 16.0f;
        if (f < 0) {
            // Muted X
            g.setColour(theme::accentRed.withAlpha(0.9f));
            g.drawLine(x - 5.5f, topY - 5.5f, x + 5.5f, topY + 5.5f, 1.8f);
            g.drawLine(x - 5.5f, topY + 5.5f, x + 5.5f, topY - 5.5f, 1.8f);
        } else if (f == 0) {
            // Open O (amber if root, crisp white/blue otherwise)
            int pc = ((track.getMidiNoteFor(sIdx, 0) % 12) + 12) % 12;
            g.setColour(pc == rootPc ? theme::accentAmber : juce::Colours::white);
            g.drawEllipse(x - 6.0f, topY - 6.0f, 12.0f, 12.0f, 2.0f);
        } else {
            int rel = f - baseFret;
            if (rel >= 0 && rel < numFretRows) {
                float dy = gridRect.getY() + (static_cast<float>(rel) + 0.5f) * fretStep;
                int pc = ((track.getMidiNoteFor(sIdx, f) % 12) + 12) % 12;
                bool isRoot = (pc == rootPc);
                float r = 10.5f;
                g.setColour(isRoot ? theme::accentAmber : theme::accentBlue);
                g.fillEllipse(x - r, dy - r, r * 2.0f, r * 2.0f);
                g.setColour(juce::Colours::white.withAlpha(0.85f));
                g.drawEllipse(x - r, dy - r, r * 2.0f, r * 2.0f, 1.3f);

                g.setColour(isRoot ? juce::Colour(0xff14171f) : juce::Colours::white);
                g.setFont(juce::Font(11.0f, juce::Font::bold));
                g.drawText(pitchClassNameSharp(pc), static_cast<int>(x - r), static_cast<int>(dy - 8),
                           static_cast<int>(r * 2.0f), 16, juce::Justification::centred);
            }
        }
    }
}

void ChordDialogComponent::InteractiveDiagramBox::mouseDown(const juce::MouseEvent& e) {
    int nStr = std::clamp(track.getStringCount(), 4, 8);
    constexpr int numFretRows = 5;
    float strStep = gridRect.getWidth() / static_cast<float>(std::max(1, nStr - 1));
    float fretStep = gridRect.getHeight() / static_cast<float>(numFretRows);

    int col = std::clamp(static_cast<int>(std::round((e.position.x - gridRect.getX()) / std::max(1.0f, strStep))), 0, nStr - 1);
    int sIdx = (nStr - 1) - col;
    if (sIdx < 0 || sIdx >= static_cast<int>(frets.size())) return;

    if (e.position.y < gridRect.getY()) {
        // Clicked above nut: toggle Open (0) <-> Muted (-1)
        frets[static_cast<size_t>(sIdx)] = (frets[static_cast<size_t>(sIdx)] == 0) ? -1 : 0;
    } else if (e.position.y <= gridRect.getBottom()) {
        int relRow = std::clamp(static_cast<int>(std::floor((e.position.y - gridRect.getY()) / std::max(1.0f, fretStep))),
                                0, numFretRows - 1);
        int clickedFret = std::clamp(baseFret + relRow, 1, std::max(1, track.fretCount));
        if (frets[static_cast<size_t>(sIdx)] == clickedFret)
            frets[static_cast<size_t>(sIdx)] = -1; // Clicking same dot mutes string
        else
            frets[static_cast<size_t>(sIdx)] = clickedFret;
    } else {
        return;
    }

    repaint();
    if (onFretsEdited)
        onFretsEdited(frets);
}

//==============================================================================
// ChordDialogComponent
//==============================================================================
ChordDialogComponent::ChordDialogComponent(
    const Track& activeTrack,
    const Beat* initialBeat,
    std::function<void(const ChordApplyPayload&)> onApplyCallback,
    std::function<void(const std::vector<int>&, int)> onAuditionCallback)
    : track(activeTrack),
      onApply(std::move(onApplyCallback)),
      onAudition(std::move(onAuditionCallback)),
      diagramBox(activeTrack) {

    rootHeader.setText(i18n::tr("ROOT NOTE", "KÖK NOTA"), juce::dontSendNotification);
    rootHeader.setFont(juce::Font(12.0f, juce::Font::bold));
    rootHeader.setColour(juce::Label::textColourId, theme::accentCyan);
    addAndMakeVisible(rootHeader);

    for (int pc = 0; pc < 12; ++pc) {
        auto& btn = rootButtons[static_cast<size_t>(pc)];
        btn.setButtonText(pitchClassNameSharp(pc));
        btn.setWantsKeyboardFocus(false);
        btn.onClick = [this, pc]() {
            selectedRootPc = pc;
            updateRootButtonColours();
            regenerateVoicings(false);
        };
        addAndMakeVisible(btn);
    }

    qualityHeader.setText(i18n::tr("CHORD TYPE", "AKOR TÜRÜ"), juce::dontSendNotification);
    qualityHeader.setFont(juce::Font(12.0f, juce::Font::bold));
    qualityHeader.setColour(juce::Label::textColourId, theme::accentCyan);
    addAndMakeVisible(qualityHeader);

    qualityListBox.setModel(this);
    qualityListBox.setRowHeight(25);
    qualityListBox.setWantsKeyboardFocus(false);
    addAndMakeVisible(qualityListBox);

    bassLbl.setText(i18n::tr("Slash Bass:", "Bas Nota (/):"), juce::dontSendNotification);
    bassCombo.addItem(i18n::tr("Default (Root)", "Varsayılan (Kök)"), 1);
    for (int pc = 0; pc < 12; ++pc)
        bassCombo.addItem("/" + juce::String(pitchClassNameSharp(pc)), pc + 2);
    bassCombo.setSelectedId(1, juce::dontSendNotification);
    bassCombo.onChange = [this]() {
        int id = bassCombo.getSelectedId();
        selectedBassPc = (id <= 1) ? -1 : (id - 2);
        regenerateVoicings(false);
    };
    addAndMakeVisible(bassLbl);
    addAndMakeVisible(bassCombo);

    nameLbl.setText(i18n::tr("Chord Name:", "Akor Adı:"), juce::dontSendNotification);
    nameEditor.setFont(juce::Font(15.0f, juce::Font::bold));
    addAndMakeVisible(nameLbl);
    addAndMakeVisible(nameEditor);

    // Right column: Interactive Diagram
    diagramHeader.setText(i18n::tr("CHORD DIAGRAM (CLICK TO EDIT)", "AKOR DİYAGRAMI (DÜZENLEMEK İÇİN TIKLA)"),
                          juce::dontSendNotification);
    diagramHeader.setFont(juce::Font(12.0f, juce::Font::bold));
    diagramHeader.setColour(juce::Label::textColourId, theme::accentAmber);
    addAndMakeVisible(diagramHeader);

    diagramBox.onFretsEdited = [this](const std::vector<int>& edited) {
        currentFrets = edited;
        auto det = detectChordFromFrets(track, currentFrets);
        if (det.valid) {
            selectedRootPc = det.rootPc;
            selectedQualityIdx = det.qualityIndex;
            selectedBassPc = det.bassPc;
            updateRootButtonColours();
            qualityListBox.selectRow(selectedQualityIdx, false, true);
            bassCombo.setSelectedId(selectedBassPc < 0 ? 1 : (selectedBassPc + 2), juce::dontSendNotification);
            nameEditor.setText(det.name, false);
            diagramBox.setState(currentFrets, currentBaseFret, selectedRootPc);
        }
        refreshDetectedInfo();
        if (onAudition) onAudition(currentFrets, std::max(4, strumSpeedCombo.getSelectedId()));
    };
    addAndMakeVisible(diagramBox);

    prevVoicingBtn.setWantsKeyboardFocus(false);
    prevVoicingBtn.onClick = [this]() {
        if (!voicings.empty())
            applyVoicingIndex((currentVoicingIdx - 1 + static_cast<int>(voicings.size())) % static_cast<int>(voicings.size()));
    };
    nextVoicingBtn.setWantsKeyboardFocus(false);
    nextVoicingBtn.onClick = [this]() {
        if (!voicings.empty())
            applyVoicingIndex((currentVoicingIdx + 1) % static_cast<int>(voicings.size()));
    };
    voicingStatusLbl.setJustificationType(juce::Justification::centred);
    voicingStatusLbl.setFont(juce::Font(12.5f, juce::Font::bold));
    voicingStatusLbl.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(prevVoicingBtn);
    addAndMakeVisible(voicingStatusLbl);
    addAndMakeVisible(nextVoicingBtn);

    baseFretLbl.setText(i18n::tr("Base Fret:", "Başlangıç Perdesi:"), juce::dontSendNotification);
    baseFretSlider.setSliderStyle(juce::Slider::IncDecButtons);
    baseFretSlider.setRange(1, std::max(1, track.fretCount - 4), 1);
    baseFretSlider.setValue(1, juce::dontSendNotification);
    baseFretSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 36, 22);
    baseFretSlider.onValueChange = [this]() {
        currentBaseFret = static_cast<int>(baseFretSlider.getValue());
        diagramBox.setState(currentFrets, currentBaseFret, selectedRootPc);
    };
    addAndMakeVisible(baseFretLbl);
    addAndMakeVisible(baseFretSlider);

    detectedNotesLbl.setFont(juce::Font(12.0f));
    detectedNotesLbl.setColour(juce::Label::textColourId, theme::textSecondary);
    detectedNotesLbl.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(detectedNotesLbl);

    writeNotesToggle.setButtonText(i18n::tr("Insert chord notes into TAB", "Akor notalarını TAB'a yaz"));
    writeNotesToggle.setToggleState(true, juce::dontSendNotification);
    showDiagramToggle.setButtonText(i18n::tr("Show chord diagram above staff", "Porte üstünde akor şeması göster"));
    showDiagramToggle.setToggleState(true, juce::dontSendNotification);
    downstrumToggle.setButtonText(i18n::tr("Add Downstrum", "Downstrum Ekle"));
    downstrumToggle.setToggleState(initialBeat ? initialBeat->downstroke : false, juce::dontSendNotification);
    strumSpeedCombo.addItem("1/128", 128);
    strumSpeedCombo.addItem("1/64",  64);
    strumSpeedCombo.addItem("1/32",  32);
    strumSpeedCombo.addItem("1/16",  16);
    strumSpeedCombo.addItem("1/8",   8);
    strumSpeedCombo.addItem("1/4",   4);
    int initDiv = initialBeat ? initialBeat->strumDuration : 32;
    strumSpeedCombo.setSelectedId((initDiv == 128 || initDiv == 64 || initDiv == 32 || initDiv == 16 || initDiv == 8 || initDiv == 4) ? initDiv : 32,
                                  juce::dontSendNotification);
    addAndMakeVisible(writeNotesToggle);
    addAndMakeVisible(showDiagramToggle);
    addAndMakeVisible(downstrumToggle);
    addAndMakeVisible(strumSpeedCombo);

    auditionBtn.setButtonText(i18n::tr("Play Chord", "Akoru Dinle"));
    auditionBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue);
    auditionBtn.onClick = [this]() {
        if (onAudition) onAudition(currentFrets, std::max(4, strumSpeedCombo.getSelectedId()));
    };
    clearBtn.setButtonText(i18n::tr("Clear", "Temizle"));
    clearBtn.setColour(juce::TextButton::buttonColourId, theme::accentRed.darker(0.35f));
    clearBtn.onClick = [this]() {
        if (onApply) {
            ChordApplyPayload p;
            p.clearOnly = true;
            onApply(p);
        }
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };
    applyBtn.setButtonText(i18n::tr("Apply Chord", "Akoru Uygula"));
    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.25f));
    applyBtn.onClick = [this]() {
        if (onApply) {
            ChordApplyPayload p;
            p.clearOnly = false;
            p.chordName = nameEditor.getText().trim();
            p.frets = currentFrets;
            p.writeNotes = writeNotesToggle.getToggleState();
            p.showDiagram = showDiagramToggle.getToggleState();
            p.addDownstrum = downstrumToggle.getToggleState();
            p.strumDuration = std::max(4, strumSpeedCombo.getSelectedId());
            onApply(p);
        }
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };
    addAndMakeVisible(auditionBtn);
    addAndMakeVisible(clearBtn);
    addAndMakeVisible(applyBtn);

    // Pre-populate from existing beat if it already has notes or a chord diagram!
    bool loadedExisting = false;
    if (initialBeat) {
        if (!initialBeat->chordDiagramFrets.empty()) {
            currentFrets = initialBeat->chordDiagramFrets;
            loadedExisting = true;
        } else if (!initialBeat->isRest && !initialBeat->notes.empty()) {
            currentFrets.assign(static_cast<size_t>(std::max(1, track.getStringCount())), -1);
            for (const auto& n : initialBeat->notes) {
                if (!n.isDead && n.stringIndex >= 0 && n.stringIndex < static_cast<int>(currentFrets.size()))
                    currentFrets[static_cast<size_t>(n.stringIndex)] = n.fret;
            }
            loadedExisting = true;
        }

        if (loadedExisting) {
            auto det = detectChordFromFrets(track, currentFrets);
            if (det.valid) {
                selectedRootPc = det.rootPc;
                selectedQualityIdx = det.qualityIndex;
                selectedBassPc = det.bassPc;
            }
        }
    }

    updateRootButtonColours();
    qualityListBox.selectRow(selectedQualityIdx, false, true);
    bassCombo.setSelectedId(selectedBassPc < 0 ? 1 : (selectedBassPc + 2), juce::dontSendNotification);

    if (loadedExisting) {
        regenerateVoicings(true);
        if (initialBeat && initialBeat->chordName.isNotEmpty())
            nameEditor.setText(initialBeat->chordName, false);
        else
            nameEditor.setText(formatChordName(selectedRootPc, selectedQualityIdx, selectedBassPc), false);
    } else {
        regenerateVoicings(false);
    }

    setSize(760, 560);
}

void ChordDialogComponent::updateRootButtonColours() {
    for (int pc = 0; pc < 12; ++pc) {
        bool sel = (pc == selectedRootPc);
        rootButtons[static_cast<size_t>(pc)].setColour(juce::TextButton::buttonColourId,
            sel ? theme::accentBlue : theme::bgElevated);
        rootButtons[static_cast<size_t>(pc)].setColour(juce::TextButton::textColourOffId,
            sel ? juce::Colours::white : theme::textPrimary);
    }
    repaint();
}

void ChordDialogComponent::regenerateVoicings(bool keepCustomFrets) {
    voicings = generateChordVoicings(track, selectedRootPc, selectedQualityIdx, selectedBassPc, 12);
    nameEditor.setText(formatChordName(selectedRootPc, selectedQualityIdx, selectedBassPc), false);

    if (keepCustomFrets && !currentFrets.empty()) {
        currentVoicingIdx = 0;
        for (int i = 0; i < static_cast<int>(voicings.size()); ++i) {
            if (voicings[static_cast<size_t>(i)].frets == currentFrets) {
                currentVoicingIdx = i;
                break;
            }
        }
        currentBaseFret = computeDiagramBaseFret(currentFrets);
        baseFretSlider.setValue(currentBaseFret, juce::dontSendNotification);
        diagramBox.setState(currentFrets, currentBaseFret, selectedRootPc);
        voicingStatusLbl.setText(voicings.empty()
            ? i18n::tr("Custom Shape", "Özel Pozisyon")
            : (i18n::tr("Voicing ", "Pozisyon ") + juce::String(currentVoicingIdx + 1) + " / " + juce::String(static_cast<int>(voicings.size()))),
            juce::dontSendNotification);
        refreshDetectedInfo();
        return;
    }

    if (!voicings.empty()) {
        applyVoicingIndex(0);
    } else {
        currentFrets.assign(static_cast<size_t>(std::max(1, track.getStringCount())), -1);
        currentBaseFret = 1;
        baseFretSlider.setValue(1, juce::dontSendNotification);
        diagramBox.setState(currentFrets, 1, selectedRootPc);
        voicingStatusLbl.setText(i18n::tr("No auto shape (click diagram)", "Otomatik şekil yok (diyagrama tıkla)"),
                                 juce::dontSendNotification);
        refreshDetectedInfo();
    }
}

void ChordDialogComponent::applyVoicingIndex(int idx) {
    if (voicings.empty()) return;
    currentVoicingIdx = std::clamp(idx, 0, static_cast<int>(voicings.size()) - 1);
    const auto& v = voicings[static_cast<size_t>(currentVoicingIdx)];
    currentFrets = v.frets;
    currentBaseFret = v.baseFret;
    baseFretSlider.setValue(currentBaseFret, juce::dontSendNotification);
    diagramBox.setState(currentFrets, currentBaseFret, selectedRootPc);

    juce::String posTag = (v.baseFret <= 1) ? i18n::tr("Open", "Açık") : (juce::String(v.baseFret) + "fr");
    voicingStatusLbl.setText(i18n::tr("Voicing ", "Pozisyon ") + juce::String(currentVoicingIdx + 1)
                             + " / " + juce::String(static_cast<int>(voicings.size()))
                             + "  (" + posTag + ")",
                             juce::dontSendNotification);
    refreshDetectedInfo();
}

void ChordDialogComponent::refreshDetectedInfo() {
    juce::StringArray notes;
    int nStr = std::min(track.getStringCount(), static_cast<int>(currentFrets.size()));
    for (int s = nStr - 1; s >= 0; --s) {
        int f = currentFrets[static_cast<size_t>(s)];
        if (f >= 0)
            notes.add(midiNoteToName(track.getMidiNoteFor(s, f)));
    }
    if (notes.isEmpty())
        detectedNotesLbl.setText(i18n::tr("No strings active", "Aktif tel yok"), juce::dontSendNotification);
    else
        detectedNotesLbl.setText(i18n::tr("Notes: ", "Notalar: ") + notes.joinIntoString(" - "), juce::dontSendNotification);
}

int ChordDialogComponent::getNumRows() {
    return static_cast<int>(getChordQualities().size());
}

void ChordDialogComponent::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) {
    const auto& quals = getChordQualities();
    if (row < 0 || row >= static_cast<int>(quals.size())) return;
    const auto& q = quals[static_cast<size_t>(row)];

    g.fillAll(selected ? theme::accentBlue : (row % 2 == 0 ? theme::bgDarkest.brighter(0.05f) : theme::bgDarkest.brighter(0.09f)));
    g.setColour(selected ? juce::Colours::white : theme::textPrimary);
    g.setFont(juce::Font(13.0f, selected ? juce::Font::bold : juce::Font::plain));
    juce::String label = i18n::isTurkish() ? juce::String::fromUTF8(q.displayNameTr) : juce::String(q.displayNameEn);
    g.drawText(label, 10, 0, width - 64, height, juce::Justification::centredLeft, true);

    g.setColour(selected ? juce::Colours::white.withAlpha(0.9f) : theme::accentAmber);
    g.setFont(juce::Font(12.5f, juce::Font::bold));
    juce::String preview = juce::String(pitchClassNameSharp(selectedRootPc)) + juce::String(q.symbol);
    g.drawText(preview, width - 60, 0, 52, height, juce::Justification::centredRight);
}

void ChordDialogComponent::listBoxItemClicked(int row, const juce::MouseEvent&) {
    if (row >= 0 && row < static_cast<int>(getChordQualities().size())) {
        selectedQualityIdx = row;
        regenerateVoicings(false);
    }
}

void ChordDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgPanel);
    g.setColour(theme::borderSubtle);
    g.drawLine(static_cast<float>(getWidth() / 2 - 12), 14.0f,
               static_cast<float>(getWidth() / 2 - 12), static_cast<float>(getHeight() - 14), 1.0f);
}

void ChordDialogComponent::resized() {
    auto r = getLocalBounds().reduced(16);

    auto leftCol = r.removeFromLeft(r.getWidth() / 2 - 20);
    r.removeFromLeft(24);
    auto rightCol = r;

    // Left column: 12 Root buttons (6x2 grid) + Chord Quality List + Bass + Name
    rootHeader.setBounds(leftCol.removeFromTop(20));
    leftCol.removeFromTop(4);

    int btnW = (leftCol.getWidth() - 5 * 5) / 6;
    for (int row = 0; row < 2; ++row) {
        auto bRow = leftCol.removeFromTop(28);
        for (int col = 0; col < 6; ++col) {
            rootButtons[static_cast<size_t>(row * 6 + col)].setBounds(bRow.removeFromLeft(btnW));
            bRow.removeFromLeft(5);
        }
        leftCol.removeFromTop(5);
    }
    leftCol.removeFromTop(4);

    auto nameRow = leftCol.removeFromBottom(28);
    nameLbl.setBounds(nameRow.removeFromLeft(96));
    nameEditor.setBounds(nameRow);
    leftCol.removeFromBottom(8);

    auto bassRow = leftCol.removeFromBottom(28);
    bassLbl.setBounds(bassRow.removeFromLeft(96));
    bassCombo.setBounds(bassRow);
    leftCol.removeFromBottom(10);

    qualityHeader.setBounds(leftCol.removeFromTop(20));
    leftCol.removeFromTop(4);
    qualityListBox.setBounds(leftCol);

    // Right column: Interactive Diagram + Voicing Switcher + Options + Buttons
    diagramHeader.setBounds(rightCol.removeFromTop(20));
    rightCol.removeFromTop(6);

    diagramBox.setBounds(rightCol.removeFromTop(245));
    rightCol.removeFromTop(8);

    auto voicRow = rightCol.removeFromTop(28);
    prevVoicingBtn.setBounds(voicRow.removeFromLeft(34));
    nextVoicingBtn.setBounds(voicRow.removeFromRight(34));
    voicingStatusLbl.setBounds(voicRow);
    rightCol.removeFromTop(6);

    auto baseRow = rightCol.removeFromTop(26);
    baseFretLbl.setBounds(baseRow.removeFromLeft(130));
    baseFretSlider.setBounds(baseRow.removeFromLeft(98));
    rightCol.removeFromTop(4);

    detectedNotesLbl.setBounds(rightCol.removeFromTop(20));
    rightCol.removeFromTop(8);

    writeNotesToggle.setBounds(rightCol.removeFromTop(24));
    showDiagramToggle.setBounds(rightCol.removeFromTop(24));
    auto strumRow = rightCol.removeFromTop(26);
    strumSpeedCombo.setBounds(strumRow.removeFromRight(78));
    strumRow.removeFromRight(6);
    downstrumToggle.setBounds(strumRow);

    auto footer = rightCol.removeFromBottom(32);
    applyBtn.setBounds(footer.removeFromRight(120));
    footer.removeFromRight(6);
    clearBtn.setBounds(footer.removeFromRight(78));
    footer.removeFromRight(6);
    auditionBtn.setBounds(footer);
}

} // namespace notate
