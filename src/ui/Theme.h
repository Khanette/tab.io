#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace notate {

// Guitar Pro 8-inspired Studio Slate & Cobalt Blue Theme
namespace theme {
    inline const juce::Colour bgDarkest      { 0xff111319 }; // Deep LCD / input wells (#0E0F13..#12141A)
    inline const juce::Colour bgPanel        { 0xff262933 }; // Top bars, toolbars, side inspector (#242831..#2A2A34)
    inline const juce::Colour bgElevated     { 0xff3b4050 }; // Buttons, combos, elevated strips (#3B4050)
    inline const juce::Colour bgHover        { 0xff4d556c }; // Hover & selected list rows (#505771)
    inline const juce::Colour borderSubtle   { 0xff454856 }; // Crisp slate borders & dividers (#474550..#4B4B57)
    inline const juce::Colour canvasBackdrop { 0xff444652 }; // Medium-slate backdrop behind sheet paper (#444652)

    inline const juce::Colour textPrimary    { 0xffedf0f6 }; // Crisp studio off-white
    inline const juce::Colour textSecondary  { 0xff9fa8bc }; // Cool muted slate labels

    inline const juce::Colour accentBlue     { 0xff5992ff }; // Signature GP8 cobalt blue (#5992FF / #5C8DEA)
    inline const juce::Colour accentCyan     { 0xff75b8ff }; // Harmonized studio sky blue
    inline const juce::Colour accentGreen    { 0xff34c77b }; // Studio status green (LCD dot / active VST)
    inline const juce::Colour accentAmber    { 0xfff2a93b }; // GP8 warm amber (Voice 1 / open string / highlights)
    inline const juce::Colour accentRed      { 0xffe05252 }; // Balanced studio red

    inline const juce::Colour cursorFill     { 0xfff3e2a2 }; // GP8 warm cream-amber score cursor fill (#F1E6B9)
    inline const juce::Colour cursorBorder   { 0xffc88a24 }; // Crisp gold cursor border

    inline const juce::Colour sheetPaper     { 0xfff7f7f8 }; // Bright clean GP8 sheet paper (#F5F5F5..#F8F8FA)
    inline const juce::Colour sheetInk       { 0xff1c1f26 }; // Crisp dark notation ink
    inline const juce::Colour sheetStaffLine { 0xff89909e }; // Subtle neutral staff lines
    inline const juce::Colour sheetMeasureBg { 0xffeceff4 };
}

class NotateLookAndFeel : public juce::LookAndFeel_V4 {
public:
    NotateLookAndFeel() {
        setColour(juce::ResizableWindow::backgroundColourId, theme::bgPanel);
        setColour(juce::DocumentWindow::backgroundColourId, theme::bgPanel);
        setColour(juce::TextButton::buttonColourId, theme::bgElevated);
        setColour(juce::TextButton::buttonOnColourId, theme::accentBlue);
        setColour(juce::TextButton::textColourOffId, theme::textPrimary);
        setColour(juce::TextButton::textColourOnId, juce::Colours::white);
        setColour(juce::ComboBox::backgroundColourId, theme::bgElevated);
        setColour(juce::ComboBox::textColourId, theme::textPrimary);
        setColour(juce::ComboBox::outlineColourId, theme::borderSubtle);
        setColour(juce::ComboBox::arrowColourId, theme::textSecondary);
        setColour(juce::PopupMenu::backgroundColourId, theme::bgPanel);
        setColour(juce::PopupMenu::textColourId, theme::textPrimary);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, theme::accentBlue);
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextEditor::backgroundColourId, theme::bgDarkest);
        setColour(juce::TextEditor::textColourId, theme::textPrimary);
        setColour(juce::TextEditor::outlineColourId, theme::borderSubtle);
        setColour(juce::TextEditor::focusedOutlineColourId, theme::accentBlue);
        setColour(juce::Label::textColourId, theme::textPrimary);
        setColour(juce::ListBox::backgroundColourId, theme::bgDarkest.brighter(0.06f));
        setColour(juce::ListBox::outlineColourId, theme::borderSubtle);
        setColour(juce::ScrollBar::thumbColourId, theme::bgHover);
        setColour(juce::Slider::thumbColourId, theme::accentBlue);
        setColour(juce::Slider::trackColourId, theme::accentBlue.withAlpha(0.85f));
        setColour(juce::Slider::backgroundColourId, theme::bgDarkest);
        setColour(juce::Slider::textBoxBackgroundColourId, theme::bgDarkest);
        setColour(juce::Slider::textBoxTextColourId, theme::textPrimary);
        setColour(juce::Slider::textBoxOutlineColourId, theme::borderSubtle);
        setColour(juce::ToggleButton::textColourId, theme::textPrimary);
        setColour(juce::ToggleButton::tickColourId, theme::accentBlue);
        setColour(juce::ToggleButton::tickDisabledColourId, theme::textSecondary);
    }

    void drawMenuBarBackground(juce::Graphics& g, int width, int height,
                               bool, juce::MenuBarComponent&) override {
        g.fillAll(theme::bgPanel.darker(0.10f));
        g.setColour(theme::borderSubtle.withAlpha(0.7f));
        g.drawLine(0.0f, static_cast<float>(height - 1), static_cast<float>(width), static_cast<float>(height - 1), 1.0f);
    }

    void drawMenuBarItem(juce::Graphics& g, int width, int height, int,
                         const juce::String& itemText, bool isMouseOverItem,
                         bool isMenuOpen, bool, juce::MenuBarComponent&) override {
        if (isMenuOpen || isMouseOverItem) {
            g.setColour(isMenuOpen ? theme::accentBlue : theme::bgHover);
            g.fillRoundedRectangle(2.0f, 2.0f, static_cast<float>(width - 4), static_cast<float>(height - 4), 4.0f);
        }
        g.setColour((isMenuOpen || isMouseOverItem) ? juce::Colours::white : theme::textPrimary);
        g.setFont(juce::Font(14.5f, juce::Font::plain));
        g.drawFittedText(itemText, 0, 0, width, height, juce::Justification::centred, 1);
    }

    juce::Font getMenuBarFont(juce::MenuBarComponent&, int, const juce::String&) override {
        return juce::Font(14.5f, juce::Font::plain);
    }

    juce::Font getPopupMenuFont() override {
        return juce::Font(14.0f, juce::Font::plain);
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override {
        return juce::Font(13.5f, juce::Font::plain);
    }

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override {
        return juce::Font(std::min(13.5f, static_cast<float>(buttonHeight) * 0.58f), juce::Font::plain);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        auto col = backgroundColour;
        if (shouldDrawButtonAsDown) col = col.brighter(0.14f);
        else if (shouldDrawButtonAsHighlighted) col = col.brighter(0.08f);

        g.setColour(col);
        g.fillRoundedRectangle(bounds, 4.5f);
        g.setColour(button.getToggleState() ? theme::accentBlue.brighter(0.25f) : theme::borderSubtle);
        g.drawRoundedRectangle(bounds, 4.5f, 1.0f);
    }
};

} // namespace notate
