#include "BendDialog.h"
#include <algorithm>
#include <cmath>

namespace notate {

static constexpr float kMaxBendSemitones = 6.0f; // 3 full steps (Guitar Pro 8 max)

// ============================================================================
// BendCurveCanvas — Interactive Guitar Pro 8-style pitch bend graph
// ============================================================================
BendCurveCanvas::BendCurveCanvas(int baseMidi)
    : baseMidiNote(baseMidi) {
    points = Note::makeDefaultBendCurve(BendType::Bend, 2.0f);
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
}

void BendCurveCanvas::setCurve(const std::vector<BendPoint>& pts, float smooth, bool vib) {
    points = pts;
    smoothness = std::clamp(smooth, 0.0f, 1.0f);
    peakVibrato = vib;
    normalizeEndpoints();
    repaint();
}

void BendCurveCanvas::normalizeEndpoints() {
    if (points.size() < 2)
        points = Note::makeDefaultBendCurve(BendType::Bend, 2.0f);
    for (auto& p : points) {
        p.position = std::clamp(p.position, 0.0f, 1.0f);
        p.semitones = std::clamp(p.semitones, 0.0f, kMaxBendSemitones);
    }
    std::sort(points.begin(), points.end(), [](const BendPoint& a, const BendPoint& b) {
        return a.position < b.position;
    });
    points.front().position = 0.0f;
    points.back().position = 1.0f;
}

void BendCurveCanvas::startPreviewSweep(double durationSec) {
    previewActive = true;
    previewStartMs = juce::Time::getMillisecondCounterHiRes();
    previewDurationMs = std::clamp(durationSec, 0.25, 4.0) * 1000.0;
    previewNormPos = 0.0f;
    startTimerHz(60);
    repaint();
}

void BendCurveCanvas::timerCallback() {
    if (!previewActive) {
        stopTimer();
        return;
    }
    double elapsed = juce::Time::getMillisecondCounterHiRes() - previewStartMs;
    if (elapsed >= previewDurationMs) {
        previewActive = false;
        previewNormPos = 0.0f;
        stopTimer();
    } else {
        previewNormPos = static_cast<float>(std::clamp(elapsed / previewDurationMs, 0.0, 1.0));
    }
    repaint();
}

juce::Rectangle<float> BendCurveCanvas::getPlotArea() const {
    auto b = getLocalBounds().toFloat();
    return { b.getX() + 48.0f, b.getY() + 26.0f, std::max(40.0f, b.getWidth() - 98.0f), std::max(40.0f, b.getHeight() - 48.0f) };
}

juce::Point<float> BendCurveCanvas::curveToScreen(float normX, float semitones) const {
    auto plot = getPlotArea();
    float x = plot.getX() + std::clamp(normX, 0.0f, 1.0f) * plot.getWidth();
    float y = plot.getBottom() - (std::clamp(semitones, 0.0f, kMaxBendSemitones) / kMaxBendSemitones) * plot.getHeight();
    return { x, y };
}

void BendCurveCanvas::screenToCurve(juce::Point<float> pt, float& outNormX, float& outSemitones, bool allowSnap) const {
    auto plot = getPlotArea();
    float nx = std::clamp((pt.x - plot.getX()) / std::max(1.0f, plot.getWidth()), 0.0f, 1.0f);
    float semi = std::clamp(((plot.getBottom() - pt.y) / std::max(1.0f, plot.getHeight())) * kMaxBendSemitones, 0.0f, kMaxBendSemitones);

    if (allowSnap && snapQuarter) {
        // Snap Y to quarter-step (0.5 semitones) and X gently to 1/24 grid (4.17%)
        semi = std::round(semi * 2.0f) * 0.5f;
        nx = std::round(nx * 24.0f) / 24.0f;
    } else {
        semi = std::round(semi * 20.0f) / 20.0f; // 0.05 st precision
    }
    outNormX = std::clamp(nx, 0.0f, 1.0f);
    outSemitones = std::clamp(semi, 0.0f, kMaxBendSemitones);
}

int BendCurveCanvas::findHitPoint(juce::Point<float> pt, float radiusPx) const {
    int best = -1;
    float bestDist = radiusPx;
    for (int i = 0; i < static_cast<int>(points.size()); ++i) {
        auto sp = curveToScreen(points[static_cast<size_t>(i)].position, points[static_cast<size_t>(i)].semitones);
        float d = sp.getDistanceFrom(pt);
        if (d <= bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

void BendCurveCanvas::paint(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    g.setColour(theme::bgDarkest);
    g.fillRoundedRectangle(bounds, 7.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 7.0f, 1.0f);

    auto plot = getPlotArea();

    // Subtle plot background
    g.setColour(juce::Colour(0xff10141d));
    g.fillRoundedRectangle(plot, 4.0f);

    // Horizontal pitch gridlines (every 0.5 semitones = 1/4 step from 0..6.0 st)
    for (int q = 0; q <= 12; ++q) {
        float semi = static_cast<float>(q) * 0.5f;
        float y = curveToScreen(0.0f, semi).y;
        bool isWholeStep = (q % 4 == 0);
        bool isHalfStep = (q % 2 == 0) && !isWholeStep;

        if (isWholeStep) {
            g.setColour(juce::Colour(0xff334155));
            g.drawHorizontalLine(static_cast<int>(std::round(y)), plot.getX(), plot.getRight());
        } else if (isHalfStep) {
            g.setColour(juce::Colour(0xff232d40));
            g.drawHorizontalLine(static_cast<int>(std::round(y)), plot.getX(), plot.getRight());
        } else {
            g.setColour(juce::Colour(0xff1a2232));
            const float dashes[2] = { 3.0f, 3.0f };
            g.drawDashedLine({ plot.getX(), y, plot.getRight(), y }, dashes, 2, 0.9f);
        }

        // Left Y-axis step labels (0, 1/4, 1/2, 3/4, Full, 1 1/4, 1 1/2, 2, 2 1/2, 3)
        if (q == 0 || isWholeStep || isHalfStep || q == 1 || q == 3 || q == 5) {
            juce::String lbl = (q == 0) ? "0" : Note::formatBendStepsLabel(semi);
            g.setColour(isWholeStep ? theme::textPrimary : theme::textSecondary);
            g.setFont(juce::Font(isWholeStep ? 11.0f : 9.8f, isWholeStep ? juce::Font::bold : juce::Font::plain));
            g.drawText(lbl, 4, static_cast<int>(y - 7), 40, 14, juce::Justification::centredRight);
        }

        // Right Y-axis exact target note name on every semitone (0, +1, +2, +3, +4, +5, +6)
        if (q % 2 == 0) {
            int semiInt = q / 2;
            int targetMidi = std::clamp(baseMidiNote + semiInt, 0, 127);
            g.setColour(isWholeStep ? theme::accentCyan.withAlpha(0.92f) : theme::textSecondary.withAlpha(0.75f));
            g.setFont(juce::Font(10.0f, isWholeStep ? juce::Font::bold : juce::Font::plain));
            g.drawText(midiNoteToName(targetMidi), static_cast<int>(plot.getRight() + 6),
                       static_cast<int>(y - 7), 42, 14, juce::Justification::centredLeft);
        }
    }

    // Vertical 12-column time gridlines (Guitar Pro 8 style)
    for (int col = 0; col <= 12; ++col) {
        float nx = static_cast<float>(col) / 12.0f;
        float x = plot.getX() + nx * plot.getWidth();
        bool isQuarter = (col % 3 == 0);
        g.setColour(isQuarter ? juce::Colour(0xff2c364b) : juce::Colour(0xff1b2230));
        g.drawVerticalLine(static_cast<int>(std::round(x)), plot.getY(), plot.getBottom());

        if (isQuarter) {
            juce::String pct = juce::String(static_cast<int>(std::round(nx * 100.0f))) + "%";
            g.setColour(theme::textSecondary.withAlpha(0.75f));
            g.setFont(juce::Font(9.5f));
            g.drawText(pct, static_cast<int>(x - 16), static_cast<int>(plot.getBottom() + 4), 32, 14, juce::Justification::centred);
        }
    }

    // Build high-resolution evaluated curve path using the EXACT Note::evaluateBendSemitonesAt engine!
    Note evalNote;
    evalNote.bendType = Note::inferBendTypeFromPoints(points);
    if (evalNote.bendType == BendType::None) evalNote.bendType = BendType::Bend;
    evalNote.bendPoints = points;
    evalNote.bendCurveSmoothness = smoothness;
    evalNote.bendVibratoOnPeak = peakVibrato;

    juce::Path curvePath;
    juce::Path fillPath;
    constexpr int samples = 160;
    for (int i = 0; i <= samples; ++i) {
        float nx = static_cast<float>(i) / static_cast<float>(samples);
        float semi = evalNote.evaluateBendSemitonesAt(nx, static_cast<double>(nx) * 1.2);
        auto sp = curveToScreen(nx, semi);
        if (i == 0) {
            curvePath.startNewSubPath(sp);
            fillPath.startNewSubPath(sp.x, plot.getBottom());
            fillPath.lineTo(sp);
        } else {
            curvePath.lineTo(sp);
            fillPath.lineTo(sp);
        }
    }
    fillPath.lineTo(plot.getRight(), plot.getBottom());
    fillPath.closeSubPath();

    // Soft glowing area fill under bend curve
    juce::ColourGradient grad(juce::Colour(0xffef4444).withAlpha(0.28f), plot.getX(), plot.getY(),
                              juce::Colour(0xfff97316).withAlpha(0.03f), plot.getX(), plot.getBottom(), false);
    g.setGradientFill(grad);
    g.fillPath(fillPath);

    // Outer subtle glow + crisp foreground bend curve
    g.setColour(juce::Colour(0xfff97316).withAlpha(0.30f));
    g.strokePath(curvePath, juce::PathStrokeType(5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xfffb923c));
    g.strokePath(curvePath, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Animated preview playhead sweep
    if (previewActive) {
        float px = plot.getX() + previewNormPos * plot.getWidth();
        float curSemi = evalNote.evaluateBendSemitonesAt(previewNormPos, static_cast<double>(previewNormPos) * (previewDurationMs * 0.001));
        auto dot = curveToScreen(previewNormPos, curSemi);
        g.setColour(theme::accentCyan.withAlpha(0.85f));
        g.drawVerticalLine(static_cast<int>(std::round(px)), plot.getY(), plot.getBottom());
        g.setColour(theme::accentCyan);
        g.fillEllipse(dot.x - 5.5f, dot.y - 5.5f, 11.0f, 11.0f);
        g.setColour(juce::Colours::white);
        g.fillEllipse(dot.x - 2.5f, dot.y - 2.5f, 5.0f, 5.0f);
    }

    // Draw interactive control point handles
    for (int i = 0; i < static_cast<int>(points.size()); ++i) {
        const auto& pt = points[static_cast<size_t>(i)];
        auto sp = curveToScreen(pt.position, pt.semitones);
        bool isActive = (i == draggedIdx || i == hoveredIdx);
        float r = isActive ? 7.2f : 5.6f;

        if (isActive) {
            g.setColour(theme::accentCyan.withAlpha(0.28f));
            g.fillEllipse(sp.x - 12.0f, sp.y - 12.0f, 24.0f, 24.0f);
        }
        g.setColour(isActive ? theme::accentCyan : theme::accentBlue);
        g.fillEllipse(sp.x - r, sp.y - r, r * 2.0f, r * 2.0f);
        g.setColour(juce::Colours::white);
        g.drawEllipse(sp.x - r, sp.y - r, r * 2.0f, r * 2.0f, isActive ? 2.0f : 1.4f);
    }

    // Top HUD readout (active point or overall peak info)
    int infoIdx = (draggedIdx >= 0) ? draggedIdx : hoveredIdx;
    juce::String hudText;
    if (infoIdx >= 0 && infoIdx < static_cast<int>(points.size())) {
        const auto& pt = points[static_cast<size_t>(infoIdx)];
        int pct = static_cast<int>(std::round(pt.position * 100.0f));
        int nearestMidi = std::clamp(baseMidiNote + static_cast<int>(std::round(pt.semitones)), 0, 127);
        juce::String stepTxt = pt.semitones < 0.1f ? "0" : Note::formatBendStepsLabel(pt.semitones);
        hudText = i18n::tr("Point ", "Nokta ") + juce::String(infoIdx + 1)
                + "  |  " + juce::String(pct) + "%"
                + "  |  " + stepTxt + " (+" + juce::String(pt.semitones, 2) + " st -> " + midiNoteToName(nearestMidi) + ")";
        g.setColour(theme::accentCyan);
    } else {
        hudText = i18n::tr("Drag points to shape bend  •  Click curve to add point  •  Right-click / Double-click point to remove",
                           "Noktaları sürükleyerek eğriyi şekillendir  •  Eğriye tıkla: nokta ekle  •  Sağ tık / Çift tık: nokta sil");
        g.setColour(theme::textSecondary);
    }
    g.setFont(juce::Font(11.0f, infoIdx >= 0 ? juce::Font::bold : juce::Font::plain));
    g.drawText(hudText, static_cast<int>(plot.getX()), 5, static_cast<int>(plot.getWidth()), 18, juce::Justification::centredLeft);

    // Axis titles
    g.setColour(theme::textSecondary.withAlpha(0.75f));
    g.setFont(juce::Font(9.5f, juce::Font::bold));
    g.drawText(i18n::tr("STEP", "TON"), 4, 6, 40, 14, juce::Justification::centredRight);
    g.drawText(i18n::tr("NOTE", "NOTA"), static_cast<int>(plot.getRight() + 6), 6, 42, 14, juce::Justification::centredLeft);
}

void BendCurveCanvas::mouseMove(const juce::MouseEvent& e) {
    int hit = findHitPoint(e.position);
    if (hit != hoveredIdx) {
        hoveredIdx = hit;
        setMouseCursor(hit >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor);
        repaint();
    }
}

void BendCurveCanvas::mouseExit(const juce::MouseEvent&) {
    if (hoveredIdx >= 0) {
        hoveredIdx = -1;
        repaint();
    }
}

void BendCurveCanvas::mouseDown(const juce::MouseEvent& e) {
    int hit = findHitPoint(e.position);
    if (e.mods.isRightButtonDown()) {
        // Right-click deletes interior control point
        if (hit > 0 && hit < static_cast<int>(points.size()) - 1 && points.size() > 2) {
            points.erase(points.begin() + hit);
            hoveredIdx = -1;
            draggedIdx = -1;
            repaint();
            if (onCurveChanged) onCurveChanged();
        }
        return;
    }

    if (hit >= 0) {
        draggedIdx = hit;
        hoveredIdx = hit;
        repaint();
        return;
    }

    // Click inside plot adds a new control point (up to 12 points)
    auto plot = getPlotArea();
    if (plot.expanded(8.0f).contains(e.position) && points.size() < 12) {
        float nx = 0.5f, semi = 2.0f;
        screenToCurve(e.position, nx, semi, !e.mods.isAltDown());
        nx = std::clamp(nx, 0.03f, 0.97f);
        points.push_back({ nx, semi, false });
        normalizeEndpoints();
        // Select newly inserted point for immediate dragging
        int inserted = findHitPoint(curveToScreen(nx, semi), 18.0f);
        draggedIdx = inserted;
        hoveredIdx = inserted;
        repaint();
        if (onCurveChanged) onCurveChanged();
    }
}

void BendCurveCanvas::mouseDrag(const juce::MouseEvent& e) {
    if (draggedIdx < 0 || draggedIdx >= static_cast<int>(points.size()))
        return;

    float nx = 0.0f, semi = 0.0f;
    screenToCurve(e.position, nx, semi, !e.mods.isAltDown());

    if (draggedIdx == 0) {
        nx = 0.0f;
    } else if (draggedIdx == static_cast<int>(points.size()) - 1) {
        nx = 1.0f;
    } else {
        float minX = points[static_cast<size_t>(draggedIdx - 1)].position + 0.025f;
        float maxX = points[static_cast<size_t>(draggedIdx + 1)].position - 0.025f;
        nx = std::clamp(nx, minX, std::max(minX, maxX));
    }

    points[static_cast<size_t>(draggedIdx)].position = nx;
    points[static_cast<size_t>(draggedIdx)].semitones = semi;
    repaint();
    if (onCurveChanged) onCurveChanged();
}

void BendCurveCanvas::mouseUp(const juce::MouseEvent&) {
    if (draggedIdx >= 0) {
        draggedIdx = -1;
        repaint();
        if (onCurveChanged) onCurveChanged();
    }
}

void BendCurveCanvas::mouseDoubleClick(const juce::MouseEvent& e) {
    int hit = findHitPoint(e.position);
    if (hit > 0 && hit < static_cast<int>(points.size()) - 1 && points.size() > 2) {
        points.erase(points.begin() + hit);
        hoveredIdx = -1;
        draggedIdx = -1;
        repaint();
        if (onCurveChanged) onCurveChanged();
    }
}

// ============================================================================
// BendDialogComponent — Full Guitar Pro 8 + VST/MPE Bend Studio Window
// ============================================================================
BendDialogComponent::BendDialogComponent(
    const Track& track,
    const Note& initialNote,
    int selectedNotesCount,
    bool hasVstLoaded,
    std::function<void(const BendEditResult&)> onApplyCallback,
    std::function<void(const Note&, const ArticulationMap&, double)> onPreviewCallback)
    : trackCopy(track),
      workingNote(initialNote),
      selectedCount(std::max(1, selectedNotesCount)),
      vstLoaded(hasVstLoaded),
      onApply(std::move(onApplyCallback)),
      onPreview(std::move(onPreviewCallback)),
      canvas(std::clamp(track.getMidiNoteFor(initialNote.stringIndex, initialNote.fret) + track.articulation.midiOctaveOffset * 12, 0, 127)) {

    setSize(764, 668);

    if (workingNote.bendType == BendType::None) {
        workingNote.bendType = BendType::Bend;
        workingNote.bendSemitones = 2.0f;
        workingNote.bendPoints = Note::makeDefaultBendCurve(BendType::Bend, 2.0f);
    } else if (workingNote.bendPoints.size() < 2) {
        workingNote.bendPoints = Note::makeDefaultBendCurve(workingNote.bendType,
            workingNote.bendSemitones > 0.05f ? workingNote.bendSemitones : 2.0f);
    }
    activeType = workingNote.bendType;
    activePeakSemi = std::max(0.5f, workingNote.computePeakBendSemitones());

    // Header
    titleLabel.setText(i18n::tr("Bend & Pitch Curve Editor", "Bend & Perde Eğrisi Düzenleyici"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(17.0f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(titleLabel);

    noteBadgeLabel.setFont(juce::Font(12.2f, juce::Font::bold));
    noteBadgeLabel.setColour(juce::Label::textColourId, theme::accentAmber);
    noteBadgeLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(noteBadgeLabel);

    // Preset type buttons
    typeRowLabel.setText(i18n::tr("Bend Type:", "Bend Tipi:"), juce::dontSendNotification);
    typeRowLabel.setFont(juce::Font(12.0f, juce::Font::bold));
    typeRowLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(typeRowLabel);

    auto setupTypeBtn = [&](juce::TextButton& b, const juce::String& text, BendType t) {
        b.setButtonText(text);
        b.onClick = [this, t]() { selectPresetType(t); };
        addAndMakeVisible(b);
    };
    setupTypeBtn(typeBendBtn,        i18n::tr("Bend", "Bend"),              BendType::Bend);
    setupTypeBtn(typeBendRelBtn,     i18n::tr("Bend / Rel", "Bend / İniş"), BendType::BendRelease);
    setupTypeBtn(typeBendRelBendBtn, i18n::tr("B / R / B", "B / İ / B"),    BendType::BendReleaseBend);
    setupTypeBtn(typePreBendBtn,     i18n::tr("Pre-Bend", "Ön-Bend"),       BendType::PreBend);
    setupTypeBtn(typePreBendRelBtn,  i18n::tr("Pre / Rel", "Ön / İniş"),    BendType::PreBendRelease);
    setupTypeBtn(typeHoldBtn,        i18n::tr("Hold", "Tut (Hold)"),        BendType::Hold);

    // Quick height pills
    heightRowLabel.setText(i18n::tr("Target Pitch:", "Hedef Perde:"), juce::dontSendNotification);
    heightRowLabel.setFont(juce::Font(12.0f, juce::Font::bold));
    heightRowLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(heightRowLabel);

    heightBtnValues = { 0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f };
    for (float semi : heightBtnValues) {
        auto b = std::make_unique<juce::TextButton>(Note::formatBendStepsLabel(semi));
        b->onClick = [this, semi]() { selectPeakHeight(semi); };
        addAndMakeVisible(*b);
        heightBtns.push_back(std::move(b));
    }

    // Curve canvas
    canvas.setCurve(workingNote.bendPoints, workingNote.bendCurveSmoothness, workingNote.bendVibratoOnPeak);
    canvas.onCurveChanged = [this]() {
        workingNote.bendPoints = canvas.getPoints();
        auto inferred = Note::inferBendTypeFromPoints(workingNote.bendPoints);
        if (inferred != BendType::None) {
            // Preserve explicit Hold if flat high curve
            if (!(activeType == BendType::Hold && inferred == BendType::PreBend))
                activeType = inferred;
        }
        workingNote.bendType = activeType;
        activePeakSemi = std::max(0.25f, workingNote.computePeakBendSemitones());
        workingNote.bendSemitones = activePeakSemi;
        syncUiFromCurve();
    };
    addAndMakeVisible(canvas);

    // Expressive fine-tuning row
    smoothLbl.setText(i18n::tr("Curve Feel:", "Eğri Yumuşaklığı:"), juce::dontSendNotification);
    smoothLbl.setFont(juce::Font(11.8f, juce::Font::bold));
    smoothLbl.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(smoothLbl);

    smoothSlider.setRange(0.0, 1.0, 0.05);
    smoothSlider.setValue(workingNote.bendCurveSmoothness, juce::dontSendNotification);
    smoothSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
    smoothSlider.setTooltip(i18n::tr("0 = linear mechanical ramp, 0.65 = natural finger S-curve, 1.0 = slow bluesy push",
                                     "0 = düz doğrusal ramp, 0.65 = doğal parmak S-eğrisi, 1.0 = yavaş blues itişi"));
    smoothSlider.onValueChange = [this]() {
        workingNote.bendCurveSmoothness = static_cast<float>(smoothSlider.getValue());
        canvas.setSmoothness(workingNote.bendCurveSmoothness);
    };
    addAndMakeVisible(smoothSlider);

    peakVibratoToggle.setButtonText(i18n::tr("Peak Vibrato", "Tepe Vibratosu"));
    peakVibratoToggle.setToggleState(workingNote.bendVibratoOnPeak, juce::dontSendNotification);
    peakVibratoToggle.onClick = [this]() {
        workingNote.bendVibratoOnPeak = peakVibratoToggle.getToggleState();
        canvas.setPeakVibrato(workingNote.bendVibratoOnPeak);
    };
    addAndMakeVisible(peakVibratoToggle);

    snapQuarterToggle.setButtonText(i18n::tr("Snap 1/4 Step", "1/4 Ton Kilidi"));
    snapQuarterToggle.setToggleState(true, juce::dontSendNotification);
    snapQuarterToggle.setTooltip(i18n::tr("Hold Alt while dragging for free microtonal pitch",
                                          "Serbest mikrotonal perde için sürüklerken Alt tuşuna basılı tutun"));
    snapQuarterToggle.onClick = [this]() {
        canvas.setSnapQuarterTone(snapQuarterToggle.getToggleState());
    };
    addAndMakeVisible(snapQuarterToggle);

    previewDurLbl.setText(i18n::tr("Preview:", "Önizleme:"), juce::dontSendNotification);
    previewDurLbl.setFont(juce::Font(11.5f, juce::Font::bold));
    previewDurLbl.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(previewDurLbl);

    previewDurCombo.addItem("0.7s", 7);
    previewDurCombo.addItem("1.3s", 13);
    previewDurCombo.addItem("2.2s", 22);
    previewDurCombo.setSelectedId(13, juce::dontSendNotification);
    addAndMakeVisible(previewDurCombo);

    // VST & MPE Output Panel
    vstSectionHeader.setText(i18n::tr("VST / MPE PITCH BEND ENGINE (APPLIES TO THIS TRACK)",
                                      "VST / MPE PITCH BEND MOTORU (BU KANALA UYGULANIR)"), juce::dontSendNotification);
    vstSectionHeader.setFont(juce::Font(11.2f, juce::Font::bold));
    vstSectionHeader.setColour(juce::Label::textColourId, theme::accentCyan);
    addAndMakeVisible(vstSectionHeader);

    outputModeLbl.setText(i18n::tr("MIDI / MPE Routing:", "MIDI / MPE Yönlendirme:"), juce::dontSendNotification);
    outputModeLbl.setFont(juce::Font(11.8f, juce::Font::bold));
    outputModeLbl.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(outputModeLbl);

    outputModeCombo.addItem(i18n::tr("Standard Pitch Bend (Single MIDI Channel)", "Standart Pitch Bend (Tek MIDI Kanalı)"), 1);
    outputModeCombo.addItem(i18n::tr("Per-String MIDI Guitar (Ch 1-6 — Kontakt Omni / Evolution)", "Tel Bazlı MIDI Guitar (Ch 1-6 — Kontakt Omni / Evolution)"), 2);
    outputModeCombo.addItem(i18n::tr("MPE Polyphonic Expression (Master Ch 1 + Member Ch 2-16 + MCM)", "MPE Polifonik İfade (Master Ch 1 + Üye Ch 2-16 + MCM)"), 3);
    int initMode = trackCopy.articulation.mpeMode ? 3 : (trackCopy.articulation.midiGuitarModePerString ? 2 : 1);
    outputModeCombo.setSelectedId(initMode, juce::dontSendNotification);
    outputModeCombo.onChange = [this]() {
        initialArtModified = true;
        int mode = outputModeCombo.getSelectedId();
        trackCopy.articulation.mpeMode = (mode == 3);
        trackCopy.articulation.midiGuitarModePerString = (mode == 2);
        updateVstRangeWarning();
    };
    addAndMakeVisible(outputModeCombo);

    pbRangeLbl.setText(i18n::tr("VST Bend Range:", "VST Bend Aralığı:"), juce::dontSendNotification);
    pbRangeLbl.setFont(juce::Font(11.8f, juce::Font::bold));
    pbRangeLbl.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(pbRangeLbl);

    pbRangeCombo.addItem(i18n::tr("+/- 2 semitones (Kontakt / Shreddage / Ample Default)", "+/- 2 yarım ton (Kontakt / Shreddage / Ample Varsayılan)"), 2);
    pbRangeCombo.addItem(i18n::tr("+/- 4 semitones (Extended Rock / Metal)", "+/- 4 yarım ton (Genişletilmiş Rock / Metal)"), 4);
    pbRangeCombo.addItem(i18n::tr("+/- 12 semitones (1 Octave / Guitar VST Wide)", "+/- 12 yarım ton (1 Oktav / Geniş Gitar VST)"), 12);
    pbRangeCombo.addItem(i18n::tr("+/- 24 semitones (2 Octaves)", "+/- 24 yarım ton (2 Oktav)"), 24);
    pbRangeCombo.addItem(i18n::tr("+/- 48 semitones (MPE Standard)", "+/- 48 yarım ton (MPE Standart)"), 48);
    int curR = trackCopy.articulation.pitchBendRangeSemitones;
    int selR = (curR == 2 || curR == 4 || curR == 12 || curR == 24 || curR == 48) ? curR : 2;
    if (curR != selR) {
        pbRangeCombo.addItem("+/- " + juce::String(curR) + " semitones (Custom)", curR);
        selR = curR;
    }
    pbRangeCombo.setSelectedId(selR, juce::dontSendNotification);
    pbRangeCombo.onChange = [this]() {
        initialArtModified = true;
        trackCopy.articulation.pitchBendRangeSemitones = std::clamp(pbRangeCombo.getSelectedId(), 1, 48);
        updateVstRangeWarning();
    };
    addAndMakeVisible(pbRangeCombo);

    sendRpnToggle.setButtonText(i18n::tr("Auto-send MIDI RPN 0,0", "Otomatik RPN 0,0 Gönder"));
    sendRpnToggle.setToggleState(trackCopy.articulation.sendPitchBendRangeRpn, juce::dontSendNotification);
    sendRpnToggle.onClick = [this]() {
        initialArtModified = true;
        trackCopy.articulation.sendPitchBendRangeRpn = sendRpnToggle.getToggleState();
    };
    addAndMakeVisible(sendRpnToggle);

    vstHintLabel.setFont(juce::Font(11.0f));
    vstHintLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    vstHintLabel.setJustificationType(juce::Justification::topLeft);
    vstHintLabel.setMinimumHorizontalScale(1.0f);
    addAndMakeVisible(vstHintLabel);

    // Footer buttons
    previewBtn.setButtonText(i18n::tr("Listen / Preview (VST)", "Dinle / Önizle (VST)"));
    previewBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue);
    previewBtn.onClick = [this]() {
        double durSec = static_cast<double>(previewDurCombo.getSelectedId()) * 0.1;
        canvas.startPreviewSweep(durSec);
        if (onPreview)
            onPreview(buildPreviewNote(), buildPreviewArticulation(), durSec);
    };
    addAndMakeVisible(previewBtn);

    removeBtn.setButtonText(i18n::tr("Remove Bend", "Bendi Kaldır"));
    removeBtn.setColour(juce::TextButton::buttonColourId, theme::accentRed.darker(0.35f));
    removeBtn.onClick = [this]() {
        BendEditResult res;
        res.removed = true;
        res.bendType = BendType::None;
        res.bendSemitones = 0.0f;
        res.articulationChanged = initialArtModified;
        res.mpeMode = trackCopy.articulation.mpeMode;
        res.midiGuitarModePerString = trackCopy.articulation.midiGuitarModePerString;
        res.pitchBendRangeSemitones = trackCopy.articulation.pitchBendRangeSemitones;
        res.sendPitchBendRangeRpn = trackCopy.articulation.sendPitchBendRangeRpn;
        if (onApply) onApply(res);
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };
    addAndMakeVisible(removeBtn);

    applyBtn.setButtonText(selectedCount > 1
        ? (i18n::tr("Apply to ", "Uygula (") + juce::String(selectedCount) + i18n::tr(" Notes", " Nota)"))
        : i18n::tr("Apply Bend", "Bendi Uygula"));
    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.28f));
    applyBtn.onClick = [this]() {
        BendEditResult res;
        res.removed = false;
        res.bendPoints = canvas.getPoints();
        res.bendType = activeType;
        res.bendSemitones = std::max(0.25f, buildPreviewNote().computePeakBendSemitones());
        res.bendCurveSmoothness = static_cast<float>(smoothSlider.getValue());
        res.bendVibratoOnPeak = peakVibratoToggle.getToggleState();
        res.articulationChanged = initialArtModified;
        res.mpeMode = trackCopy.articulation.mpeMode;
        res.midiGuitarModePerString = trackCopy.articulation.midiGuitarModePerString;
        res.pitchBendRangeSemitones = trackCopy.articulation.pitchBendRangeSemitones;
        res.sendPitchBendRangeRpn = trackCopy.articulation.sendPitchBendRangeRpn;
        if (onApply) onApply(res);
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };
    addAndMakeVisible(applyBtn);

    cancelBtn.setButtonText(i18n::tr("Cancel", "İptal"));
    cancelBtn.onClick = [this]() {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(0);
    };
    addAndMakeVisible(cancelBtn);

    syncUiFromCurve();
    updateVstRangeWarning();
}

void BendDialogComponent::selectPresetType(BendType type) {
    activeType = type;
    workingNote.bendType = type;
    workingNote.bendSemitones = activePeakSemi;
    workingNote.bendPoints = Note::makeDefaultBendCurve(type, activePeakSemi);
    canvas.setCurve(workingNote.bendPoints, workingNote.bendCurveSmoothness, workingNote.bendVibratoOnPeak);
    syncUiFromCurve();
}

void BendDialogComponent::selectPeakHeight(float semitones) {
    float oldPeak = std::max(0.25f, workingNote.computePeakBendSemitones());
    activePeakSemi = std::clamp(semitones, 0.5f, kMaxBendSemitones);
    workingNote.bendSemitones = activePeakSemi;

    auto pts = canvas.getPoints();
    bool hasCustomShape = (pts.size() >= 2);
    if (hasCustomShape) {
        float scale = activePeakSemi / oldPeak;
        for (auto& p : pts)
            p.semitones = std::clamp(std::round(p.semitones * scale * 4.0f) * 0.25f, 0.0f, kMaxBendSemitones);
        workingNote.bendPoints = pts;
    } else {
        workingNote.bendPoints = Note::makeDefaultBendCurve(activeType, activePeakSemi);
    }
    canvas.setCurve(workingNote.bendPoints, workingNote.bendCurveSmoothness, workingNote.bendVibratoOnPeak);
    syncUiFromCurve();
}

void BendDialogComponent::syncUiFromCurve() {
    auto stylePill = [](juce::TextButton& b, bool active, juce::Colour activeCol) {
        b.setColour(juce::TextButton::buttonColourId, active ? activeCol : theme::bgElevated);
        b.setColour(juce::TextButton::textColourOffId, active ? juce::Colours::white : theme::textPrimary);
    };

    const auto redPill = juce::Colour(0xffdc2626);
    stylePill(typeBendBtn,        activeType == BendType::Bend,            redPill);
    stylePill(typeBendRelBtn,     activeType == BendType::BendRelease,     redPill);
    stylePill(typeBendRelBendBtn, activeType == BendType::BendReleaseBend, redPill);
    stylePill(typePreBendBtn,     activeType == BendType::PreBend,         redPill);
    stylePill(typePreBendRelBtn,  activeType == BendType::PreBendRelease,  redPill);
    stylePill(typeHoldBtn,        activeType == BendType::Hold,            redPill);

    for (size_t i = 0; i < heightBtns.size(); ++i) {
        bool match = std::abs(activePeakSemi - heightBtnValues[i]) < 0.15f;
        stylePill(*heightBtns[i], match, theme::accentAmber.darker(0.22f));
    }

    int baseMidi = std::clamp(trackCopy.getMidiNoteFor(workingNote.stringIndex, workingNote.fret)
                              + trackCopy.articulation.midiOctaveOffset * 12, 0, 127);
    int targetMidi = std::clamp(baseMidi + static_cast<int>(std::round(activePeakSemi)), 0, 127);
    juce::String badge = i18n::tr("String ", "Tel ") + juce::String(workingNote.stringIndex + 1)
                       + i18n::tr(" Fret ", " Perde ") + juce::String(workingNote.fret)
                       + " (" + midiNoteToName(baseMidi) + ")  ->  "
                       + midiNoteToName(targetMidi) + "  [" + Note::formatBendStepsLabel(activePeakSemi)
                       + " / +" + juce::String(activePeakSemi, 2) + " st]";
    noteBadgeLabel.setText(badge, juce::dontSendNotification);
    updateVstRangeWarning();
}

void BendDialogComponent::updateVstRangeWarning() {
    int range = std::clamp(trackCopy.articulation.pitchBendRangeSemitones, 1, 48);
    if (activePeakSemi > static_cast<float>(range) + 0.05f) {
        vstHintLabel.setColour(juce::Label::textColourId, juce::Colour(0xfffbbf24));
        vstHintLabel.setText(
            i18n::tr("Warning: Target bend (+", "Uyarı: Hedef bend (+")
            + juce::String(activePeakSemi, 1)
            + i18n::tr(" st) exceeds VST Bend Range (+/-", " st) VST Bend Aralığını (+/-")
            + juce::String(range)
            + i18n::tr(" st)! Increase range above & in your VST so the full bend is heard.",
                       " st) aşıyor! Tam bendi duymak için buradan ve VST içinden aralığı artırın."),
            juce::dontSendNotification);
        return;
    }

    vstHintLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    if (!vstLoaded) {
        vstHintLabel.setText(
            i18n::tr("No VST instrument loaded on this track yet. Load Kontakt / Shreddage / Ample / MPE VST to audition live.",
                     "Bu kanalda henüz VST enstrüman yüklü değil. Canlı dinlemek için sağ panelden Kontakt / Shreddage / Ample / MPE VST yükleyin."),
            juce::dontSendNotification);
    } else if (trackCopy.articulation.mpeMode) {
        vstHintLabel.setText(
            i18n::tr("MPE Active: Sends MCM (RPN 0,6) + isolated per-note Ch 2-16 pitch bend, CC#74 & pressure — chords stay in tune while bending!",
                     "MPE Aktif: MCM (RPN 0,6) + nota başına izole Ch 2-16 pitch bend, CC#74 ve basınç gönderir — bend yaparken diğer teller kaymaz!"),
            juce::dontSendNotification);
    } else if (trackCopy.articulation.midiGuitarModePerString) {
        vstHintLabel.setText(
            i18n::tr("MIDI Guitar Mode: Strings 1-6 route to Ch 1-6 separately. Set Kontakt to Omni & Evolution to MIDI Guitar Mode for polyphonic bends.",
                     "MIDI Guitar Modu: 1-6. teller Ch 1-6'ya ayrı gider. Polifonik bend için Kontakt'ı Omni ve Evolution'ı MIDI Guitar Mode yapın."),
            juce::dontSendNotification);
    } else {
        vstHintLabel.setText(
            i18n::tr("Match your VST's Pitch Bend Range to +/-", "VST'nizin Pitch Bend aralığını +/-")
            + juce::String(range)
            + i18n::tr(" st (RPN 0,0 is sent automatically). Switch to MPE or Per-String for polyphonic unison bends.",
                       " st yapın (RPN 0,0 otomatik gönderilir). Akor içinde tek tel bend için MPE veya Tel Bazlı modu seçin."),
            juce::dontSendNotification);
    }
}

Note BendDialogComponent::buildPreviewNote() const {
    Note n = workingNote;
    n.bendType = activeType;
    n.bendPoints = canvas.getPoints();
    n.bendCurveSmoothness = static_cast<float>(smoothSlider.getValue());
    n.bendVibratoOnPeak = peakVibratoToggle.getToggleState();
    n.bendSemitones = std::max(0.25f, n.computePeakBendSemitones());
    return n;
}

ArticulationMap BendDialogComponent::buildPreviewArticulation() const {
    return trackCopy.articulation;
}

void BendDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
    auto card = getLocalBounds().reduced(10).toFloat();
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(card, 8.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(card, 8.0f, 1.0f);

    // Subtle framed box around VST/MPE panel (exact rect computed in resized())
    if (!vstBoxBounds.isEmpty()) {
        g.setColour(theme::bgDarkest.withAlpha(0.70f));
        g.fillRoundedRectangle(vstBoxBounds, 6.0f);
        g.setColour(theme::accentCyan.withAlpha(0.28f));
        g.drawRoundedRectangle(vstBoxBounds, 6.0f, 1.0f);
    }
}

void BendDialogComponent::resized() {
    auto r = getLocalBounds().reduced(22, 18);

    // Header
    auto hdr = r.removeFromTop(26);
    titleLabel.setBounds(hdr.removeFromLeft(300));
    noteBadgeLabel.setBounds(hdr);
    r.removeFromTop(10);

    // Row 1: Bend Type pills
    {
        auto row = r.removeFromTop(26);
        typeRowLabel.setBounds(row.removeFromLeft(96));
        int gap = 5;
        int w = (row.getWidth() - gap * 5) / 6;
        typeBendBtn.setBounds(row.removeFromLeft(w));        row.removeFromLeft(gap);
        typeBendRelBtn.setBounds(row.removeFromLeft(w));     row.removeFromLeft(gap);
        typeBendRelBendBtn.setBounds(row.removeFromLeft(w)); row.removeFromLeft(gap);
        typePreBendBtn.setBounds(row.removeFromLeft(w));     row.removeFromLeft(gap);
        typePreBendRelBtn.setBounds(row.removeFromLeft(w));  row.removeFromLeft(gap);
        typeHoldBtn.setBounds(row);
        r.removeFromTop(7);
    }

    // Row 2: Quick Pitch Height pills
    {
        auto row = r.removeFromTop(24);
        heightRowLabel.setBounds(row.removeFromLeft(96));
        int n = static_cast<int>(heightBtns.size());
        int gap = 4;
        int w = (row.getWidth() - gap * (n - 1)) / std::max(1, n);
        for (int i = 0; i < n; ++i) {
            heightBtns[static_cast<size_t>(i)]->setBounds(i == n - 1 ? row : row.removeFromLeft(w));
            if (i < n - 1) row.removeFromLeft(gap);
        }
        r.removeFromTop(10);
    }

    // Footer buttons (bottom-up layout so canvas smoothly claims middle space)
    auto footer = r.removeFromBottom(32);
    cancelBtn.setBounds(footer.removeFromRight(84));  footer.removeFromRight(8);
    applyBtn.setBounds(footer.removeFromRight(148));  footer.removeFromRight(8);
    removeBtn.setBounds(footer.removeFromRight(116)); footer.removeFromRight(12);
    previewBtn.setBounds(footer.removeFromLeft(184));
    r.removeFromBottom(12);

    // VST / MPE Engine card (126px high so 2-line hints never clip!)
    auto vstArea = r.removeFromBottom(126);
    vstBoxBounds = vstArea.toFloat();
    auto vstPanel = vstArea.reduced(10, 8);
    vstSectionHeader.setBounds(vstPanel.removeFromTop(18));
    vstPanel.removeFromTop(4);
    {
        auto row1 = vstPanel.removeFromTop(24);
        outputModeLbl.setBounds(row1.removeFromLeft(142));
        outputModeCombo.setBounds(row1);
    }
    vstPanel.removeFromTop(5);
    {
        auto row2 = vstPanel.removeFromTop(24);
        pbRangeLbl.setBounds(row2.removeFromLeft(142));
        sendRpnToggle.setBounds(row2.removeFromRight(182));
        row2.removeFromRight(8);
        pbRangeCombo.setBounds(row2);
    }
    vstPanel.removeFromTop(4);
    vstHintLabel.setBounds(vstPanel);
    r.removeFromBottom(10);

    // Expressive fine-tuning row
    auto tuneRow = r.removeFromBottom(26);
    smoothLbl.setBounds(tuneRow.removeFromLeft(116));
    smoothSlider.setBounds(tuneRow.removeFromLeft(166));
    tuneRow.removeFromLeft(8);
    peakVibratoToggle.setBounds(tuneRow.removeFromLeft(126));
    tuneRow.removeFromLeft(6);
    snapQuarterToggle.setBounds(tuneRow.removeFromLeft(120));
    tuneRow.removeFromLeft(8);
    previewDurLbl.setBounds(tuneRow.removeFromLeft(62));
    previewDurCombo.setBounds(tuneRow);
    r.removeFromBottom(10);

    // Interactive Bend Curve Canvas takes all remaining hero space!
    canvas.setBounds(r);
}

} // namespace notate
