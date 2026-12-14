#pragma once

#include "../model/TabModel.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace notate {

struct BendEditResult {
    bool removed = false;
    BendType bendType = BendType::None;
    float bendSemitones = 0.0f;
    std::vector<BendPoint> bendPoints;
    float bendCurveSmoothness = 0.65f;
    bool bendVibratoOnPeak = false;

    // Track VST / MPE pitch-bend settings (synced back to Track::articulation on Apply)
    bool articulationChanged = false;
    bool mpeMode = false;
    bool midiGuitarModePerString = false;
    int pitchBendRangeSemitones = 2;
    bool sendPitchBendRangeRpn = true;
};

class BendCurveCanvas : public juce::Component,
                        private juce::Timer {
public:
    BendCurveCanvas(int baseMidiNote);

    void setCurve(const std::vector<BendPoint>& pts, float smoothness, bool peakVibrato);
    const std::vector<BendPoint>& getPoints() const { return points; }
    void setSmoothness(float s) { smoothness = std::clamp(s, 0.0f, 1.0f); repaint(); }
    void setPeakVibrato(bool v) { peakVibrato = v; repaint(); }
    void setSnapQuarterTone(bool s) { snapQuarter = s; }
    void setBaseMidiNote(int midi) { baseMidiNote = midi; repaint(); }

    void startPreviewSweep(double durationSec);

    std::function<void()> onCurveChanged;

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::Rectangle<float> getPlotArea() const;
    juce::Point<float> curveToScreen(float normX, float semitones) const;
    void screenToCurve(juce::Point<float> pt, float& outNormX, float& outSemitones, bool allowSnap) const;
    int findHitPoint(juce::Point<float> pt, float radiusPx = 11.0f) const;
    void normalizeEndpoints();

    int baseMidiNote = 60;
    std::vector<BendPoint> points;
    float smoothness = 0.65f;
    bool peakVibrato = false;
    bool snapQuarter = true;

    int hoveredIdx = -1;
    int draggedIdx = -1;

    bool previewActive = false;
    double previewStartMs = 0.0;
    double previewDurationMs = 1200.0;
    float previewNormPos = 0.0f;
};

class BendDialogComponent : public juce::Component {
public:
    BendDialogComponent(const Track& track,
                        const Note& initialNote,
                        int selectedNotesCount,
                        bool hasVstLoaded,
                        std::function<void(const BendEditResult&)> onApplyCallback,
                        std::function<void(const Note& previewNote, const ArticulationMap& previewArt, double durSec)> onPreviewCallback);
    ~BendDialogComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void selectPresetType(BendType type);
    void selectPeakHeight(float semitones);
    void syncUiFromCurve();
    void updateVstRangeWarning();
    Note buildPreviewNote() const;
    ArticulationMap buildPreviewArticulation() const;

    Track trackCopy;
    Note workingNote;
    int selectedCount = 1;
    bool vstLoaded = false;

    std::function<void(const BendEditResult&)> onApply;
    std::function<void(const Note&, const ArticulationMap&, double)> onPreview;

    BendType activeType = BendType::Bend;
    float activePeakSemi = 2.0f;
    bool initialArtModified = false;

    juce::Label titleLabel;
    juce::Label noteBadgeLabel;

    // Bend type preset pills
    juce::Label typeRowLabel;
    juce::TextButton typeBendBtn;
    juce::TextButton typeBendRelBtn;
    juce::TextButton typeBendRelBendBtn;
    juce::TextButton typePreBendBtn;
    juce::TextButton typePreBendRelBtn;
    juce::TextButton typeHoldBtn;

    // Quick height pills
    juce::Label heightRowLabel;
    std::vector<std::unique_ptr<juce::TextButton>> heightBtns;
    std::vector<float> heightBtnValues;

    // Interactive curve editor
    BendCurveCanvas canvas;
    juce::Label canvasHelpLabel;

    // Fine-tuning row
    juce::Label smoothLbl;
    juce::Slider smoothSlider;
    juce::ToggleButton peakVibratoToggle;
    juce::ToggleButton snapQuarterToggle;
    juce::Label previewDurLbl;
    juce::ComboBox previewDurCombo;

    // VST & MPE output settings panel
    juce::Label vstSectionHeader;
    juce::Label outputModeLbl;
    juce::ComboBox outputModeCombo;
    juce::Label pbRangeLbl;
    juce::ComboBox pbRangeCombo;
    juce::ToggleButton sendRpnToggle;
    juce::Label vstHintLabel;

    // Footer buttons
    juce::TextButton previewBtn;
    juce::TextButton removeBtn;
    juce::TextButton applyBtn;
    juce::TextButton cancelBtn;

    juce::Rectangle<float> vstBoxBounds;
};

} // namespace notate
