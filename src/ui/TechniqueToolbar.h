#pragma once

#include "../model/TabModel.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace notate {

enum class ToolbarIcon {
    WholeNote,
    HalfNote,
    QuarterNote,
    EighthNote,
    SixteenthNote,
    ThirtySecondNote,
    Dotted,
    Triplet,
    Rest,
    Bend,
    HammerPull,
    Slide,
    PalmMute,
    DeadNote,
    Vibrato,
    Harmonic,
    LetRing,
    GhostNote,
    Tie,
    Downstrum,
    Upstrum,
    ChordDiagram,
    Swing,
    VelocityLane,
    InsertBeat,
    DeleteBeat,
    AppendBar
};

class ScoreIconButton : public juce::Button {
public:
    ScoreIconButton(const juce::String& name, ToolbarIcon iconType, juce::Colour accentCol = theme::accentBlue);

    void setAccentColour(juce::Colour col) { accent = col; repaint(); }
    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

private:
    void drawNotehead(juce::Graphics& g, float cx, float cy, float rx, float ry, bool filled, juce::Colour col) const;
    void drawNoteWithFlags(juce::Graphics& g, juce::Rectangle<float> area, bool filled, bool hasStem, int flagCount, juce::Colour col) const;
    void drawIcon(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour fg, bool active) const;

    ToolbarIcon icon;
    juce::Colour accent;
};

class TechniqueToolbar : public juce::Component {
public:
    TechniqueToolbar();
    ~TechniqueToolbar() override = default;

    void syncFromBeat(const Beat* beat, const Note* note, bool measureHasSwing = false);
    void setVelocityLaneVisible(bool visible);
    void applyLanguage();

    std::function<void(Duration)> onDurationSelected;
    std::function<void()> onToggleDot;
    std::function<void()> onToggleTriplet;
    std::function<void()> onToggleRest;
    std::function<void(const juce::String&)> onToggleTechnique;
    std::function<void()> onOpenBendDialog;
    std::function<void()> onToggleDownstrum;
    std::function<void()> onToggleUpstrum;
    std::function<void(int strumDivisor)> onStrumDurationSelected;
    std::function<void()> onOpenChordDialog;
    std::function<void()> onOpenSwingDialog;
    std::function<void()> onToggleVelocityLane;
    std::function<void(Dynamic)> onDynamicSelected;
    std::function<void()> onInsertBeat;
    std::function<void()> onDeleteBeat;
    std::function<void()> onAppendMeasure;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    ScoreIconButton dur1Btn   { "Whole",  ToolbarIcon::WholeNote };
    ScoreIconButton dur2Btn   { "Half",   ToolbarIcon::HalfNote };
    ScoreIconButton dur4Btn   { "Quarter",ToolbarIcon::QuarterNote };
    ScoreIconButton dur8Btn   { "Eighth", ToolbarIcon::EighthNote };
    ScoreIconButton dur16Btn  { "16th",   ToolbarIcon::SixteenthNote };
    ScoreIconButton dur32Btn  { "32nd",   ToolbarIcon::ThirtySecondNote };
    ScoreIconButton dotBtn    { "Dot",    ToolbarIcon::Dotted,   theme::accentCyan };
    ScoreIconButton tripBtn   { "Trip",   ToolbarIcon::Triplet,  theme::accentCyan };
    ScoreIconButton restBtn   { "Rest",   ToolbarIcon::Rest,     theme::accentCyan };

    ScoreIconButton bendBtn   { "Bend",   ToolbarIcon::Bend,       theme::accentAmber };
    ScoreIconButton hopoBtn   { "H/P",    ToolbarIcon::HammerPull, theme::accentBlue };
    ScoreIconButton slideBtn  { "Slide",  ToolbarIcon::Slide,      theme::accentBlue };
    ScoreIconButton pmBtn     { "P.M.",   ToolbarIcon::PalmMute,   theme::accentAmber };
    ScoreIconButton deadBtn   { "Dead",   ToolbarIcon::DeadNote,   theme::accentRed };
    ScoreIconButton vibBtn    { "Vib",    ToolbarIcon::Vibrato,    theme::accentCyan };
    ScoreIconButton harmBtn   { "Harm",   ToolbarIcon::Harmonic,   theme::accentCyan };
    ScoreIconButton letRingBtn{ "LR",     ToolbarIcon::LetRing,    theme::accentGreen };
    ScoreIconButton ghostBtn  { "Ghost",  ToolbarIcon::GhostNote,  theme::accentBlue };
    ScoreIconButton tieBtn    { "Tie",    ToolbarIcon::Tie,        theme::accentBlue };

    ScoreIconButton downstrumBtn { "Downstrum", ToolbarIcon::Downstrum, theme::accentCyan };
    ScoreIconButton upstrumBtn   { "Upstrum",   ToolbarIcon::Upstrum,   theme::accentAmber };
    juce::ComboBox strumSpeedCombo;
    ScoreIconButton chordBtn     { "Chord",     ToolbarIcon::ChordDiagram, theme::accentBlue };
    ScoreIconButton swingBtn     { "Swing",     ToolbarIcon::Swing,        theme::accentAmber };

    juce::ComboBox dynamicCombo;
    ScoreIconButton velLaneBtn { "VelLane", ToolbarIcon::VelocityLane, theme::accentCyan };
    ScoreIconButton insBeatBtn { "+Beat", ToolbarIcon::InsertBeat, theme::accentGreen };
    ScoreIconButton delBeatBtn { "-Beat", ToolbarIcon::DeleteBeat, theme::accentRed };
    ScoreIconButton addBarBtn  { "+Bar",  ToolbarIcon::AppendBar,  theme::accentGreen };

    std::vector<float> dividerXs;
};

} // namespace notate
