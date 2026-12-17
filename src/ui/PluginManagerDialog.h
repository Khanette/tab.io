#pragma once

#include "../audio/VstHostManager.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <thread>

namespace notate {

class PluginManagerComponent : public juce::Component,
                               public juce::ListBoxModel {
public:
    enum class FilterMode { All = 0, Instruments, Effects };
    enum class FormatFilter { Both = 0, BuiltInOnly, VST3Only, VST2Only };

    PluginManagerComponent(VstHostManager& manager,
                           FilterMode initialFilter,
                           bool pickerMode,
                           std::function<void(const juce::PluginDescription&)> onPluginChosen);
    ~PluginManagerComponent() override;

    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void rebuildFilteredList();
    void startScan(bool forceRescan);
    void browseSinglePlugin();
    void addCustomFolder();

    VstHostManager& vstManager;
    FilterMode filterMode = FilterMode::All;
    FormatFilter formatFilter = FormatFilter::Both;
    bool isPicker = false;
    std::function<void(const juce::PluginDescription&)> onChosen;

    juce::TextEditor searchBox;
    juce::TextButton allBtn { "All" };
    juce::TextButton instBtn { "Instruments (VSTi)" };
    juce::TextButton fxBtn { "Effects (FX)" };

    juce::ComboBox formatCombo;

    juce::TextButton scanBtn { "Scan VST / VST3" };
    juce::TextButton rescanBtn { "Full Rescan" };
    juce::TextButton addFolderBtn { "+ Folder" };
    juce::TextButton browseFileBtn { "Load .vst3 / .dll..." };
    juce::TextButton logBtn { "Scan Log" };
    juce::TextButton loadSelectedBtn { "Load Selected Plugin" };

    juce::Label statusLabel;
    juce::ListBox listBox;
    juce::Array<juce::PluginDescription> filtered;

    std::unique_ptr<juce::FileChooser> fileChooser;
    std::atomic<bool> scanning { false };
    std::atomic<bool> cancelScan { false };
    float scanProgressFrac = 0.0f;
    std::unique_ptr<std::thread> scanThread;
};

} // namespace notate
