#include "FretboardComponent.h"
#include <cmath>

namespace notate {

FretboardComponent::FretboardComponent() {
    setOpaque(true);
    setWantsKeyboardFocus(false);

    scaleToggleBtn.setClickingTogglesState(true);
    scaleToggleBtn.setWantsKeyboardFocus(false);
    scaleToggleBtn.setColour(juce::TextButton::buttonOnColourId, theme::accentBlue);
    scaleToggleBtn.onClick = [this]() {
        scaleEnabled = scaleToggleBtn.getToggleState();
        updateScaleDropdownLabels();
        updateScaleInfoText();
        repaint();
        if (onScaleChanged)
            onScaleChanged(scaleRootPc, scaleIndex, scaleEnabled);
    };
    addAndMakeVisible(scaleToggleBtn);

    keyDropBtn.setWantsKeyboardFocus(false);
    keyDropBtn.onClick = [this]() { showKeyPopupMenu(); };
    addAndMakeVisible(keyDropBtn);

    scaleDropBtn.setWantsKeyboardFocus(false);
    scaleDropBtn.onClick = [this]() { showScalePopupMenu(); };
    addAndMakeVisible(scaleDropBtn);

    labelModeBtn.setClickingTogglesState(true);
    labelModeBtn.setWantsKeyboardFocus(false);
    labelModeBtn.setColour(juce::TextButton::buttonOnColourId, theme::bgHover);
    labelModeBtn.onClick = [this]() {
        showIntervals = labelModeBtn.getToggleState();
        applyLanguage();
        repaint();
    };
    addAndMakeVisible(labelModeBtn);

    findScaleBtn.setWantsKeyboardFocus(false);
    findScaleBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.18f));
    findScaleBtn.onClick = [this]() {
        if (onFindScaleRequested)
            onFindScaleRequested();
    };
    addAndMakeVisible(findScaleBtn);

    scaleInfoLabel.setFont(juce::Font(13.0f, juce::Font::bold));
    scaleInfoLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    scaleInfoLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(scaleInfoLabel);

    applyLanguage();
}

void FretboardComponent::updateScaleDropdownLabels() {
    const auto& lib = getScaleLibrary();
    scaleRootPc = ((scaleRootPc % 12) + 12) % 12;
    scaleIndex = std::clamp(scaleIndex, 0, static_cast<int>(lib.size()) - 1);

    keyDropBtn.setButtonText(pitchClassKeyDisplay(scaleRootPc));
    keyDropBtn.highlighted = scaleEnabled;
    keyDropBtn.repaint();

    const auto& sc = lib[static_cast<size_t>(scaleIndex)];
    juce::String scName = i18n::isTurkish() ? juce::String::fromUTF8(sc.nameTr) : juce::String(sc.nameEn);
    scaleDropBtn.setButtonText(scName);
    scaleDropBtn.highlighted = scaleEnabled;
    scaleDropBtn.repaint();
}

void FretboardComponent::showKeyPopupMenu() {
    juce::PopupMenu menu;
    menu.addSectionHeader(i18n::tr("Select Root Key", "Kök Ton (Key) Seç"));
    for (int pc = 0; pc < 12; ++pc)
        menu.addItem(pc + 1, pitchClassKeyDisplay(pc), true, scaleEnabled && pc == scaleRootPc);

    juce::Component::SafePointer<FretboardComponent> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&keyDropBtn),
                       [safeThis](int res) {
        if (!safeThis) return;
        if (res >= 1 && res <= 12) {
            safeThis->scaleRootPc = res - 1;
            safeThis->scaleEnabled = true;
            safeThis->scaleToggleBtn.setToggleState(true, juce::dontSendNotification);
            safeThis->updateScaleDropdownLabels();
            safeThis->updateScaleInfoText();
            safeThis->repaint();
            if (safeThis->onScaleChanged)
                safeThis->onScaleChanged(safeThis->scaleRootPc, safeThis->scaleIndex, safeThis->scaleEnabled);
        }
    });
}

void FretboardComponent::showScalePopupMenu() {
    const auto& lib = getScaleLibrary();
    juce::PopupMenu menu;

    if (scaleEnabled) {
        menu.addItem(999, i18n::tr("Hide Scale Overlay (Off)", "Dizi Gösterimini Kapat"));
        menu.addSeparator();
    }

    auto addGroup = [&](const char* enHdr, const char* trHdr, int fromIdx, int toIdx) {
        menu.addSectionHeader(i18n::tr(enHdr, trHdr));
        for (int i = fromIdx; i <= toIdx && i < static_cast<int>(lib.size()); ++i) {
            juce::String lbl = i18n::isTurkish()
                ? juce::String::fromUTF8(lib[static_cast<size_t>(i)].nameTr)
                : juce::String(lib[static_cast<size_t>(i)].nameEn);
            menu.addItem(i + 1, lbl, true, scaleEnabled && i == scaleIndex);
        }
    };

    auto addMakams = [&]() {
        menu.addSectionHeader(i18n::tr("Turkish Makams / Oud Scales", "Türk Makamları / Ud Dizileri"));
        for (int i = 0; i < static_cast<int>(lib.size()); ++i) {
            if (!lib[static_cast<size_t>(i)].isMakam) continue;
            juce::String lbl = i18n::isTurkish()
                ? juce::String::fromUTF8(lib[static_cast<size_t>(i)].nameTr)
                : juce::String(lib[static_cast<size_t>(i)].nameEn);
            menu.addItem(i + 1, lbl, true, scaleEnabled && i == scaleIndex);
        }
    };

    bool isOudTrack = (track != nullptr && track->isOud);
    if (isOudTrack) {
        // Put Turkish Makams / Oud Scales right at the top for Oud tracks!
        addMakams();
        menu.addSeparator();
    }

    addGroup("Core & Pentatonic / Blues", "Temel & Pentatonik / Blues", 0, 5);
    menu.addSeparator();
    addGroup("Modes", "Modlar", 6, 10);
    menu.addSeparator();
    addGroup("Harmonic / Melodic & Exotic", "Armonik / Melodik & Egzotik", 11, 20);
    menu.addSeparator();
    addGroup("Symmetric & World", "Simetrik & Dünya Dizileri", 21, 25);

    if (!isOudTrack) {
        menu.addSeparator();
        addMakams();
    }

    juce::Component::SafePointer<FretboardComponent> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&scaleDropBtn),
                       [safeThis](int res) {
        if (!safeThis) return;
        if (res == 999) {
            safeThis->scaleEnabled = false;
            safeThis->scaleToggleBtn.setToggleState(false, juce::dontSendNotification);
            safeThis->updateScaleDropdownLabels();
            safeThis->updateScaleInfoText();
            safeThis->repaint();
            if (safeThis->onScaleChanged)
                safeThis->onScaleChanged(safeThis->scaleRootPc, safeThis->scaleIndex, safeThis->scaleEnabled);
        } else if (res >= 1 && res <= static_cast<int>(getScaleLibrary().size())) {
            safeThis->scaleIndex = res - 1;
            safeThis->scaleEnabled = true;
            safeThis->scaleToggleBtn.setToggleState(true, juce::dontSendNotification);
            safeThis->updateScaleDropdownLabels();
            safeThis->updateScaleInfoText();
            safeThis->repaint();
            if (safeThis->onScaleChanged)
                safeThis->onScaleChanged(safeThis->scaleRootPc, safeThis->scaleIndex, safeThis->scaleEnabled);
        }
    });
}

void FretboardComponent::applyLanguage() {
    updateScaleDropdownLabels();
    scaleToggleBtn.setButtonText(i18n::tr("Scale", "Dizi"));
    scaleToggleBtn.setTooltip(i18n::tr("Show / Hide Scale Overlay on Fretboard",
                                       "Klavyede Dizi (Scale) Gösterimini Aç / Kapat"));
    keyDropBtn.setTooltip(i18n::tr("Select Scale Root Key (shows immediately on fretboard)",
                                   "Dizi Kök Tonu (Key) Seç (klavyede anında gösterir)"));
    scaleDropBtn.setTooltip(i18n::tr("Select Scale Type (shows immediately on fretboard)",
                                     "Dizi (Scale) Türü Seç (klavyede anında gösterir)"));
    labelModeBtn.setButtonText(showIntervals
        ? i18n::tr("Intervals", "Aralıklar")
        : i18n::tr("Notes", "Notalar"));
    labelModeBtn.setTooltip(i18n::tr("Switch between Note Names (E G A B D) and Scale Degrees (R b3 4 5 b7)",
                                     "Nota Adları (E G A B D) ve Dizi Dereceleri (R b3 4 5 b7) arasında geç"));
    findScaleBtn.setButtonText(i18n::tr("Find Scale", "Dizi Bul"));
    findScaleBtn.setTooltip(i18n::tr("Analyze notes in selected measures (or entire track) and detect matching scales  [Ctrl+Shift+K]",
                                     "Seçili ölçülerdeki (veya tüm kanaldaki) notaları analiz edip uyan dizileri tahmin et  [Ctrl+Shift+K]"));
    updateScaleInfoText();
    repaint();
}

void FretboardComponent::updateScaleInfoText(const juce::String& overrideText) {
    if (overrideText.isNotEmpty()) {
        scaleInfoLabel.setText(overrideText, juce::dontSendNotification);
        scaleInfoLabel.setColour(juce::Label::textColourId, theme::accentAmber);
        return;
    }

    if (!scaleEnabled) {
        scaleInfoLabel.setText(i18n::tr("Click 'Scale' or 'Find Scale' to highlight scales on the fretboard",
                                        "Klavyede dizi göstermek için 'Dizi' seçin veya 'Dizi Bul' butonuna basın"),
                               juce::dontSendNotification);
        scaleInfoLabel.setColour(juce::Label::textColourId, theme::textSecondary);
        return;
    }

    const auto& lib = getScaleLibrary();
    if (scaleIndex < 0 || scaleIndex >= static_cast<int>(lib.size())) return;
    const auto& sc = lib[static_cast<size_t>(scaleIndex)];

    juce::StringArray toneList;
    for (int iv = 0; iv < 12; ++iv) {
        if ((sc.mask & (1u << iv)) != 0) {
            int pc = (scaleRootPc + iv) % 12;
            toneList.add(showIntervals ? juce::String(intervalShortLabel(iv)) : juce::String(pitchClassNameSharp(pc)));
        }
    }

    juce::String scName = i18n::isTurkish() ? juce::String::fromUTF8(sc.nameTr) : juce::String(sc.nameEn);
    scaleInfoLabel.setText(juce::String(pitchClassNameSharp(scaleRootPc)) + " " + scName
                           + "  [" + toneList.joinIntoString(" ") + "]",
                           juce::dontSendNotification);
    scaleInfoLabel.setColour(juce::Label::textColourId, theme::accentCyan);
}

void FretboardComponent::setScaleSelection(int rootPc, int newScaleIndex, bool enableOverlay, const juce::String& detectionNote) {
    const auto& lib = getScaleLibrary();
    scaleRootPc = ((rootPc % 12) + 12) % 12;
    scaleIndex = std::clamp(newScaleIndex, 0, static_cast<int>(lib.size()) - 1);
    scaleEnabled = enableOverlay;

    scaleToggleBtn.setToggleState(scaleEnabled, juce::dontSendNotification);
    updateScaleDropdownLabels();
    updateScaleInfoText(detectionNote);
    repaint();
}

void FretboardComponent::updateScaleBarVisibility() {
    bool showScaleBar = (track != nullptr && !track->isPercussion);
    scaleToggleBtn.setVisible(showScaleBar);
    keyDropBtn.setVisible(showScaleBar);
    scaleDropBtn.setVisible(showScaleBar);
    labelModeBtn.setVisible(showScaleBar);
    findScaleBtn.setVisible(showScaleBar);
    scaleInfoLabel.setVisible(showScaleBar);
}

void FretboardComponent::setTrackAndBeat(const Track* trackPtr, const Beat* activeBeatPtr, int selectedString, bool forceRepaint) {
    if (!forceRepaint && track == trackPtr && activeBeat == activeBeatPtr && activeString == selectedString)
        return;
    bool wasPerc = (track && track->isPercussion);
    bool modeChanged = (track == nullptr) != (trackPtr == nullptr)
                    || (trackPtr && wasPerc != trackPtr->isPercussion);
    track = trackPtr;
    activeBeat = activeBeatPtr;
    activeString = selectedString;
    if (modeChanged)
        updateScaleBarVisibility();
    if (track && track->isPercussion && (!wasPerc || drumPads.empty()))
        rebuildDrumPadLayout();
    repaint();
}

void FretboardComponent::resized() {
    auto bar = getLocalBounds().removeFromTop(static_cast<int>(kScaleBarHeight)).reduced(8, 3);
    scaleToggleBtn.setBounds(bar.removeFromLeft(66));  bar.removeFromLeft(5);
    keyDropBtn.setBounds(bar.removeFromLeft(86));      bar.removeFromLeft(5);
    scaleDropBtn.setBounds(bar.removeFromLeft(224));   bar.removeFromLeft(5);
    labelModeBtn.setBounds(bar.removeFromLeft(84));    bar.removeFromLeft(6);
    findScaleBtn.setBounds(bar.removeFromLeft(98));    bar.removeFromLeft(10);
    scaleInfoLabel.setBounds(bar);

    updateScaleBarVisibility();
    rebuildDrumPadLayout();
}

float FretboardComponent::getFretX(int fret, float nutX, float boardW, int totalFrets) const {
    if (fret <= 0) return nutX;
    // Slightly logarithmic guitar fret spacing
    double totalScale = 1.0 - std::pow(2.0, -static_cast<double>(totalFrets) / 14.5);
    double pos = 1.0 - std::pow(2.0, -static_cast<double>(fret) / 14.5);
    return nutX + boardW * static_cast<float>(pos / totalScale);
}

void FretboardComponent::rebuildDrumPadLayout() {
    drumPads.clear();
    if (getWidth() < 120 || getHeight() < 50)
        return;

    const auto& kit = getGmDrumKitTable();

    struct ColSpec {
        DrumCategory cat;
        float weight;
        int subCols;
    };
    static const ColSpec cols[6] = {
        { DrumCategory::Kick,       0.85f, 1 },
        { DrumCategory::Snare,      1.10f, 1 },
        { DrumCategory::HiHat,      1.00f, 1 },
        { DrumCategory::Toms,       1.85f, 2 },
        { DrumCategory::Cymbals,    1.85f, 2 },
        { DrumCategory::Percussion, 1.15f, 1 }
    };

    float totalWeight = 0.0f;
    for (const auto& c : cols) totalWeight += c.weight;

    float padL = 10.0f;
    float padR = 10.0f;
    float topHeaderH = 26.0f;
    float colHeaderH = 21.0f;
    float padBot = 6.0f;
    float colGap = 8.0f;

    float availW = std::max(100.0f, static_cast<float>(getWidth()) - padL - padR - colGap * 5.0f);
    float bodyTop = topHeaderH + colHeaderH + 3.0f;
    float bodyH = std::max(44.0f, static_cast<float>(getHeight()) - bodyTop - padBot);

    float x = padL;
    for (const auto& c : cols) {
        float colW = availW * (c.weight / totalWeight);

        std::vector<const DrumPieceInfo*> items;
        for (const auto& p : kit) {
            if (p.category == c.cat)
                items.push_back(&p);
        }

        int nItems = static_cast<int>(items.size());
        int subCols = std::max(1, c.subCols);
        int rows = std::max(1, (nItems + subCols - 1) / subCols);
        float subGapX = 4.0f;
        float subGapY = 3.5f;
        float cellW = (colW - subGapX * static_cast<float>(subCols - 1)) / static_cast<float>(subCols);
        float cellH = std::min(32.0f, (bodyH - subGapY * static_cast<float>(rows - 1)) / static_cast<float>(rows));

        for (int i = 0; i < nItems; ++i) {
            int r = i % rows;
            int sc = i / rows;
            float px = x + static_cast<float>(sc) * (cellW + subGapX);
            float py = bodyTop + static_cast<float>(r) * (cellH + subGapY);
            drumPads.push_back({ juce::Rectangle<float>(px, py, cellW, cellH), items[static_cast<size_t>(i)] });
        }

        x += colW + colGap;
    }
}

void FretboardComponent::paintDrumMap(juce::Graphics& g) {
    if (drumPads.empty())
        rebuildDrumPadLayout();

    g.fillAll(theme::bgPanel);
    g.setColour(theme::borderSubtle);
    g.drawLine(0.0f, 0.0f, static_cast<float>(getWidth()), 0.0f, 1.0f);

    // Top title strip
    g.setColour(theme::bgPanel.darker(0.14f));
    g.fillRect(0.0f, 1.0f, static_cast<float>(getWidth()), 24.0f);
    g.setColour(theme::accentAmber);
    g.setFont(juce::Font(14.5f, juce::Font::bold));
    g.drawText(i18n::tr("GM DRUM KIT MAP", "GM DAVUL ŞEMASI"),
               10, 1, 185, 24, juce::Justification::centredLeft);

    g.setColour(theme::textSecondary);
    g.setFont(juce::Font(13.0f));
    g.drawText(i18n::tr("Click a drum pad to add/remove on current beat, or type its TAB number directly (e.g. 36 Kick, 38 Snare, 42 Hi-Hat, 49 Crash)",
                        "Mevcut vuruşa eklemek/kaldırmak için bir davul parçasına tıklayın veya TAB sayısını doğrudan yazın (ör. 36 Kick, 38 Trampet, 42 Hi-Hat, 49 Crash)"),
               196, 1, getWidth() - 206, 24, juce::Justification::centredLeft, true);

    struct ColHeaderInfo {
        DrumCategory cat;
        const char* en;
        const char* tr;
        float weight;
    };
    static const ColHeaderInfo colHeaders[6] = {
        { DrumCategory::Kick,       "KICK",       "KICK",       0.85f },
        { DrumCategory::Snare,      "SNARE",      "TRAMPET",    1.10f },
        { DrumCategory::HiHat,      "HI-HAT",     "HI-HAT",     1.00f },
        { DrumCategory::Toms,       "TOMS",       "TOMLAR",     1.85f },
        { DrumCategory::Cymbals,    "CYMBALS",    "ZİLLER",     1.85f },
        { DrumCategory::Percussion, "PERCUSSION", "PERKÜSYON",  1.15f }
    };
    float totalWeight = 0.0f;
    for (const auto& c : colHeaders) totalWeight += c.weight;
    float colGap = 8.0f;
    float availW = std::max(100.0f, static_cast<float>(getWidth()) - 20.0f - colGap * 5.0f);
    float hx = 10.0f;
    for (const auto& c : colHeaders) {
        float colW = availW * (c.weight / totalWeight);
        auto catCol = getDrumCategoryColour(c.cat);
        g.setColour(catCol.withAlpha(0.95f));
        g.setFont(juce::Font(12.5f, juce::Font::bold));
        g.drawText(i18n::tr(c.en, c.tr), static_cast<int>(hx + 2), 27, static_cast<int>(colW - 4), 18, juce::Justification::centredLeft);
        g.setColour(catCol.withAlpha(0.35f));
        g.drawLine(hx, 45.5f, hx + colW, 45.5f, 1.0f);
        hx += colW + colGap;
    }

    auto isMidiActiveOnBeat = [&](int midi) -> bool {
        if (!activeBeat || activeBeat->isRest) return false;
        for (const auto& n : activeBeat->notes) {
            if (n.fret == midi) return true;
        }
        return false;
    };

    for (const auto& pad : drumPads) {
        if (!pad.piece) continue;
        const auto& p = *pad.piece;
        auto catCol = getDrumCategoryColour(p.category);
        bool active = isMidiActiveOnBeat(p.midiNote);
        bool hovered = (p.midiNote == hoveredDrumMidi);

        if (active)
            g.setColour(catCol.withAlpha(0.35f));
        else if (hovered)
            g.setColour(theme::bgHover.brighter(0.08f));
        else
            g.setColour(theme::bgPanel);
        g.fillRoundedRectangle(pad.bounds, 4.0f);

        g.setColour(active ? catCol : (hovered ? catCol.withAlpha(0.75f) : theme::borderSubtle));
        g.drawRoundedRectangle(pad.bounds, 4.0f, active ? 1.6f : 1.0f);

        float badgeW = 32.0f;
        auto badgeRect = pad.bounds.withWidth(badgeW).reduced(2.0f);
        g.setColour(active ? catCol : catCol.withAlpha(0.26f));
        g.fillRoundedRectangle(badgeRect, 3.0f);

        g.setColour(active ? juce::Colours::black : catCol.brighter(0.35f));
        g.setFont(juce::Font(13.8f, juce::Font::bold));
        g.drawText(juce::String(p.midiNote), badgeRect.toNearestInt(), juce::Justification::centred);

        auto textRect = pad.bounds.withTrimmedLeft(badgeW + 5.0f).withTrimmedRight(4.0f);
        g.setColour(active ? juce::Colours::white : theme::textPrimary.withAlpha(0.95f));
        g.setFont(juce::Font(13.2f, active ? juce::Font::bold : juce::Font::plain));
        juce::String label = i18n::isTurkish() ? juce::String::fromUTF8(p.nameTr) : juce::String(p.shortName);
        g.drawText(label, textRect.toNearestInt(), juce::Justification::centredLeft, true);
    }
}

void FretboardComponent::paint(juce::Graphics& g) {
    if (track && track->isPercussion) {
        paintDrumMap(g);
        return;
    }

    g.fillAll(theme::bgPanel);
    g.setColour(theme::borderSubtle);
    g.drawLine(0.0f, 0.0f, static_cast<float>(getWidth()), 0.0f, 1.0f);

    if (!track) {
        g.setColour(theme::textSecondary);
        g.setFont(juce::Font(13.0f));
        g.drawText(i18n::tr("No Track", "Kanal Yok"), getLocalBounds(), juce::Justification::centred);
        return;
    }

    // Top Scale Bar Strip background
    g.setColour(theme::bgPanel.darker(0.14f));
    g.fillRect(0.0f, 1.0f, static_cast<float>(getWidth()), kScaleBarHeight - 1.0f);
    g.setColour(theme::borderSubtle.withAlpha(0.75f));
    g.drawLine(0.0f, kScaleBarHeight, static_cast<float>(getWidth()), kScaleBarHeight, 1.0f);

    int numStrings = std::max(1, track->getStringCount());
    bool isOud = track->isOud;
    int totalFrets = isOud ? std::clamp(track->fretCount, 12, 18) : std::clamp(track->fretCount, 12, 24);

    float padL = 52.0f;
    float padR = 16.0f;
    float padTop = kScaleBarHeight + 8.0f;
    float padBot = 24.0f;
    float boardW = std::max(200.0f, static_cast<float>(getWidth()) - padL - padR);
    float boardH = std::max(60.0f, static_cast<float>(getHeight()) - padTop - padBot);

    if (isOud) {
        // Authentic Fretless Oud Fingerboard (Warm Ebony/Rosewood Neck + Spruce Body & Rosette on Right!)
        juce::ColourGradient oudNeck(juce::Colour(0xff2c1e16), 0.0f, padTop,
                                     juce::Colour(0xff1b120d), 0.0f, padTop + boardH, false);
        g.setGradientFill(oudNeck);
        g.fillRoundedRectangle(padL, padTop, boardW, boardH, 4.0f);

        // Warm spruce Oud soundboard transition & ornamental rosette peeking on the right (positions 11+)
        float bodyJoinX = getFretX(std::min(11, totalFrets), padL, boardW, totalFrets);
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clipBoard;
            clipBoard.addRoundedRectangle(padL, padTop, boardW, boardH, 4.0f);
            g.reduceClipRegion(clipBoard);

            juce::ColourGradient spruce(juce::Colour(0xffb58750).withAlpha(0.30f), bodyJoinX, padTop,
                                        juce::Colour(0xff8c5f32).withAlpha(0.45f), padL + boardW, padTop + boardH, false);
            g.setGradientFill(spruce);
            g.fillRect(bodyJoinX, padTop, (padL + boardW) - bodyJoinX, boardH);

            // Curved neck-to-body wooden purfling border
            g.setColour(juce::Colour(0xffd4a36a).withAlpha(0.55f));
            g.drawLine(bodyJoinX, padTop, bodyJoinX, padTop + boardH, 1.5f);

            // Ornamental circular Oud soundhole rosette (şemsiye) motif on right edge
            float rosR = boardH * 0.42f;
            float rosCx = padL + boardW - rosR * 0.28f;
            float rosCy = padTop + boardH * 0.5f;
            g.setColour(juce::Colour(0xff140d09).withAlpha(0.55f));
            g.fillEllipse(rosCx - rosR, rosCy - rosR, rosR * 2.0f, rosR * 2.0f);
            g.setColour(juce::Colour(0xffd9a760).withAlpha(0.55f));
            g.drawEllipse(rosCx - rosR, rosCy - rosR, rosR * 2.0f, rosR * 2.0f, 1.4f);
            g.drawEllipse(rosCx - rosR * 0.72f, rosCy - rosR * 0.72f, rosR * 1.44f, rosR * 1.44f, 0.9f);
            for (int spoke = 0; spoke < 8; ++spoke) {
                float ang = static_cast<float>(spoke) * juce::MathConstants<float>::pi * 0.25f;
                g.drawLine(rosCx, rosCy, rosCx + std::cos(ang) * rosR * 0.95f, rosCy + std::sin(ang) * rosR * 0.95f, 0.8f);
            }
        }

        // Rosewood wooden border trim
        g.setColour(juce::Colour(0xff8b5e34).withAlpha(0.85f));
        g.drawRoundedRectangle(padL, padTop, boardW, boardH, 4.0f, 1.2f);

        // Warm bone/ivory Oud nut
        g.setColour(juce::Colour(0xfff1e3c6));
        g.fillRect(padL - 4.0f, padTop, 5.0f, boardH);

        // Fretless translucent semitone position guides (NO thick metallic frets!)
        static const int oudMarkers[] = { 2, 5, 7, 10, 12 };
        for (int f = 1; f <= totalFrets; ++f) {
            float x = getFretX(f, padL, boardW, totalFrets);
            float prevX = getFretX(f - 1, padL, boardW, totalFrets);
            float midX = (prevX + x) * 0.5f;

            // Subtle hairline guide so users can click accurate semitones on the fretless neck
            g.setColour(juce::Colour(0xffd6b88d).withAlpha(f == 12 ? 0.34f : 0.16f));
            g.drawLine(x, padTop + 2.0f, x, padTop + boardH - 2.0f, f == 12 ? 1.1f : 0.75f);

            // Tiny subtle brass position dots along center / octave
            g.setColour(juce::Colour(0xffd9a760).withAlpha(0.32f));
            if (f == 12) {
                g.fillEllipse(midX - 2.6f, padTop + boardH * 0.28f - 2.6f, 5.2f, 5.2f);
                g.fillEllipse(midX - 2.6f, padTop + boardH * 0.72f - 2.6f, 5.2f, 5.2f);
            } else {
                for (int d : oudMarkers) {
                    if (f == d) {
                        g.fillEllipse(midX - 2.4f, padTop + boardH * 0.5f - 2.4f, 4.8f, 4.8f);
                        break;
                    }
                }
            }

            // Position numbers below fretless neck
            if (f == 1 || f == 2 || f == 3 || f == 5 || f == 7 || f == 9 || f == 10 || f == 12 || f == 14 || f == 15) {
                g.setColour(juce::Colour(0xffd9b482));
                g.setFont(juce::Font(12.0f, f == 12 ? juce::Font::bold : juce::Font::plain));
                g.drawText(juce::String(f), static_cast<int>(midX - 12), static_cast<int>(padTop + boardH + 3),
                           24, 18, juce::Justification::centred);
            }
        }

        // Subtle "OUD / UD" badge at bottom-left
        g.setColour(juce::Colour(0xffd9a760).withAlpha(0.9f));
        g.setFont(juce::Font(11.0f, juce::Font::bold));
        g.drawText(i18n::tr("OUD", "UD"), 6, static_cast<int>(padTop + boardH + 4),
                   static_cast<int>(padL - 12), 16, juce::Justification::centred);
    } else {
        // Guitar Pro 8 sleek charcoal-slate fretboard neck (#2B2F3B -> #222631)
        juce::ColourGradient neck(juce::Colour(0xff2e3340), 0.0f, padTop,
                                  juce::Colour(0xff232732), 0.0f, padTop + boardH, false);
        g.setGradientFill(neck);
        g.fillRoundedRectangle(padL, padTop, boardW, boardH, 4.0f);
        g.setColour(theme::borderSubtle);
        g.drawRoundedRectangle(padL, padTop, boardW, boardH, 4.0f, 1.0f);

        // Nut (crisp light silver-white)
        g.setColour(juce::Colour(0xffe8ecf4));
        g.fillRect(padL - 4.0f, padTop, 5.0f, boardH);

        // Fret wires & fret numbers
        static const int singleDots[] = { 3, 5, 7, 9, 15, 17, 19, 21 };
        for (int f = 1; f <= totalFrets; ++f) {
            float x = getFretX(f, padL, boardW, totalFrets);
            float prevX = getFretX(f - 1, padL, boardW, totalFrets);
            float midX = (prevX + x) * 0.5f;

            g.setColour(juce::Colour(0xff8e97ab).withAlpha(0.75f));
            g.drawLine(x, padTop, x, padTop + boardH, 1.35f);

            // Subtle cool-silver inlays
            g.setColour(juce::Colour(0xffb8c1d4).withAlpha(0.42f));
            if (f == 12 || f == 24) {
                g.fillEllipse(midX - 3.5f, padTop + boardH * 0.28f - 3.5f, 7.0f, 7.0f);
                g.fillEllipse(midX - 3.5f, padTop + boardH * 0.72f - 3.5f, 7.0f, 7.0f);
            } else {
                for (int d : singleDots) {
                    if (f == d) {
                        g.fillEllipse(midX - 3.5f, padTop + boardH * 0.5f - 3.5f, 7.0f, 7.0f);
                        break;
                    }
                }
            }

            // Fret number below board
            if (f == 1 || f == 3 || f == 5 || f == 7 || f == 9 || f == 12 || f == 15 || f == 17 || f == 19 || f == 21 || f == 24) {
                g.setColour(theme::textSecondary);
                g.setFont(juce::Font(12.5f, juce::Font::bold));
                g.drawText(juce::String(f), static_cast<int>(midX - 12), static_cast<int>(padTop + boardH + 3),
                           24, 18, juce::Justification::centred);
            }
        }
    }

    // Capo bar indicator if capo > 0
    if (track->capo > 0 && track->capo <= totalFrets) {
        float cx = (getFretX(track->capo - 1, padL, boardW, totalFrets) + getFretX(track->capo, padL, boardW, totalFrets)) * 0.5f;
        g.setColour(theme::accentAmber.withAlpha(0.65f));
        g.fillRoundedRectangle(cx - 4.0f, padTop - 2.0f, 8.0f, boardH + 4.0f, 3.0f);
    }

    // Strings & Tuning labels (Oud draws authentic paired double-course strings on courses 1..5 + single bass bam!)
    float strGap = (numStrings > 1) ? (boardH - 18.0f) / static_cast<float>(numStrings - 1) : 0.0f;
    for (int s = 0; s < numStrings; ++s) {
        float sy = padTop + 9.0f + s * strGap;
        float thickness = 1.0f + static_cast<float>(s) * 0.34f;

        if (isOud) {
            bool isBassBam = (s == numStrings - 1 && numStrings >= 6);
            auto strCol = (s == activeString)
                ? theme::accentAmber.brighter(0.25f)
                : (s <= 1 ? juce::Colour(0xffe6dcc8).withAlpha(0.76f) : juce::Colour(0xffd4b07e).withAlpha(0.74f));
            g.setColour(strCol);
            if (isBassBam) {
                // Single wound bass bam string (6th course)
                g.drawLine(padL - 4.0f, sy, padL + boardW, sy, 2.2f);
            } else {
                // Paired double-course Oud strings (courses 1..5)
                float pairThickness = 0.85f + static_cast<float>(s) * 0.16f;
                g.drawLine(padL - 4.0f, sy - 1.15f, padL + boardW, sy - 1.15f, pairThickness);
                g.drawLine(padL - 4.0f, sy + 1.15f, padL + boardW, sy + 1.15f, pairThickness);
            }
        } else {
            g.setColour(s == activeString ? theme::accentBlue.brighter(0.2f) : juce::Colour(0xffbfc7d6).withAlpha(0.68f));
            g.drawLine(padL - 4.0f, sy, padL + boardW, sy, thickness);
        }

        auto lblRect = juce::Rectangle<float>(6.0f, sy - 9.0f, padL - 14.0f, 18.0f);
        if (s == activeString) {
            g.setColour(theme::accentAmber);
            g.fillRoundedRectangle(lblRect, 3.0f);
            g.setColour(juce::Colour(0xff1b1f27));
        } else {
            g.setColour(isOud ? juce::Colour(0xfff0dcc0) : theme::textPrimary.withAlpha(0.9f));
        }
        g.setFont(juce::Font(13.0f, juce::Font::bold));
        g.drawText(midiNoteToName(track->getMidiNoteFor(s, 0)),
                   lblRect.toNearestInt(), juce::Justification::centred);
    }

    // Guitar Pro 8-style Scale Overlay (drawn across all frets before active beat notes)
    if (scaleEnabled) {
        float maxRad = (numStrings > 1) ? std::min(9.5f, strGap * 0.45f) : 9.5f;
        for (int s = 0; s < numStrings; ++s) {
            float sy = padTop + 9.0f + s * strGap;
            for (int f = 0; f <= totalFrets; ++f) {
                int midi = track->getMidiNoteFor(s, f);
                int pc = ((midi % 12) + 12) % 12;
                if (!isPitchClassInScale(pc, scaleRootPc, scaleIndex))
                    continue;

                float nx = (f == 0)
                    ? (padL - 2.0f)
                    : (getFretX(f - 1, padL, boardW, totalFrets) + getFretX(f, padL, boardW, totalFrets)) * 0.5f;

                // Keep dots fitting cleanly on higher narrow frets
                float fretW = (f == 0) ? 18.0f : (getFretX(f, padL, boardW, totalFrets) - getFretX(f - 1, padL, boardW, totalFrets));
                float r = std::min(maxRad, std::max(6.8f, fretW * 0.42f));

                bool isRoot = (pc == scaleRootPc);
                g.setColour(isRoot ? theme::accentAmber : juce::Colour(0xffeaf0fa).withAlpha(0.92f));
                g.fillEllipse(nx - r, sy - r, r * 2.0f, r * 2.0f);
                g.setColour(isRoot ? juce::Colours::white.withAlpha(0.85f) : theme::bgDarkest.withAlpha(0.65f));
                g.drawEllipse(nx - r, sy - r, r * 2.0f, r * 2.0f, isRoot ? 1.3f : 1.0f);

                int rel = (pc - scaleRootPc + 12) % 12;
                juce::String txt = showIntervals ? juce::String(intervalShortLabel(rel)) : juce::String(pitchClassNameSharp(pc));
                g.setColour(juce::Colour(0xff14171f));
                g.setFont(juce::Font(r < 8.0f ? 9.5f : 10.8f, juce::Font::bold));
                g.drawText(txt, static_cast<int>(nx - r - 1.0f), static_cast<int>(sy - r),
                           static_cast<int>(r * 2.0f + 2.0f), static_cast<int>(r * 2.0f), juce::Justification::centred);
            }
        }
    }

    // Active notes on the beat (drawn prominently on top of scale overlay!)
    if (activeBeat && !activeBeat->isRest) {
        for (const auto& note : activeBeat->notes) {
            if (note.stringIndex < 0 || note.stringIndex >= numStrings) continue;
            if (note.fret < 0 || note.fret > totalFrets) continue;
            float sy = padTop + 9.0f + note.stringIndex * strGap;
            float nx = (note.fret == 0)
                ? (padL - 2.0f)
                : (getFretX(note.fret - 1, padL, boardW, totalFrets) + getFretX(note.fret, padL, boardW, totalFrets)) * 0.5f;

            bool isSelected = (note.stringIndex == activeString);
            juce::Colour fillCol = isSelected
                ? theme::accentBlue
                : (scaleEnabled ? theme::accentGreen : juce::Colour(0xfff5f7fb));
            juce::Colour txtCol = (isSelected || scaleEnabled)
                ? juce::Colours::white
                : juce::Colour(0xff1c1f26);

            g.setColour(fillCol);
            g.fillEllipse(nx - 10.5f, sy - 10.5f, 21.0f, 21.0f);
            g.setColour(juce::Colours::white);
            g.drawEllipse(nx - 10.5f, sy - 10.5f, 21.0f, 21.0f, 1.8f);

            int midi = track->getMidiNoteFor(note.stringIndex, note.fret);
            g.setColour(txtCol);
            g.setFont(juce::Font(11.8f, juce::Font::bold));
            g.drawText(pitchClassNameSharp(midi % 12), static_cast<int>(nx - 11), static_cast<int>(sy - 8),
                       22, 16, juce::Justification::centred);
        }
    }
}

void FretboardComponent::mouseMove(const juce::MouseEvent& e) {
    if (!track || !track->isPercussion) {
        if (hoveredDrumMidi != -1) {
            hoveredDrumMidi = -1;
            setMouseCursor(juce::MouseCursor::NormalCursor);
            repaint();
        }
        return;
    }

    int found = -1;
    auto pt = e.position;
    for (const auto& pad : drumPads) {
        if (pad.piece && pad.bounds.contains(pt)) {
            found = pad.piece->midiNote;
            break;
        }
    }
    if (found != hoveredDrumMidi) {
        hoveredDrumMidi = found;
        setMouseCursor(found >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void FretboardComponent::mouseExit(const juce::MouseEvent&) {
    if (hoveredDrumMidi != -1) {
        hoveredDrumMidi = -1;
        setMouseCursor(juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void FretboardComponent::mouseDown(const juce::MouseEvent& e) {
    if (!track) return;

    if (track->isPercussion) {
        if (!onDrumPadClicked) return;
        auto pt = e.position;
        for (const auto& pad : drumPads) {
            if (pad.piece && pad.bounds.contains(pt)) {
                onDrumPadClicked(pad.piece->defaultLane, pad.piece->midiNote);
                return;
            }
        }
        return;
    }

    if (!onFretClicked || static_cast<float>(e.y) < kScaleBarHeight)
        return;

    int numStrings = std::max(1, track->getStringCount());
    int totalFrets = track->isOud ? std::clamp(track->fretCount, 12, 18) : std::clamp(track->fretCount, 12, 24);
    float padL = 52.0f;
    float padR = 16.0f;
    float padTop = kScaleBarHeight + 8.0f;
    float padBot = 24.0f;
    float boardW = std::max(200.0f, static_cast<float>(getWidth()) - padL - padR);
    float boardH = std::max(60.0f, static_cast<float>(getHeight()) - padTop - padBot);

    float strGap = (numStrings > 1) ? (boardH - 18.0f) / static_cast<float>(numStrings - 1) : 1.0f;
    int sIdx = std::clamp(static_cast<int>(std::round((static_cast<float>(e.y) - (padTop + 9.0f)) / std::max(1.0f, strGap))),
                          0, numStrings - 1);

    int clickedFret = 0;
    if (static_cast<float>(e.x) <= padL + 2.0f) {
        clickedFret = 0;
    } else {
        for (int f = 1; f <= totalFrets; ++f) {
            if (static_cast<float>(e.x) <= getFretX(f, padL, boardW, totalFrets)) {
                clickedFret = f;
                break;
            }
            clickedFret = totalFrets;
        }
    }

    onFretClicked(sIdx, clickedFret);
}

} // namespace notate
