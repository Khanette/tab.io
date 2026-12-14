#pragma once

#include "../model/TabModel.h"
#include "../model/DrumMap.h"
#include "../model/ScaleLibrary.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace notate {

class FretboardComponent : public juce::Component {
public:
    FretboardComponent();
    ~FretboardComponent() override = default;

    void setTrackAndBeat(const Track* trackPtr, const Beat* activeBeatPtr, int selectedString, bool forceRepaint = true);
    void setScaleSelection(int rootPc, int scaleIndex, bool enableOverlay, const juce::String& detectionNote = {});
    void applyLanguage();

    bool isScaleEnabled() const { return scaleEnabled; }
    int getScaleRootPc() const { return scaleRootPc; }
    int getScaleIndex() const { return scaleIndex; }
    juce::Component* getFindScaleButtonComponent() { return &findScaleBtn; }

    std::function<void(int stringIdx, int fret)> onFretClicked;
    std::function<void(int preferredLane, int gmMidiNote)> onDrumPadClicked;
    std::function<void()> onFindScaleRequested;
    std::function<void(int rootPc, int scaleIndex, bool enabled)> onScaleChanged;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

private:
    struct ScaleDropdownButton : public juce::TextButton {
        bool highlighted = false;
        void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override {
            auto r = getLocalBounds().toFloat().reduced(0.5f);
            auto bg = theme::bgElevated;
            if (shouldDrawButtonAsDown) bg = bg.brighter(0.14f);
            else if (shouldDrawButtonAsHighlighted) bg = bg.brighter(0.08f);

            g.setColour(bg);
            g.fillRoundedRectangle(r, 4.5f);
            g.setColour(highlighted ? theme::accentBlue.withAlpha(0.85f) : theme::borderSubtle);
            g.drawRoundedRectangle(r, 4.5f, 1.0f);

            // Dropdown chevron on right
            float cx = r.getRight() - 12.0f;
            float cy = r.getCentreY();
            juce::Path arrow;
            arrow.addTriangle(cx - 3.6f, cy - 2.0f, cx + 3.6f, cy - 2.0f, cx, cy + 2.8f);
            g.setColour(highlighted ? theme::accentCyan : theme::textSecondary);
            g.fillPath(arrow);

            auto textRect = getLocalBounds().withTrimmedLeft(8).withTrimmedRight(22);
            g.setColour(highlighted ? theme::textPrimary : theme::textSecondary);
            g.setFont(juce::Font(13.2f, highlighted ? juce::Font::bold : juce::Font::plain));
            g.drawFittedText(getButtonText(), textRect, juce::Justification::centredLeft, 1);
        }
    };

    struct DrumPadHit {
        juce::Rectangle<float> bounds;
        const DrumPieceInfo* piece = nullptr;
    };

    static constexpr float kScaleBarHeight = 30.0f;

    float getFretX(int fret, float nutX, float boardW, int totalFrets) const;
    void rebuildDrumPadLayout();
    void paintDrumMap(juce::Graphics& g);
    void updateScaleDropdownLabels();
    void showKeyPopupMenu();
    void showScalePopupMenu();
    void updateScaleBarVisibility();
    void updateScaleInfoText(const juce::String& overrideText = {});

    const Track* track = nullptr;
    const Beat* activeBeat = nullptr;
    int activeString = 0;

    // Guitar Pro-style Scale Overlay state & top control bar
    bool scaleEnabled = false;
    int scaleRootPc = 4;    // Default E
    int scaleIndex = 2;     // Default Minor Pentatonic
    bool showIntervals = false;

    juce::TextButton scaleToggleBtn;
    ScaleDropdownButton keyDropBtn;
    ScaleDropdownButton scaleDropBtn;
    juce::TextButton labelModeBtn;
    juce::TextButton findScaleBtn;
    juce::Label scaleInfoLabel;

    std::vector<DrumPadHit> drumPads;
    int hoveredDrumMidi = -1;
};

} // namespace notate
