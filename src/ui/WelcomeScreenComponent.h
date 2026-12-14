#pragma once

#include "../model/TabModel.h"
#include "../model/GuitarProImporter.h"
#include "../model/MidiExporter.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace notate {

class WelcomeScreenComponent : public juce::Component,
                               public juce::ListBoxModel {
public:
    WelcomeScreenComponent();
    ~WelcomeScreenComponent() override = default;

    void refreshLists();
    void applyLanguage();

    // Callbacks into MainComponent
    std::function<void()> onNewBlankFile;
    std::function<void()> onOpenFileDialog;
    std::function<void(const juce::File& file)> onOpenSpecificFile;
    std::function<void(const Song& templateSong)> onOpenTemplateSong;
    std::function<void()> onImportGuitarPro;
    std::function<void()> onImportMidi;
    std::function<void()> onImportPdfImage;
    std::function<void()> onRecentFilesCleared;

    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& e) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent& e) override;
    void selectedRowsChanged(int lastRowSelected) override;
    void returnKeyPressed(int lastRowSelected) override;

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;

private:
    enum class TabCategory : int {
        RecentFiles = 0,
        LocalFiles,
        Templates,
        Import
    };

    struct EntryItem {
        juce::String title;
        juce::String subtitle;
        juce::String badge;     // e.g. "TAB", "GP", "MID", "TPL", "IMP"
        juce::File file;
        int templateId = -1;
        int importActionId = -1;
    };

    class ActionLinkButton : public juce::Button {
    public:
        ActionLinkButton(bool isOpenIcon);
        void setTexts(const juce::String& label, const juce::String& shortcut);
        void paintButton(juce::Graphics& g, bool isHovered, bool isDown) override;
    private:
        bool openFolderStyle = false;
        juce::String mainText;
        juce::String shortcutText;
    };

    class CategoryTabButton : public juce::Button {
    public:
        CategoryTabButton();
        void paintButton(juce::Graphics& g, bool isHovered, bool isDown) override;
    };

    class PreviewOpenButton : public juce::Button {
    public:
        enum class Style { CornerExpand, CenterPlay };
        PreviewOpenButton(Style s);
        void paintButton(juce::Graphics& g, bool isHovered, bool isDown) override;
    private:
        Style style;
    };

    void setActiveTab(TabCategory cat);
    void rebuildVisibleItems();
    void loadPreviewForRow(int row);
    Song buildTemplateSong(int templateId) const;
    void openSelectedRow(int row);
    void paintSheetPreview(juce::Graphics& g, juce::Rectangle<float> sheetRect) const;

    TabCategory activeTab = TabCategory::RecentFiles;
    std::vector<EntryItem> allItems;
    std::vector<EntryItem> filteredItems;

    // Preview state
    std::unique_ptr<Song> previewSong;
    int previewTrackIndex = 0;
    juce::String previewHintText;
    juce::Rectangle<float> leftPaneRect;
    juce::Rectangle<float> rightPaneRect;
    juce::Rectangle<float> sheetPreviewRect;

    // Top quick actions & search
    ActionLinkButton newFileBtn { false };
    ActionLinkButton openFileBtn { true };
    juce::TextEditor searchBox;

    // Category tabs
    CategoryTabButton recentTabBtn;
    CategoryTabButton localTabBtn;
    CategoryTabButton templatesTabBtn;
    CategoryTabButton importTabBtn;

    // Left list & clear button
    juce::ListBox fileListBox;
    juce::TextButton clearRecentBtn;

    // Right preview controls
    PreviewOpenButton cornerOpenBtn { PreviewOpenButton::Style::CornerExpand };
    PreviewOpenButton centerPlayBtn { PreviewOpenButton::Style::CenterPlay };
    juce::TextButton prevTrackBtn { "<" };
    juce::ComboBox previewTrackCombo;
    juce::TextButton nextTrackBtn { ">" };
};

} // namespace notate
