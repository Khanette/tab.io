#pragma once

#include "../model/TabModel.h"
#include "../audio/AudioEngine.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <array>

namespace notate {

class TrackInspectorPanel : public juce::Component,
                            public juce::ListBoxModel {
public:
    TrackInspectorPanel(AudioEngine& engineRef);
    ~TrackInspectorPanel() override;

    void setSongAndTrack(Song* songPtr, int activeTrackIdx);
    void refreshDisplay();
    void updateMeters();
    void applyLanguage();

    // Callbacks
    std::function<void(int)> onTrackSelected;
    std::function<void(const juce::String& templateType)> onAddTrackRequested;
    std::function<void(int)> onDeleteTrackRequested;
    std::function<void(int)> onOpenTrackSettings;
    std::function<void(int)> onDuplicateTrackRequested;
    std::function<void(int fromIdx, int toIdx)> onMoveTrackRequested;
    std::function<void()> onMixerChanged;
    std::function<void()> onTrackSettingsChanged;
    std::function<void(int trackIdx, bool isInstrument, int fxSlot)> onRequestLoadPlugin;
    std::function<void(int trackIdx, const juce::PluginDescription& desc)> onQuickLoadInstrument;
    std::function<void(int trackIdx, int fxSlot, const juce::PluginDescription& desc)> onQuickLoadFx;
    std::function<void(int trackIdx, int fromSlot, int toSlot)> onMoveFxRequested;
    std::function<void(int trackIdx)> onOpenArticulationDialog;

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& e) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent& e) override;

    // MouseListener (for smooth drag-and-drop reordering on trackListBox)
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;

private:
    static void drawInstrumentIcon(juce::Graphics& g, const Track& tr, juce::Rectangle<float> bounds);

    struct FxSlotRow {
        juce::TextButton loadBtn;
        juce::TextButton guiBtn { "GUI" };
        juce::TextButton bypassBtn { "B" };
        juce::TextButton removeBtn { "X" };
    };

    AudioEngine& engine;
    Song* song = nullptr;
    int activeTrackIndex = 0;
    float meterL = 0.0f;
    float meterR = 0.0f;

    // Drag-and-drop track reordering state
    int dragSourceRow = -1;
    int dragStartY = 0;
    int dragInsertIndex = -1;
    bool isDraggingTrackRow = false;

    // Drag-and-drop FX slot reordering state
    int dragFxSourceSlot = -1;
    int dragFxStartY = 0;
    int dragFxCurrentY = 0;
    int dragFxTargetSlot = -1;
    bool isDraggingFxSlot = false;
    bool suppressNextFxClick = false;

    juce::Label tracksHeader;
    juce::TextButton addTrackBtn { "+ Track" };
    juce::TextButton trackSettingsBtn { "Edit" };
    juce::TextButton delTrackBtn { "Del" };
    juce::ListBox trackListBox;

    // Active track properties & mixer
    juce::Label trackNameLabel;
    juce::ComboBox tuningCombo;
    juce::TextButton muteBtn { "Mute" };
    juce::TextButton soloBtn { "Solo" };
    juce::Slider volumeSlider;
    juce::Slider panSlider;
    juce::Label volCaption;
    juce::Label panCaption;

    // VST / VST3 Instrument slot
    juce::Label vstiHeader;
    juce::TextButton vstiLoadBtn { "+ Load VSTi / VST3 Instrument..." };
    juce::TextButton vstiGuiBtn { "GUI" };
    juce::TextButton vstiBypassBtn { "B" };
    juce::TextButton vstiRemoveBtn { "X" };

    // VST3 FX Chain (4 slots)
    juce::Label fxHeader;
    std::array<FxSlotRow, 4> fxRows;

    // Articulation / Keyswitch Mapper button
    juce::TextButton articulationBtn { "Articulation & Keyswitches..." };
};

} // namespace notate
