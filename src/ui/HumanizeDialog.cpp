#include "HumanizeDialog.h"
#include <random>
#include <cmath>
#include <algorithm>

namespace notate {

namespace {
// Triangular bell-curve random in [-1.0, +1.0]: clusters naturally around 0 like real musicians
float bellRand(std::mt19937& rng) {
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    return 0.5f * (dist(rng) + dist(rng));
}

bool isDrumHiHatOrCymbal(int midiNote) {
    return midiNote == 42 || midiNote == 44 || midiNote == 46
        || midiNote == 49 || midiNote == 51 || midiNote == 52
        || midiNote == 53 || midiNote == 55 || midiNote == 57 || midiNote == 59;
}

bool isDrumSnare(int midiNote) {
    return midiNote == 38 || midiNote == 40 || midiNote == 37;
}
} // namespace

HumanizeDialogComponent::HumanizeDialogComponent(Song& songRef,
                                                 int activeTrackIdx,
                                                 int selStartMeasure,
                                                 int selEndMeasure,
                                                 bool hasSelection,
                                                 std::function<void(const juce::String&)> onAppliedCallback)
    : song(songRef),
      activeTrackIndex(std::clamp(activeTrackIdx, 0, std::max(0, static_cast<int>(songRef.tracks.size()) - 1))),
      selStartM(std::max(0, selStartMeasure)),
      selEndM(std::max(selStartMeasure, selEndMeasure)),
      hasInitialSelection(hasSelection),
      onApplied(std::move(onAppliedCallback)) {
    setSize(540, 524);

    titleLabel.setText(i18n::tr("Humanize Performance", "İnsanlaştır (Humanize)"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(17.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(titleLabel);

    subtitleLabel.setText(i18n::tr("Add natural velocity dynamics, groove accents, micro-timing & gate feel (VST articulation safe, Ctrl+Z undoable).",
                                   "Doğal velocity dinamikleri, ritim vurgusu, mikro-zamanlama ve süre hissi ekler (VST artikülasyon uyumlu, Ctrl+Z destekli)."),
                          juce::dontSendNotification);
    subtitleLabel.setFont(juce::Font(12.0f));
    subtitleLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(subtitleLabel);

    auto styleLabel = [](juce::Label& l, const juce::String& txt) {
        l.setText(txt, juce::dontSendNotification);
        l.setFont(juce::Font(12.5f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, theme::textPrimary.withAlpha(0.92f));
    };

    auto setupSlider = [this](juce::Slider& s, double lo, double hi, double step, double initVal, const juce::String& suffix) {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setRange(lo, hi, step);
        s.setValue(initVal, juce::dontSendNotification);
        s.setTextValueSuffix(suffix);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 68, 22);
        s.setWantsKeyboardFocus(false);
        addAndMakeVisible(s);
    };

    styleLabel(presetLbl, i18n::tr("Feel Preset", "His Ön Ayarı"));
    addAndMakeVisible(presetLbl);
    presetCombo.setWantsKeyboardFocus(false);
    presetCombo.addItem(i18n::tr("Tight Studio / Metal (Crisp & Punchy)", "Sıkı Stüdyo / Metal (Net & Güçlü)"), 1);
    presetCombo.addItem(i18n::tr("Natural Rock / Groove (Balanced)", "Doğal Rock / Groove (Dengeli)"), 2);
    presetCombo.addItem(i18n::tr("Acoustic / Strummed (Expressive)", "Akustik / Ritim Gitar (İfadeli)"), 3);
    presetCombo.addItem(i18n::tr("Live Drummer (Pocket & Hi-Hat Groove)", "Canlı Davulcu (Pocket & Hi-Hat Groove)"), 4);
    presetCombo.addItem(i18n::tr("Loose Jazz / Blues (Laid-Back)", "Rahat Caz / Blues (Laid-Back)"), 5);
    presetCombo.onChange = [this]() { applyPreset(presetCombo.getSelectedId()); };
    addAndMakeVisible(presetCombo);

    styleLabel(scopeLbl, i18n::tr("Target Scope", "Uygulama Alanı"));
    addAndMakeVisible(scopeLbl);
    scopeCombo.setWantsKeyboardFocus(false);
    juce::String barRangeStr = (selStartM == selEndM)
        ? (i18n::tr("Bar ", "Ölçü ") + juce::String(selStartM + 1))
        : (i18n::tr("Bars ", "Ölçüler ") + juce::String(selStartM + 1) + "-" + juce::String(selEndM + 1));
    scopeCombo.addItem(i18n::tr("Selected Measures (", "Seçili Ölçüler (") + barRangeStr + ")", 1);
    scopeCombo.addItem(i18n::tr("Current Measure (Bar ", "Mevcut Ölçü (Ölçü ") + juce::String(selStartM + 1) + ")", 2);
    scopeCombo.addItem(i18n::tr("Active Track (All Measures)", "Aktif Kanal (Tüm Ölçüler)"), 3);
    scopeCombo.addItem(i18n::tr("All Tracks — Selected (", "Tüm Kanallar — Seçili (") + barRangeStr + ")", 4);
    scopeCombo.addItem(i18n::tr("All Tracks (Entire Song)", "Tüm Kanallar (Tüm Şarkı)"), 5);
    scopeCombo.setSelectedId(hasInitialSelection ? 1 : 3, juce::dontSendNotification);
    scopeCombo.onChange = [this]() { updateTargetSummary(); };
    addAndMakeVisible(scopeCombo);

    styleLabel(velLbl, i18n::tr("Velocity Variation", "Velocity Değişimi"));
    addAndMakeVisible(velLbl);
    setupSlider(velSlider, 0.0, 30.0, 1.0, 12.0, " vel");

    styleLabel(grooveLbl, i18n::tr("Beat / Groove Accent", "Vuruş / Groove Vurgusu"));
    addAndMakeVisible(grooveLbl);
    setupSlider(grooveSlider, 0.0, 100.0, 1.0, 40.0, " %");

    styleLabel(timingLbl, i18n::tr("Timing Jitter", "Zamanlama Sapması"));
    addAndMakeVisible(timingLbl);
    setupSlider(timingSlider, 0.0, 35.0, 0.5, 12.0, " ms");

    styleLabel(pocketLbl, i18n::tr("Pocket (Rush / Laid-Back)", "Pocket (Önde / Geride)"));
    addAndMakeVisible(pocketLbl);
    setupSlider(pocketSlider, -15.0, 15.0, 0.5, 2.0, " ms");

    styleLabel(gateLbl, i18n::tr("Note Length / Gate", "Nota Süresi / Gate"));
    addAndMakeVisible(gateLbl);
    setupSlider(gateSlider, 0.0, 25.0, 1.0, 8.0, " %");

    styleLabel(chordSpreadLbl, i18n::tr("Chord Micro-Spread", "Akor Tel Dağılımı"));
    addAndMakeVisible(chordSpreadLbl);
    setupSlider(chordSpreadSlider, 0.0, 18.0, 0.5, 6.0, " ms");

    preserveLegatoToggle.setButtonText(i18n::tr("Preserve H/P, Slide & Tie legato transitions",
                                                "Hammer-On/Pull-Off, Slide ve Tie legato geçişlerini koru"));
    preserveLegatoToggle.setToggleState(true, juce::dontSendNotification);
    preserveLegatoToggle.setWantsKeyboardFocus(false);
    addAndMakeVisible(preserveLegatoToggle);

    summaryBadge.setFont(juce::Font(12.2f, juce::Font::bold));
    summaryBadge.setColour(juce::Label::textColourId, theme::accentCyan);
    summaryBadge.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(summaryBadge);

    feedbackLabel.setFont(juce::Font(12.0f));
    feedbackLabel.setColour(juce::Label::textColourId, theme::accentGreen);
    feedbackLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(feedbackLabel);

    applyBtn.setButtonText(i18n::tr("Apply Humanize", "Humanize Uygula"));
    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue);
    applyBtn.setWantsKeyboardFocus(false);
    applyBtn.onClick = [this]() { runAction(false); };
    addAndMakeVisible(applyBtn);

    resetBtn.setButtonText(i18n::tr("Reset / Quantize", "Sıfırla / Quantize"));
    resetBtn.setColour(juce::TextButton::buttonColourId, theme::bgElevated);
    resetBtn.setWantsKeyboardFocus(false);
    resetBtn.onClick = [this]() { runAction(true); };
    addAndMakeVisible(resetBtn);

    closeBtn.setButtonText(i18n::tr("Close", "Kapat"));
    closeBtn.setWantsKeyboardFocus(false);
    closeBtn.onClick = [this]() {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(0);
    };
    addAndMakeVisible(closeBtn);

    // Auto-select Live Drummer preset when active track is Drums, otherwise Natural Rock
    bool activeIsDrums = (activeTrackIndex >= 0 && activeTrackIndex < static_cast<int>(song.tracks.size())
                          && song.tracks[static_cast<size_t>(activeTrackIndex)].isPercussion);
    presetCombo.setSelectedId(activeIsDrums ? 4 : 2, juce::sendNotificationSync);
    updateTargetSummary();
}

void HumanizeDialogComponent::applyPreset(int presetId) {
    switch (presetId) {
        case 1: // Tight Studio / Metal
            velSlider.setValue(8.0, juce::dontSendNotification);
            grooveSlider.setValue(30.0, juce::dontSendNotification);
            timingSlider.setValue(6.0, juce::dontSendNotification);
            pocketSlider.setValue(-1.0, juce::dontSendNotification);
            gateSlider.setValue(4.0, juce::dontSendNotification);
            chordSpreadSlider.setValue(3.5, juce::dontSendNotification);
            break;
        case 2: // Natural Rock / Groove
            velSlider.setValue(13.0, juce::dontSendNotification);
            grooveSlider.setValue(45.0, juce::dontSendNotification);
            timingSlider.setValue(12.0, juce::dontSendNotification);
            pocketSlider.setValue(2.0, juce::dontSendNotification);
            gateSlider.setValue(8.0, juce::dontSendNotification);
            chordSpreadSlider.setValue(6.0, juce::dontSendNotification);
            break;
        case 3: // Acoustic / Strummed
            velSlider.setValue(18.0, juce::dontSendNotification);
            grooveSlider.setValue(55.0, juce::dontSendNotification);
            timingSlider.setValue(17.0, juce::dontSendNotification);
            pocketSlider.setValue(3.0, juce::dontSendNotification);
            gateSlider.setValue(10.0, juce::dontSendNotification);
            chordSpreadSlider.setValue(11.0, juce::dontSendNotification);
            break;
        case 4: // Live Drummer
            velSlider.setValue(14.0, juce::dontSendNotification);
            grooveSlider.setValue(65.0, juce::dontSendNotification);
            timingSlider.setValue(11.0, juce::dontSendNotification);
            pocketSlider.setValue(3.5, juce::dontSendNotification);
            gateSlider.setValue(4.0, juce::dontSendNotification);
            chordSpreadSlider.setValue(3.0, juce::dontSendNotification);
            break;
        case 5: // Loose Jazz / Blues
            velSlider.setValue(20.0, juce::dontSendNotification);
            grooveSlider.setValue(60.0, juce::dontSendNotification);
            timingSlider.setValue(22.0, juce::dontSendNotification);
            pocketSlider.setValue(6.0, juce::dontSendNotification);
            gateSlider.setValue(13.0, juce::dontSendNotification);
            chordSpreadSlider.setValue(9.0, juce::dontSendNotification);
            break;
        default:
            break;
    }
}

HumanizeSettings HumanizeDialogComponent::gatherSettings() const {
    HumanizeSettings cfg;
    cfg.scopeMode       = std::max(0, scopeCombo.getSelectedId() - 1);
    cfg.velocityAmount  = static_cast<float>(velSlider.getValue());
    cfg.grooveAccentPct = static_cast<float>(grooveSlider.getValue());
    cfg.timingJitterMs  = static_cast<float>(timingSlider.getValue());
    cfg.pocketBiasMs    = static_cast<float>(pocketSlider.getValue());
    cfg.gateVarPct      = static_cast<float>(gateSlider.getValue());
    cfg.chordSpreadMs   = static_cast<float>(chordSpreadSlider.getValue());
    cfg.preserveLegato  = preserveLegatoToggle.getToggleState();
    return cfg;
}

void HumanizeDialogComponent::updateTargetSummary() {
    auto cfg = gatherSettings();
    int firstT = (cfg.scopeMode == 3 || cfg.scopeMode == 4) ? 0 : activeTrackIndex;
    int lastT  = (cfg.scopeMode == 3 || cfg.scopeMode == 4) ? (static_cast<int>(song.tracks.size()) - 1) : activeTrackIndex;

    int totalNotes = 0;
    int mCount = 0;
    for (int t = firstT; t <= lastT && t < static_cast<int>(song.tracks.size()); ++t) {
        const auto& tr = song.tracks[static_cast<size_t>(t)];
        int maxM = static_cast<int>(tr.measures.size()) - 1;
        if (maxM < 0) continue;

        int m0 = 0, m1 = maxM;
        if (cfg.scopeMode == 0 || cfg.scopeMode == 3) {
            m0 = std::clamp(selStartM, 0, maxM);
            m1 = std::clamp(selEndM, m0, maxM);
        } else if (cfg.scopeMode == 1) {
            m0 = std::clamp(selStartM, 0, maxM);
            m1 = m0;
        }
        if (t == firstT) mCount = (m1 - m0 + 1);

        for (int m = m0; m <= m1; ++m) {
            for (const auto& b : tr.measures[static_cast<size_t>(m)].beats) {
                if (b.isRest) continue;
                for (const auto& n : b.notes)
                    if (!n.isTied) totalNotes++;
            }
        }
    }

    int trackCount = std::max(0, lastT - firstT + 1);
    juce::String trackDesc = (trackCount == 1 && firstT >= 0 && firstT < static_cast<int>(song.tracks.size()))
        ? song.tracks[static_cast<size_t>(firstT)].name
        : (juce::String(trackCount) + i18n::tr(" tracks", " kanal"));

    summaryBadge.setText(i18n::tr("Target: ", "Hedef: ") + trackDesc + "  |  "
                         + juce::String(mCount) + i18n::tr(" bar(s)  |  ", " ölçü  |  ")
                         + juce::String(totalNotes) + i18n::tr(" notes", " nota"),
                         juce::dontSendNotification);
}

int HumanizeDialogComponent::applyHumanizeToSong(Song& song,
                                                 int activeTrackIdx,
                                                 int selStartM,
                                                 int selEndM,
                                                 const HumanizeSettings& cfg,
                                                 bool resetOnly,
                                                 int& outTracksTouched,
                                                 int& outMeasuresTouched) {
    outTracksTouched = 0;
    outMeasuresTouched = 0;
    if (song.tracks.empty()) return 0;

    int firstT = (cfg.scopeMode == 3 || cfg.scopeMode == 4) ? 0 : std::clamp(activeTrackIdx, 0, static_cast<int>(song.tracks.size()) - 1);
    int lastT  = (cfg.scopeMode == 3 || cfg.scopeMode == 4) ? (static_cast<int>(song.tracks.size()) - 1) : firstT;

    std::random_device rd;
    std::mt19937 rng(rd() ^ static_cast<unsigned int>(juce::Time::getMillisecondCounter()));

    int notesAffected = 0;

    for (int t = firstT; t <= lastT; ++t) {
        auto& tr = song.tracks[static_cast<size_t>(t)];
        int maxM = static_cast<int>(tr.measures.size()) - 1;
        if (maxM < 0) continue;

        int m0 = 0, m1 = maxM;
        if (cfg.scopeMode == 0 || cfg.scopeMode == 3) {
            m0 = std::clamp(selStartM, 0, maxM);
            m1 = std::clamp(selEndM, m0, maxM);
        } else if (cfg.scopeMode == 1) {
            m0 = std::clamp(selStartM, 0, maxM);
            m1 = m0;
        }

        bool trackChanged = false;
        int trackMeasures = (m1 - m0 + 1);
        outMeasuresTouched = std::max(outMeasuresTouched, trackMeasures);

        for (int m = m0; m <= m1; ++m) {
            auto& meas = tr.measures[static_cast<size_t>(m)];
            double beatPosQ = 0.0;

            for (size_t bIdx = 0; bIdx < meas.beats.size(); ++bIdx) {
                auto& beat = meas.beats[bIdx];
                double beatLenQ = beat.getQuarterLength();

                if (!beat.isRest && !beat.notes.empty()) {
                    // Shared beat-level micro-timing keeps chords coherent while feeling human
                    float beatTimingMs = cfg.pocketBiasMs + bellRand(rng) * cfg.timingJitterMs;

                    // Metrical groove position inside measure (supports both simple x/4 and compound 6/8, 9/8, 12/8 meters)
                    const bool isCompound8 = (meas.timeSigDenominator == 8 && meas.timeSigNumerator >= 6 && (meas.timeSigNumerator % 3) == 0);
                    bool isDownbeat = (beatPosQ < 0.05);
                    bool isOnQuarter = false;
                    bool isMidStrong = false;
                    bool isBackbeat = false;
                    if (isCompound8) {
                        double dottedPos = beatPosQ / 1.5;
                        double dFrac = dottedPos - std::floor(dottedPos);
                        bool isOnDottedBeat = (dFrac < 0.06 || dFrac > 0.94);
                        int dottedIdx = static_cast<int>(std::round(dottedPos));
                        isOnQuarter = isOnDottedBeat;
                        isMidStrong = isOnDottedBeat && (dottedIdx == 2 && meas.timeSigNumerator >= 12);
                        isBackbeat  = isOnDottedBeat && (dottedIdx == 1 || dottedIdx == 3);
                    } else {
                        double beatFrac = beatPosQ - std::floor(beatPosQ);
                        isOnQuarter = (beatFrac < 0.06 || beatFrac > 0.94);
                        int quarterIdx = static_cast<int>(std::round(beatPosQ));
                        isMidStrong = isOnQuarter && (quarterIdx == 2 && meas.getCapacityInQuarters() >= 3.9);
                        isBackbeat  = isOnQuarter && (quarterIdx == 1 || quarterIdx == 3);
                    }

                    const float grooveScale = cfg.grooveAccentPct * 0.01f;

                    for (size_t ni = 0; ni < beat.notes.size(); ++ni) {
                        auto& note = beat.notes[ni];
                        if (resetOnly) {
                            note.velocityOverride = -1;
                            note.humanizeTimingMs = 0.0f;
                            note.humanizeDurationScale = 1.0f;
                            notesAffected++;
                            trackChanged = true;
                            continue;
                        }

                        if (note.isTied) {
                            note.humanizeTimingMs = 0.0f;
                            note.humanizeDurationScale = 1.0f;
                            continue;
                        }

                        // Compute base musical velocity from Note's dynamic/accent/ghost (ignores prior humanize!)
                        int baseVel = dynamicToVelocity(note.dynamic);
                        if (note.isGhost) baseVel = static_cast<int>(baseVel * 0.55f);
                        if (note.isAccent) baseVel = std::min(127, baseVel + 16);
                        if (note.isHeavyAccent) baseVel = std::min(127, baseVel + 26);

                        // Metrical groove accent shaping (instrument-aware!)
                        float grooveDelta = 0.0f;
                        if (tr.isPercussion) {
                            if (isDrumSnare(note.fret) && isBackbeat)
                                grooveDelta = +10.0f * grooveScale;
                            else if (isDrumHiHatOrCymbal(note.fret))
                                grooveDelta = isOnQuarter ? (+4.0f * grooveScale) : (-16.0f * grooveScale);
                            else if (isDownbeat)
                                grooveDelta = +8.0f * grooveScale;
                            else if (!isOnQuarter)
                                grooveDelta = -8.0f * grooveScale;
                        } else {
                            if (isDownbeat)
                                grooveDelta = +10.0f * grooveScale;
                            else if (isMidStrong)
                                grooveDelta = +4.0f * grooveScale;
                            else if (!isOnQuarter)
                                grooveDelta = -9.0f * grooveScale;
                        }

                        float velRand = bellRand(rng) * cfg.velocityAmount;
                        // Subtle per-string dynamics inside chords (outer strings slightly clearer)
                        if (!tr.isPercussion && beat.notes.size() > 1)
                            velRand += bellRand(rng) * (cfg.velocityAmount * 0.25f);

                        int minVel = note.isGhost ? 18 : 28;
                        int newVel = std::clamp(static_cast<int>(std::round(static_cast<float>(baseVel) + grooveDelta + velRand)), minVel, 126);
                        note.velocityOverride = newVel;

                        // Micro-timing: beat pocket + per-note chord micro-spread
                        float noteTiming = beatTimingMs;
                        if (tr.isPercussion && isDrumSnare(note.fret) && isBackbeat)
                            noteTiming += 3.5f * grooveScale; // Classic live drummer snare pocket!
                        if (beat.notes.size() > 1 && cfg.chordSpreadMs > 0.01f)
                            noteTiming += bellRand(rng) * cfg.chordSpreadMs;

                        // Keep Beat 0 of Measure 0 from rushing negative past song start
                        if (m == 0 && bIdx == 0 && noteTiming < 0.0f)
                            noteTiming = std::abs(noteTiming) * 0.35f;

                        note.humanizeTimingMs = std::clamp(noteTiming, -40.0f, 40.0f);

                        // Subtle gate / note length variation (preserve H/P & Slide legato overlap cleanly!)
                        bool isLegatoOut = cfg.preserveLegato && (note.isHammerOnPullOff || note.slideType != SlideType::None);
                        if (isLegatoOut || note.isDead) {
                            note.humanizeDurationScale = 1.0f;
                        } else {
                            float gateDelta = bellRand(rng) * (cfg.gateVarPct * 0.01f);
                            note.humanizeDurationScale = std::clamp(1.0f + gateDelta, 0.72f, 1.18f);
                        }

                        notesAffected++;
                        trackChanged = true;
                    }
                }

                beatPosQ += beatLenQ;
            }
        }

        if (trackChanged)
            outTracksTouched++;
    }

    return notesAffected;
}

void HumanizeDialogComponent::runAction(bool resetOnly) {
    auto cfg = gatherSettings();
    int tracksTouched = 0;
    int measuresTouched = 0;
    int count = applyHumanizeToSong(song, activeTrackIndex, selStartM, selEndM, cfg, resetOnly, tracksTouched, measuresTouched);

    juce::String msg;
    if (count == 0) {
        msg = i18n::tr("No notes found in selected scope.", "Seçilen alanda nota bulunamadı.");
        feedbackLabel.setColour(juce::Label::textColourId, theme::accentAmber);
        feedbackLabel.setText(msg, juce::dontSendNotification);
        return;
    }

    if (resetOnly) {
        msg = i18n::tr("Reset / quantized ", "Sıfırlandı / quantize edildi: ")
            + juce::String(count) + i18n::tr(" notes across ", " nota (")
            + juce::String(measuresTouched) + i18n::tr(" bar(s).", " ölçü).");
    } else {
        msg = i18n::tr("Humanized ", "Humanize uygulandı: ")
            + juce::String(count) + i18n::tr(" notes (", " nota (")
            + juce::String(measuresTouched) + i18n::tr(" bar(s), ", " ölçü, ")
            + juce::String(tracksTouched) + i18n::tr(" track(s)).", " kanal).");
    }

    feedbackLabel.setColour(juce::Label::textColourId, theme::accentGreen);
    feedbackLabel.setText(msg, juce::dontSendNotification);
    if (onApplied)
        onApplied(msg);
}

void HumanizeDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);

    auto card = getLocalBounds().reduced(14).toFloat();
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(card, 7.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(card, 7.0f, 1.0f);

    // Subtle divider below header
    g.setColour(theme::borderSubtle.withAlpha(0.65f));
    g.drawLine(card.getX() + 14.0f, 84.0f, card.getRight() - 14.0f, 84.0f, 1.0f);

    // Summary badge background strip
    auto sb = summaryBadge.getBounds().toFloat().expanded(6.0f, 2.0f);
    g.setColour(theme::bgDarkest.withAlpha(0.8f));
    g.fillRoundedRectangle(sb, 4.0f);
    g.setColour(theme::accentBlue.withAlpha(0.4f));
    g.drawRoundedRectangle(sb, 4.0f, 1.0f);
}

void HumanizeDialogComponent::resized() {
    auto r = getLocalBounds().reduced(26, 22);

    titleLabel.setBounds(r.removeFromTop(24));
    subtitleLabel.setBounds(r.removeFromTop(34));
    r.removeFromTop(14);

    auto placeRow = [&](juce::Label& lbl, juce::Component& ctrl, int h = 26) {
        auto row = r.removeFromTop(h);
        lbl.setBounds(row.removeFromLeft(166));
        row.removeFromLeft(8);
        ctrl.setBounds(row);
        r.removeFromTop(8);
    };

    placeRow(presetLbl, presetCombo, 26);
    placeRow(scopeLbl, scopeCombo, 26);
    r.removeFromTop(4);

    placeRow(velLbl, velSlider, 24);
    placeRow(grooveLbl, grooveSlider, 24);
    placeRow(timingLbl, timingSlider, 24);
    placeRow(pocketLbl, pocketSlider, 24);
    placeRow(gateLbl, gateSlider, 24);
    placeRow(chordSpreadLbl, chordSpreadSlider, 24);

    r.removeFromTop(2);
    preserveLegatoToggle.setBounds(r.removeFromTop(24));
    r.removeFromTop(10);

    summaryBadge.setBounds(r.removeFromTop(24).reduced(6, 0));
    r.removeFromTop(6);
    feedbackLabel.setBounds(r.removeFromTop(20));

    auto btnRow = getLocalBounds().reduced(26, 22).removeFromBottom(32);
    closeBtn.setBounds(btnRow.removeFromRight(84));
    btnRow.removeFromRight(8);
    resetBtn.setBounds(btnRow.removeFromRight(134));
    btnRow.removeFromRight(8);
    applyBtn.setBounds(btnRow.removeFromRight(146));
}

} // namespace notate
