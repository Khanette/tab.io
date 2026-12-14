#include "SwingDialog.h"
#include <algorithm>
#include <cmath>

namespace notate {

namespace {

// Piecewise-linear musical swing warp within a pair of subdivisions [0..1]:
// 0.0 -> 0.0 (on-beat anchored), 0.5 -> ratio (off-beat swung), 1.0 -> 1.0 (next beat anchored)
double computeSwingShiftQuarters(double beatPosQ, int subdivision, float swingRatioPct, bool& outIsOffbeat, bool& outIsOnbeat) {
    outIsOffbeat = false;
    outIsOnbeat = false;

    const double ratio = std::clamp(static_cast<double>(swingRatioPct) / 100.0, 0.50, 0.78);
    if (std::abs(ratio - 0.50) < 0.0005)
        return 0.0;

    const double pairLenQ = (subdivision == 16) ? 0.5 : 1.0;
    double wrapped = std::fmod(beatPosQ, pairLenQ);
    if (wrapped < 0.0) wrapped += pairLenQ;
    double phase = wrapped / pairLenQ; // [0.0 .. 1.0)
    if (phase > 0.985) phase = 0.0;

    if (phase < 0.03) {
        outIsOnbeat = true;
        return 0.0;
    }

    if (std::abs(phase - 0.5) < 0.045)
        outIsOffbeat = true;

    double warpedPhase = (phase <= 0.5)
        ? (phase / 0.5) * ratio
        : (ratio + ((phase - 0.5) / 0.5) * (1.0 - ratio));

    return (warpedPhase - phase) * pairLenQ;
}

juce::String describeSwingFeel(float ratioPct) {
    if (ratioPct <= 50.6f) return i18n::tr("Straight (Quantized)", "Düz (Quantized)");
    if (ratioPct < 57.5f)  return i18n::tr("Subtle / Light Groove", "Hafif Groove");
    if (ratioPct < 63.0f)  return i18n::tr("MPC / Funk Pocket", "MPC / Funk Pocket");
    if (ratioPct < 69.0f)  return i18n::tr("Classic Triplet Swing / Shuffle", "Klasik Üçleme Swing / Shuffle");
    return i18n::tr("Heavy Blues / Dotted Boogie", "Ağır Blues / Dotted Shuffle");
}

} // namespace

// ============================================================================
// SwingGridVisualizer — Live straight vs swung rhythmic timeline preview
// ============================================================================
void SwingGridVisualizer::setParams(int subDiv, float ratioPct, int upbeatVelDelta, double tempoBpm) {
    subdivision = (subDiv == 16) ? 16 : 8;
    swingRatioPct = std::clamp(ratioPct, 50.0f, 75.0f);
    upbeatVel = std::clamp(upbeatVelDelta, -24, 24);
    bpm = std::clamp(tempoBpm, 30.0, 320.0);
    repaint();
}

void SwingGridVisualizer::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(theme::bgDarkest);
    g.fillRoundedRectangle(b, 7.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(b.reduced(0.5f), 7.0f, 1.0f);

    const float padL = 78.0f;
    const float padR = 16.0f;
    const float x0 = b.getX() + padL;
    const float w = std::max(40.0f, b.getWidth() - padL - padR);
    const float topRowY = b.getY() + 28.0f;
    const float botRowY = b.getY() + 58.0f;

    // Header info: Feel label + exact ms shift at current BPM
    const double pairQ = (subdivision == 16) ? 0.5 : 1.0;
    const double shiftQ = (std::clamp(static_cast<double>(swingRatioPct) / 100.0, 0.5, 0.78) - 0.5) * pairQ;
    const double shiftMs = shiftQ * (60000.0 / bpm);

    g.setColour(theme::accentAmber);
    g.setFont(juce::Font(11.4f, juce::Font::bold));
    juce::String header = describeSwingFeel(swingRatioPct)
        + "  •  " + juce::String(swingRatioPct, 1) + "%"
        + "  (+" + juce::String(shiftMs, 1) + " ms @ " + juce::String(static_cast<int>(std::round(bpm))) + " BPM)";
    g.drawText(header, static_cast<int>(b.getX() + 10), static_cast<int>(b.getY() + 5),
               static_cast<int>(b.getWidth() - 20), 16, juce::Justification::centredLeft);

    // Row labels
    g.setColour(theme::textSecondary);
    g.setFont(juce::Font(10.5f, juce::Font::bold));
    g.drawText(i18n::tr("Straight", "Düz (50%)"), 8, static_cast<int>(topRowY - 6), 64, 16, juce::Justification::centredRight);
    g.setColour(theme::accentCyan);
    g.drawText(i18n::tr("Swung", "Swingli"), 8, static_cast<int>(botRowY - 6), 64, 16, juce::Justification::centredRight);

    // 2 quarter-note beats preview (4 eighth notes OR 8 sixteenth notes)
    const int numPairs = (subdivision == 16) ? 4 : 2;
    const float pairW = w / static_cast<float>(numPairs);
    const float ratio = std::clamp(swingRatioPct / 100.0f, 0.5f, 0.78f);

    // Horizontal rails
    g.setColour(juce::Colour(0xff242e42));
    g.drawHorizontalLine(static_cast<int>(topRowY + 4), x0, x0 + w);
    g.drawHorizontalLine(static_cast<int>(botRowY + 4), x0, x0 + w);

    for (int p = 0; p < numPairs; ++p) {
        float px = x0 + static_cast<float>(p) * pairW;
        float straightOffX = px + pairW * 0.5f;
        float swungOffX = px + pairW * ratio;

        // Vertical beat guide
        g.setColour(juce::Colour(0xff2c384f));
        g.drawVerticalLine(static_cast<int>(std::round(px)), topRowY - 6.0f, botRowY + 14.0f);

        // Straight row blocks (ghost reference)
        float blockW = std::max(10.0f, pairW * 0.42f);
        g.setColour(theme::textSecondary.withAlpha(0.28f));
        g.fillRoundedRectangle(px + 2.0f, topRowY - 3.0f, blockW, 13.0f, 3.0f);
        g.fillRoundedRectangle(straightOffX + 2.0f, topRowY - 3.0f, blockW, 13.0f, 3.0f);

        // Shift guide line from straight off-beat to swung off-beat
        if (swungOffX > straightOffX + 2.0f) {
            g.setColour(theme::accentAmber.withAlpha(0.65f));
            g.drawLine(straightOffX + 5.0f, topRowY + 11.0f, swungOffX + 5.0f, botRowY - 4.0f, 1.3f);
        }

        // Swung row blocks: longer on-beat + delayed, tighter off-beat!
        float onW = std::max(10.0f, (swungOffX - px) - 4.0f);
        float offW = std::max(8.0f, (px + pairW - swungOffX) - 4.0f);
        g.setColour(theme::accentCyan.withAlpha(0.85f));
        g.fillRoundedRectangle(px + 2.0f, botRowY - 4.0f, onW, 15.0f, 3.5f);

        float velAlpha = std::clamp(0.75f + static_cast<float>(upbeatVel) / 60.0f, 0.38f, 1.0f);
        g.setColour(theme::accentAmber.withAlpha(velAlpha));
        g.fillRoundedRectangle(swungOffX + 2.0f, botRowY - 4.0f, offW, 15.0f, 3.5f);

        // Beat count labels under rails
        g.setColour(theme::textSecondary.withAlpha(0.82f));
        g.setFont(juce::Font(9.5f, juce::Font::bold));
        juce::String onTxt = (subdivision == 8) ? juce::String(p + 1) : (p % 2 == 0 ? juce::String(p / 2 + 1) : "&");
        juce::String offTxt = (subdivision == 8) ? "&" : (p % 2 == 0 ? "e" : "a");
        g.drawText(onTxt, static_cast<int>(px + 2), static_cast<int>(botRowY + 13), 18, 12, juce::Justification::centredLeft);
        g.drawText(offTxt, static_cast<int>(swungOffX + 2), static_cast<int>(botRowY + 13), 18, 12, juce::Justification::centredLeft);
    }
    g.setColour(juce::Colour(0xff2c384f));
    g.drawVerticalLine(static_cast<int>(std::round(x0 + w)), topRowY - 6.0f, botRowY + 14.0f);
}

// ============================================================================
// SwingDialogComponent
// ============================================================================
SwingDialogComponent::SwingDialogComponent(
    Song& songRef,
    int activeTrackIdx,
    int selStartM,
    int selStartB,
    int selEndM,
    int selEndB,
    bool hasSelection,
    std::function<void(const juce::String&)> onAppliedCallback,
    std::function<void(int)> onPlayFromMeasureCallback,
    std::function<void()> onStopPlaybackCallback,
    std::function<bool()> isPlayingCallback)
    : song(songRef),
      activeTrackIndex(std::clamp(activeTrackIdx, 0, std::max(0, static_cast<int>(songRef.tracks.size()) - 1))),
      selStartMeasure(std::max(0, selStartM)),
      selStartBeat(std::max(0, selStartB)),
      selEndMeasure(std::max(selStartM, selEndM)),
      selEndBeat(std::max(0, selEndB)),
      hasInitialSelection(hasSelection),
      onApplied(std::move(onAppliedCallback)),
      onPlayFromMeasure(std::move(onPlayFromMeasureCallback)),
      onStopPlayback(std::move(onStopPlaybackCallback)),
      isPlayingFn(std::move(isPlayingCallback)) {

    setSize(580, 592);

    titleLabel.setText(i18n::tr("Swing Feel & Groove Module", "Swing & Groove Modülü"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(17.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(titleLabel);

    subtitleLabel.setText(i18n::tr("Apply authentic tempo-locked 8th or 16th swing to selected notes or measure ranges (non-destructive, stacks with Humanize, Ctrl+Z undoable).",
                                   "Seçili notalara veya ölçülere tempoya kilitli 8'lik / 16'lık swing uygular (notasyonu bozmaz, Humanize ile birleşir, Ctrl+Z destekli)."),
                          juce::dontSendNotification);
    subtitleLabel.setFont(juce::Font(11.6f));
    subtitleLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(subtitleLabel);

    auto styleLabel = [](juce::Label& l, const juce::String& txt) {
        l.setText(txt, juce::dontSendNotification);
        l.setFont(juce::Font(12.2f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, theme::textPrimary.withAlpha(0.92f));
    };

    // Presets
    styleLabel(presetLbl, i18n::tr("Groove Preset:", "Groove Ön Ayarı:"));
    addAndMakeVisible(presetLbl);
    presetCombo.setWantsKeyboardFocus(false);
    presetCombo.addItem(i18n::tr("Classic Blues / Rock Shuffle (8th — 66.7% Triplet)", "Klasik Blues / Rock Shuffle (8'lik — %66.7 Üçleme)"), 1);
    presetCombo.addItem(i18n::tr("Jazz Swing Feel (8th — 64% + Soft Upbeats)", "Caz Swing Hissi (8'lik — %64 + Yumuşak Upbeat)"), 2);
    presetCombo.addItem(i18n::tr("Light Pop / Indie Groove (8th — 56%)", "Hafif Pop / Indie Groove (8'lik — %56)"), 3);
    presetCombo.addItem(i18n::tr("Funk / MPC 16th Pocket (16th — 59%)", "Funk / MPC 16'lık Pocket (16'lık — %59)"), 4);
    presetCombo.addItem(i18n::tr("Neo-Soul / R&B 16th Swing (16th — 64%)", "Neo-Soul / R&B 16'lık Swing (16'lık — %64)"), 5);
    presetCombo.addItem(i18n::tr("Hard Boogie / Heavy Dotted Shuffle (8th — 72%)", "Ağır Boogie / Dotted Shuffle (8'lik — %72)"), 6);
    presetCombo.addItem(i18n::tr("Straight / Quantized (50% — Remove Swing)", "Düz / Quantized (%50 — Swing Kaldır)"), 7);
    presetCombo.onChange = [this]() { applyPreset(presetCombo.getSelectedId()); };
    addAndMakeVisible(presetCombo);

    // Target scope (Selected Notes vs Measure Range vs Current Measure vs Track vs All Tracks)
    styleLabel(scopeLbl, i18n::tr("Target Scope:", "Uygulama Alanı:"));
    addAndMakeVisible(scopeLbl);
    scopeCombo.setWantsKeyboardFocus(false);
    scopeCombo.addItem(i18n::tr("Selected Notes Only (Exact Selection)", "Sadece Seçili Notalar (Tam Seçim)"), 1);
    scopeCombo.addItem(i18n::tr("Measure Range — Active Track", "Ölçü Aralığı — Aktif Kanal"), 2);
    scopeCombo.addItem(i18n::tr("Current Measure Only (Bar ", "Sadece Mevcut Ölçü (Ölçü ") + juce::String(selStartMeasure + 1) + ")", 3);
    scopeCombo.addItem(i18n::tr("Active Track (All Measures)", "Aktif Kanal (Tüm Ölçüler)"), 4);
    scopeCombo.addItem(i18n::tr("All Tracks — Measure Range", "Tüm Kanallar — Ölçü Aralığı"), 5);
    scopeCombo.addItem(i18n::tr("Entire Song (All Tracks & Measures)", "Tüm Şarkı (Tüm Kanallar & Ölçüler)"), 6);
    scopeCombo.setSelectedId(hasInitialSelection ? 1 : 2, juce::dontSendNotification);
    scopeCombo.onChange = [this]() { updateScopeControls(); updateTargetSummary(); };
    addAndMakeVisible(scopeCombo);

    int maxBar = std::max(1, song.getMeasureCount());
    styleLabel(barRangeLbl, i18n::tr("Measures (Bars):", "Ölçü Aralığı:"));
    addAndMakeVisible(barRangeLbl);

    startBarSlider.setSliderStyle(juce::Slider::IncDecButtons);
    startBarSlider.setRange(1, maxBar, 1);
    startBarSlider.setValue(std::clamp(selStartMeasure + 1, 1, maxBar), juce::dontSendNotification);
    startBarSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 40, 22);
    startBarSlider.setWantsKeyboardFocus(false);
    startBarSlider.onValueChange = [this]() {
        if (endBarSlider.getValue() < startBarSlider.getValue())
            endBarSlider.setValue(startBarSlider.getValue(), juce::dontSendNotification);
        updateTargetSummary();
    };
    addAndMakeVisible(startBarSlider);

    dashLbl.setText("-", juce::dontSendNotification);
    dashLbl.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(dashLbl);

    endBarSlider.setSliderStyle(juce::Slider::IncDecButtons);
    endBarSlider.setRange(1, maxBar, 1);
    int defaultEnd = hasInitialSelection ? (selEndMeasure + 1) : std::min(maxBar, selStartMeasure + 4);
    endBarSlider.setValue(std::clamp(defaultEnd, 1, maxBar), juce::dontSendNotification);
    endBarSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 40, 22);
    endBarSlider.setWantsKeyboardFocus(false);
    endBarSlider.onValueChange = [this]() {
        if (startBarSlider.getValue() > endBarSlider.getValue())
            startBarSlider.setValue(endBarSlider.getValue(), juce::dontSendNotification);
        updateTargetSummary();
    };
    addAndMakeVisible(endBarSlider);

    // Subdivision toggle pills (8th vs 16th)
    styleLabel(subDivLbl, i18n::tr("Swing Grid:", "Swing Bölümü:"));
    addAndMakeVisible(subDivLbl);

    sub8Btn.setButtonText(i18n::tr("8th Notes (1/8 Shuffle)", "8'lik Notalar (1/8 Shuffle)"));
    sub8Btn.setWantsKeyboardFocus(false);
    sub8Btn.onClick = [this]() {
        activeSubdivision = 8;
        updateSubdivisionButtons();
        visualizer.setParams(activeSubdivision, static_cast<float>(ratioSlider.getValue()),
                             static_cast<int>(accentSlider.getValue()), song.tempo);
    };
    addAndMakeVisible(sub8Btn);

    sub16Btn.setButtonText(i18n::tr("16th Notes (1/16 Funk/MPC)", "16'lık Notalar (1/16 Funk/MPC)"));
    sub16Btn.setWantsKeyboardFocus(false);
    sub16Btn.onClick = [this]() {
        activeSubdivision = 16;
        updateSubdivisionButtons();
        visualizer.setParams(activeSubdivision, static_cast<float>(ratioSlider.getValue()),
                             static_cast<int>(accentSlider.getValue()), song.tempo);
    };
    addAndMakeVisible(sub16Btn);

    addAndMakeVisible(visualizer);

    // Swing Ratio Slider
    styleLabel(ratioLbl, i18n::tr("Swing Amount:", "Swing Oranı:"));
    addAndMakeVisible(ratioLbl);
    ratioSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    ratioSlider.setRange(50.0, 75.0, 0.5);
    ratioSlider.setValue(66.5, juce::dontSendNotification);
    ratioSlider.setTextValueSuffix(" %");
    ratioSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 68, 22);
    ratioSlider.setWantsKeyboardFocus(false);
    ratioSlider.onValueChange = [this]() {
        visualizer.setParams(activeSubdivision, static_cast<float>(ratioSlider.getValue()),
                             static_cast<int>(accentSlider.getValue()), song.tempo);
    };
    addAndMakeVisible(ratioSlider);

    // Upbeat Velocity Feel Slider
    styleLabel(accentLbl, i18n::tr("Upbeat Velocity:", "Upbeat Vurgusu:"));
    addAndMakeVisible(accentLbl);
    accentSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    accentSlider.setRange(-20.0, 20.0, 1.0);
    accentSlider.setValue(-6.0, juce::dontSendNotification);
    accentSlider.setTextValueSuffix(" vel");
    accentSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 68, 22);
    accentSlider.setWantsKeyboardFocus(false);
    accentSlider.onValueChange = [this]() {
        visualizer.setParams(activeSubdivision, static_cast<float>(ratioSlider.getValue()),
                             static_cast<int>(accentSlider.getValue()), song.tempo);
    };
    addAndMakeVisible(accentSlider);

    autoGateToggle.setButtonText(i18n::tr("Auto groove gate (lengthen on-beats & tighten swung upbeats)",
                                          "Otomatik groove süresi (vuruşu uzat, swingli upbeat'i sıkılaştır)"));
    autoGateToggle.setToggleState(true, juce::dontSendNotification);
    autoGateToggle.setWantsKeyboardFocus(false);
    addAndMakeVisible(autoGateToggle);

    skipTripletsToggle.setButtonText(i18n::tr("Preserve written triplets (do not double-swing existing 3:2 tuplets)",
                                              "Yazılı üçlemeleri koru (mevcut 3:2 üçlemelere tekrar swing uygulama)"));
    skipTripletsToggle.setToggleState(true, juce::dontSendNotification);
    skipTripletsToggle.setWantsKeyboardFocus(false);
    addAndMakeVisible(skipTripletsToggle);

    summaryBadge.setFont(juce::Font(12.0f, juce::Font::bold));
    summaryBadge.setColour(juce::Label::textColourId, theme::accentCyan);
    addAndMakeVisible(summaryBadge);

    feedbackLabel.setFont(juce::Font(11.8f, juce::Font::bold));
    feedbackLabel.setColour(juce::Label::textColourId, theme::accentGreen);
    addAndMakeVisible(feedbackLabel);

    playBtn.setButtonText(i18n::tr("Play", "Çal"));
    playBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.35f));
    playBtn.setWantsKeyboardFocus(false);
    playBtn.onClick = [this]() {
        if (isPlayingFn && isPlayingFn()) {
            if (onStopPlayback) onStopPlayback();
        } else if (onPlayFromMeasure) {
            auto cfg = gatherSettings();
            int startM = (cfg.scopeMode == 0 || cfg.scopeMode == 2) ? selStartMeasure
                       : ((cfg.scopeMode == 1 || cfg.scopeMode == 4) ? cfg.startMeasure : 0);
            onPlayFromMeasure(std::max(0, startM));
        }
        updatePlayBtn();
    };
    addAndMakeVisible(playBtn);

    applyBtn.setButtonText(i18n::tr("Apply Swing", "Swing Uygula"));
    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue);
    applyBtn.setWantsKeyboardFocus(false);
    applyBtn.onClick = [this]() { runAction(false); };
    addAndMakeVisible(applyBtn);

    resetBtn.setButtonText(i18n::tr("Straight (50%)", "Düz Yap (%50)"));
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

    // Pre-populate from current measure's existing swing if already swung, otherwise Classic Shuffle
    bool loadedExisting = false;
    if (activeTrackIndex >= 0 && activeTrackIndex < static_cast<int>(song.tracks.size())) {
        const auto& tr = song.tracks[static_cast<size_t>(activeTrackIndex)];
        if (selStartMeasure >= 0 && selStartMeasure < static_cast<int>(tr.measures.size())) {
            const auto& m = tr.measures[static_cast<size_t>(selStartMeasure)];
            if (m.swingSubdivision > 0 && m.swingRatioPct > 50.5f) {
                activeSubdivision = (m.swingSubdivision == 16) ? 16 : 8;
                ratioSlider.setValue(m.swingRatioPct, juce::dontSendNotification);
                loadedExisting = true;
            }
        }
    }
    if (!loadedExisting)
        presetCombo.setSelectedId(1, juce::sendNotificationSync);
    else {
        updateSubdivisionButtons();
        visualizer.setParams(activeSubdivision, static_cast<float>(ratioSlider.getValue()),
                             static_cast<int>(accentSlider.getValue()), song.tempo);
    }

    updateScopeControls();
    updateTargetSummary();
    startTimerHz(12);
}

SwingDialogComponent::~SwingDialogComponent() {
    stopTimer();
}

void SwingDialogComponent::timerCallback() {
    updatePlayBtn();
}

void SwingDialogComponent::updatePlayBtn() {
    bool playing = isPlayingFn && isPlayingFn();
    playBtn.setButtonText(playing ? i18n::tr("Stop", "Durdur") : i18n::tr("Play", "Çal"));
    playBtn.setColour(juce::TextButton::buttonColourId,
                      playing ? theme::accentRed.darker(0.25f) : theme::accentGreen.darker(0.35f));
}

void SwingDialogComponent::applyPreset(int presetId) {
    switch (presetId) {
        case 1: // Classic Blues / Rock Shuffle (8th Triplet)
            activeSubdivision = 8;
            ratioSlider.setValue(66.5, juce::dontSendNotification);
            accentSlider.setValue(-5.0, juce::dontSendNotification);
            autoGateToggle.setToggleState(true, juce::dontSendNotification);
            break;
        case 2: // Jazz Swing Feel
            activeSubdivision = 8;
            ratioSlider.setValue(64.0, juce::dontSendNotification);
            accentSlider.setValue(-10.0, juce::dontSendNotification);
            autoGateToggle.setToggleState(true, juce::dontSendNotification);
            break;
        case 3: // Light Pop / Indie Groove
            activeSubdivision = 8;
            ratioSlider.setValue(56.0, juce::dontSendNotification);
            accentSlider.setValue(-3.0, juce::dontSendNotification);
            autoGateToggle.setToggleState(true, juce::dontSendNotification);
            break;
        case 4: // Funk / MPC 16th Pocket
            activeSubdivision = 16;
            ratioSlider.setValue(59.0, juce::dontSendNotification);
            accentSlider.setValue(4.0, juce::dontSendNotification);
            autoGateToggle.setToggleState(true, juce::dontSendNotification);
            break;
        case 5: // Neo-Soul / R&B 16th Swing
            activeSubdivision = 16;
            ratioSlider.setValue(64.0, juce::dontSendNotification);
            accentSlider.setValue(-8.0, juce::dontSendNotification);
            autoGateToggle.setToggleState(true, juce::dontSendNotification);
            break;
        case 6: // Hard Boogie / Heavy Dotted Shuffle
            activeSubdivision = 8;
            ratioSlider.setValue(72.0, juce::dontSendNotification);
            accentSlider.setValue(-4.0, juce::dontSendNotification);
            autoGateToggle.setToggleState(true, juce::dontSendNotification);
            break;
        case 7: // Straight (50%)
            ratioSlider.setValue(50.0, juce::dontSendNotification);
            accentSlider.setValue(0.0, juce::dontSendNotification);
            break;
        default:
            break;
    }
    updateSubdivisionButtons();
    visualizer.setParams(activeSubdivision, static_cast<float>(ratioSlider.getValue()),
                         static_cast<int>(accentSlider.getValue()), song.tempo);
}

void SwingDialogComponent::updateSubdivisionButtons() {
    auto stylePill = [](juce::TextButton& b, bool active) {
        b.setColour(juce::TextButton::buttonColourId, active ? theme::accentAmber.darker(0.25f) : theme::bgElevated);
        b.setColour(juce::TextButton::textColourOffId, active ? juce::Colours::white : theme::textPrimary);
    };
    stylePill(sub8Btn, activeSubdivision == 8);
    stylePill(sub16Btn, activeSubdivision == 16);
}

void SwingDialogComponent::updateScopeControls() {
    int mode = std::max(0, scopeCombo.getSelectedId() - 1);
    bool showBarSliders = (mode == 1 || mode == 4);
    barRangeLbl.setVisible(showBarSliders);
    startBarSlider.setVisible(showBarSliders);
    dashLbl.setVisible(showBarSliders);
    endBarSlider.setVisible(showBarSliders);
    resized();
}

SwingSettings SwingDialogComponent::gatherSettings() const {
    SwingSettings cfg;
    cfg.scopeMode = std::max(0, scopeCombo.getSelectedId() - 1);
    cfg.startMeasure = std::max(0, static_cast<int>(startBarSlider.getValue()) - 1);
    cfg.endMeasure = std::max(cfg.startMeasure, static_cast<int>(endBarSlider.getValue()) - 1);
    cfg.subdivision = activeSubdivision;
    cfg.swingRatioPct = static_cast<float>(ratioSlider.getValue());
    cfg.upbeatVelocityDelta = static_cast<int>(std::round(accentSlider.getValue()));
    cfg.autoGrooveGate = autoGateToggle.getToggleState();
    cfg.skipWrittenTriplets = skipTripletsToggle.getToggleState();
    return cfg;
}

void SwingDialogComponent::updateTargetSummary() {
    auto cfg = gatherSettings();
    bool allTracks = (cfg.scopeMode == 4 || cfg.scopeMode == 5);
    int firstT = allTracks ? 0 : activeTrackIndex;
    int lastT = allTracks ? (static_cast<int>(song.tracks.size()) - 1) : activeTrackIndex;

    int totalNotes = 0;
    int barCount = 0;
    for (int t = firstT; t <= lastT && t < static_cast<int>(song.tracks.size()); ++t) {
        const auto& tr = song.tracks[static_cast<size_t>(t)];
        int maxM = static_cast<int>(tr.measures.size()) - 1;
        if (maxM < 0) continue;

        int m0 = 0, m1 = maxM;
        if (cfg.scopeMode == 0) {
            m0 = std::clamp(selStartMeasure, 0, maxM);
            m1 = std::clamp(selEndMeasure, m0, maxM);
        } else if (cfg.scopeMode == 1 || cfg.scopeMode == 4) {
            m0 = std::clamp(cfg.startMeasure, 0, maxM);
            m1 = std::clamp(cfg.endMeasure, m0, maxM);
        } else if (cfg.scopeMode == 2) {
            m0 = std::clamp(selStartMeasure, 0, maxM);
            m1 = m0;
        }
        if (t == firstT) barCount = (m1 - m0 + 1);

        for (int m = m0; m <= m1; ++m) {
            const auto& meas = tr.measures[static_cast<size_t>(m)];
            int b0 = (cfg.scopeMode == 0 && m == selStartMeasure) ? std::max(0, selStartBeat) : 0;
            int b1 = (cfg.scopeMode == 0 && m == selEndMeasure)
                ? std::min(selEndBeat, static_cast<int>(meas.beats.size()) - 1)
                : (static_cast<int>(meas.beats.size()) - 1);
            for (int b = b0; b <= b1 && b < static_cast<int>(meas.beats.size()); ++b) {
                if (meas.beats[static_cast<size_t>(b)].isRest) continue;
                for (const auto& n : meas.beats[static_cast<size_t>(b)].notes)
                    if (!n.isTied) ++totalNotes;
            }
        }
    }

    int trackCount = std::max(0, lastT - firstT + 1);
    juce::String trackDesc = (trackCount == 1 && firstT >= 0 && firstT < static_cast<int>(song.tracks.size()))
        ? song.tracks[static_cast<size_t>(firstT)].name
        : (juce::String(trackCount) + i18n::tr(" tracks", " kanal"));

    juce::String scopeNote = (cfg.scopeMode == 0 && hasInitialSelection)
        ? i18n::tr("Selected Notes", "Seçili Notalar")
        : (juce::String(barCount) + i18n::tr(" bar(s)", " ölçü"));

    summaryBadge.setText(i18n::tr("Target: ", "Hedef: ") + trackDesc + "  |  "
                         + scopeNote + "  |  "
                         + juce::String(totalNotes) + i18n::tr(" notes", " nota"),
                         juce::dontSendNotification);
}

int SwingDialogComponent::applySwingToSong(Song& song,
                                           int activeTrackIdx,
                                           int selStartM,
                                           int selStartB,
                                           int selEndM,
                                           int selEndB,
                                           const SwingSettings& cfg,
                                           bool resetToStraight,
                                           int& outTracksTouched,
                                           int& outMeasuresTouched) {
    outTracksTouched = 0;
    outMeasuresTouched = 0;
    if (song.tracks.empty()) return 0;

    bool allTracks = (cfg.scopeMode == 4 || cfg.scopeMode == 5);
    int firstT = allTracks ? 0 : std::clamp(activeTrackIdx, 0, static_cast<int>(song.tracks.size()) - 1);
    int lastT  = allTracks ? (static_cast<int>(song.tracks.size()) - 1) : firstT;

    const bool isStraight = resetToStraight || (cfg.swingRatioPct <= 50.25f);
    const float ratio = isStraight ? 0.50f : std::clamp(cfg.swingRatioPct / 100.0f, 0.50f, 0.78f);
    const double pairHalfQ = (cfg.subdivision == 16) ? 0.25 : 0.50;

    int notesAffected = 0;
    for (int t = firstT; t <= lastT && t < static_cast<int>(song.tracks.size()); ++t) {
        auto& tr = song.tracks[static_cast<size_t>(t)];
        int maxM = static_cast<int>(tr.measures.size()) - 1;
        if (maxM < 0) continue;

        int m0 = 0, m1 = maxM;
        if (cfg.scopeMode == 0) {
            m0 = std::clamp(selStartM, 0, maxM);
            m1 = std::clamp(selEndM, m0, maxM);
        } else if (cfg.scopeMode == 1 || cfg.scopeMode == 4) {
            m0 = std::clamp(cfg.startMeasure, 0, maxM);
            m1 = std::clamp(cfg.endMeasure, m0, maxM);
        } else if (cfg.scopeMode == 2) {
            m0 = std::clamp(selStartM, 0, maxM);
            m1 = m0;
        }

        bool trackHadEdit = false;
        for (int m = m0; m <= m1; ++m) {
            auto& meas = tr.measures[static_cast<size_t>(m)];
            int b0 = (cfg.scopeMode == 0 && m == selStartM) ? std::max(0, selStartB) : 0;
            int b1 = (cfg.scopeMode == 0 && m == selEndM)
                ? std::min(selEndB, static_cast<int>(meas.beats.size()) - 1)
                : (static_cast<int>(meas.beats.size()) - 1);

            bool fullMeasureCovered = (b0 == 0 && b1 >= static_cast<int>(meas.beats.size()) - 1);

            double posQ = 0.0;
            bool measureHadAnyNote = false;
            for (int b = 0; b < static_cast<int>(meas.beats.size()); ++b) {
                auto& beat = meas.beats[static_cast<size_t>(b)];
                double bl = beat.getQuarterLength();

                if (b >= b0 && b <= b1 && !beat.isRest && !beat.notes.empty()) {
                    bool isTriplet = (beat.tupletNumerator == 3 && beat.tupletDenominator == 2);
                    for (auto& note : beat.notes) {
                        if (note.isTied) {
                            note.swingShiftQuarters = 0.0f;
                            note.swingGateScale = 1.0f;
                            note.swingVelocityDelta = 0;
                            continue;
                        }

                        if (isStraight || (cfg.skipWrittenTriplets && isTriplet)) {
                            note.swingShiftQuarters = 0.0f;
                            note.swingGateScale = 1.0f;
                            note.swingVelocityDelta = 0;
                            ++notesAffected;
                            measureHadAnyNote = true;
                            continue;
                        }

                        bool isOffbeat = false, isOnbeat = false;
                        double shiftQ = computeSwingShiftQuarters(posQ, cfg.subdivision, cfg.swingRatioPct, isOffbeat, isOnbeat);
                        note.swingShiftQuarters = static_cast<float>(std::clamp(shiftQ, -0.35, 0.35));

                        // Groove gate shaping (lengthen on-beat pairs, tighten swung off-beat pairs so groove breathes cleanly)
                        float gScale = 1.0f;
                        if (cfg.autoGrooveGate && !note.isDead && !note.isStaccato && !note.isLetRing
                            && !note.isHammerOnPullOff && note.slideType == SlideType::None) {
                            bool matchesGridDur = std::abs(bl - pairHalfQ) < 0.08;
                            if (matchesGridDur) {
                                if (isOnbeat)
                                    gScale = std::clamp(1.0f + (ratio - 0.50f) * 1.45f, 1.0f, 1.36f);
                                else if (isOffbeat)
                                    gScale = std::clamp(1.0f - (ratio - 0.50f) * 1.55f, 0.56f, 1.0f);
                            }
                        }
                        note.swingGateScale = gScale;
                        note.swingVelocityDelta = isOffbeat ? std::clamp(cfg.upbeatVelocityDelta, -24, 24) : 0;

                        ++notesAffected;
                        measureHadAnyNote = true;
                    }
                }
                posQ += bl;
            }

            // Update visual measure Swing Feel badge cleanly
            if (fullMeasureCovered || measureHadAnyNote) {
                if (isStraight) {
                    if (fullMeasureCovered) {
                        meas.swingSubdivision = 0;
                        meas.swingRatioPct = 50.0f;
                    } else {
                        // Clear badge if no swung notes remain in this measure
                        bool anyLeft = false;
                        for (const auto& bt : meas.beats)
                            for (const auto& nt : bt.notes)
                                if (std::abs(nt.swingShiftQuarters) > 0.001f) { anyLeft = true; break; }
                        if (!anyLeft) {
                            meas.swingSubdivision = 0;
                            meas.swingRatioPct = 50.0f;
                        }
                    }
                } else {
                    meas.swingSubdivision = cfg.subdivision;
                    meas.swingRatioPct = cfg.swingRatioPct;
                }
                trackHadEdit = true;
                if (t == firstT) ++outMeasuresTouched;
            }
        }
        if (trackHadEdit) ++outTracksTouched;
    }

    return notesAffected;
}

void SwingDialogComponent::runAction(bool resetToStraight) {
    auto cfg = gatherSettings();
    int tracksTouched = 0, measuresTouched = 0;
    int notesCount = applySwingToSong(song, activeTrackIndex,
                                      selStartMeasure, selStartBeat, selEndMeasure, selEndBeat,
                                      cfg, resetToStraight, tracksTouched, measuresTouched);

    bool straight = resetToStraight || (cfg.swingRatioPct <= 50.25f);
    juce::String msg;
    if (straight) {
        ratioSlider.setValue(50.0, juce::dontSendNotification);
        visualizer.setParams(activeSubdivision, 50.0f, 0, song.tempo);
        msg = i18n::tr("Swing cleared (Straight 50%): ", "Swing temizlendi (Düz %50): ")
            + juce::String(notesCount) + i18n::tr(" note(s) in ", " nota, ")
            + juce::String(measuresTouched) + i18n::tr(" bar(s).", " ölçü.");
    } else {
        juce::String subStr = (cfg.subdivision == 16) ? "1/16" : "1/8";
        msg = i18n::tr("Swing applied (", "Swing uygulandı (")
            + subStr + " " + juce::String(cfg.swingRatioPct, 1) + "%): "
            + juce::String(notesCount) + i18n::tr(" note(s), ", " nota, ")
            + juce::String(measuresTouched) + i18n::tr(" bar(s).", " ölçü.");
    }

    feedbackLabel.setText(msg, juce::dontSendNotification);
    if (onApplied) onApplied(msg);
}

void SwingDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
    auto card = getLocalBounds().reduced(12).toFloat();
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(card, 8.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(card, 8.0f, 1.0f);
}

void SwingDialogComponent::resized() {
    auto r = getLocalBounds().reduced(24, 20);
    titleLabel.setBounds(r.removeFromTop(24));
    subtitleLabel.setBounds(r.removeFromTop(34));
    r.removeFromTop(8);

    auto placeRow = [&](juce::Label& lbl, juce::Component& ctrl, int h = 26) {
        auto row = r.removeFromTop(h);
        lbl.setBounds(row.removeFromLeft(142));
        row.removeFromLeft(8);
        ctrl.setBounds(row);
        r.removeFromTop(7);
    };

    placeRow(presetLbl, presetCombo, 26);
    placeRow(scopeLbl, scopeCombo, 26);

    if (barRangeLbl.isVisible()) {
        auto row = r.removeFromTop(25);
        barRangeLbl.setBounds(row.removeFromLeft(142));
        row.removeFromLeft(8);
        startBarSlider.setBounds(row.removeFromLeft(86));
        dashLbl.setBounds(row.removeFromLeft(18));
        endBarSlider.setBounds(row.removeFromLeft(86));
        r.removeFromTop(7);
    }

    {
        auto row = r.removeFromTop(26);
        subDivLbl.setBounds(row.removeFromLeft(142));
        row.removeFromLeft(8);
        int half = (row.getWidth() - 6) / 2;
        sub8Btn.setBounds(row.removeFromLeft(half));
        row.removeFromLeft(6);
        sub16Btn.setBounds(row);
        r.removeFromTop(9);
    }

    visualizer.setBounds(r.removeFromTop(96));
    r.removeFromTop(10);

    placeRow(ratioLbl, ratioSlider, 24);
    placeRow(accentLbl, accentSlider, 24);

    autoGateToggle.setBounds(r.removeFromTop(22));
    r.removeFromTop(4);
    skipTripletsToggle.setBounds(r.removeFromTop(22));
    r.removeFromTop(8);

    summaryBadge.setBounds(r.removeFromTop(20));
    feedbackLabel.setBounds(r.removeFromTop(20));

    auto footer = r.removeFromBottom(32);
    closeBtn.setBounds(footer.removeFromRight(76)); footer.removeFromRight(6);
    resetBtn.setBounds(footer.removeFromRight(114)); footer.removeFromRight(6);
    playBtn.setBounds(footer.removeFromRight(76)); footer.removeFromRight(8);
    applyBtn.setBounds(footer);
}

} // namespace notate
