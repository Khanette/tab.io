#pragma once

#include "../model/TabModel.h"
#include "../model/ChordLibrary.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <vector>

namespace notate {

struct ChordApplyPayload {
    bool clearOnly = false;
    juce::String chordName;
    std::vector<int> frets;
    bool writeNotes = true;
    bool showDiagram = true;
    bool addDownstrum = false;
    int strumDuration = 32;
};

class ChordDialogComponent : public juce::Component,
                             public juce::ListBoxModel {
public:
    ChordDialogComponent(const Track& activeTrack,
                         const Beat* initialBeat,
                         std::function<void(const ChordApplyPayload&)> onApplyCallback,
                         std::function<void(const std::vector<int>& frets, int strumDuration)> onAuditionCallback);
    ~ChordDialogComponent() override = default;

    // Quality ListBoxModel
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class InteractiveDiagramBox : public juce::Component {
    public:
        InteractiveDiagramBox(const Track& trackRef);

        void setState(const std::vector<int>& fretsIn, int baseFretIn, int rootPcIn);
        const std::vector<int>& getFrets() const { return frets; }
        int getBaseFret() const { return baseFret; }

        std::function<void(const std::vector<int>& updatedFrets)> onFretsEdited;

        void paint(juce::Graphics& g) override;
        void mouseDown(const juce::MouseEvent& e) override;

    private:
        const Track& track;
        std::vector<int> frets;
        int baseFret = 1;
        int rootPc = 0;
        juce::Rectangle<float> gridRect;
    };

    void regenerateVoicings(bool keepCustomFrets = false);
    void applyVoicingIndex(int idx);
    void refreshDetectedInfo();
    void updateRootButtonColours();

    const Track& track;
    std::function<void(const ChordApplyPayload&)> onApply;
    std::function<void(const std::vector<int>&, int)> onAudition;

    int selectedRootPc = 4;     // Default E
    int selectedQualityIdx = 0; // Default Major
    int selectedBassPc = -1;    // -1 = same as root
    std::vector<ChordVoicing> voicings;
    int currentVoicingIdx = 0;
    std::vector<int> currentFrets;
    int currentBaseFret = 1;

    // Left controls
    juce::Label rootHeader;
    std::array<juce::TextButton, 12> rootButtons;
    juce::Label qualityHeader;
    juce::ListBox qualityListBox;
    juce::Label bassLbl;
    juce::ComboBox bassCombo;
    juce::Label nameLbl;
    juce::TextEditor nameEditor;

    // Right controls: Interactive diagram + voicing switcher + options
    juce::Label diagramHeader;
    InteractiveDiagramBox diagramBox;
    juce::TextButton prevVoicingBtn { "<" };
    juce::Label voicingStatusLbl;
    juce::TextButton nextVoicingBtn { ">" };
    juce::Label baseFretLbl;
    juce::Slider baseFretSlider;

    juce::Label detectedNotesLbl;

    juce::ToggleButton writeNotesToggle;
    juce::ToggleButton showDiagramToggle;
    juce::ToggleButton downstrumToggle;
    juce::ComboBox strumSpeedCombo;

    juce::TextButton auditionBtn;
    juce::TextButton clearBtn;
    juce::TextButton applyBtn;
};

} // namespace notate
