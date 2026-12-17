#include "PluginManagerDialog.h"
#include "Localization.h"

namespace notate {

PluginManagerComponent::PluginManagerComponent(VstHostManager& manager,
                                               FilterMode initialFilter,
                                               bool pickerMode,
                                               std::function<void(const juce::PluginDescription&)> onPluginChosen)
    : vstManager(manager), filterMode(initialFilter), isPicker(pickerMode), onChosen(std::move(onPluginChosen)) {
    searchBox.setTextToShowWhenEmpty("Search VST / VST3 plugins (Kontakt, Serum, Bias, etc.)...", theme::textSecondary);
    searchBox.onTextChange = [this]() { rebuildFilteredList(); };
    addAndMakeVisible(searchBox);

    auto setupFilter = [&](juce::TextButton& b, FilterMode mode) {
        b.setRadioGroupId(42);
        b.setClickingTogglesState(true);
        b.setToggleState(filterMode == mode, juce::dontSendNotification);
        b.onClick = [this, mode]() { filterMode = mode; rebuildFilteredList(); };
        addAndMakeVisible(b);
    };
    setupFilter(allBtn, FilterMode::All);
    setupFilter(instBtn, FilterMode::Instruments);
    setupFilter(fxBtn, FilterMode::Effects);

    formatCombo.addItem("All (Built-in + VST)", 1);
    formatCombo.addItem("Built-in Only", 2);
    formatCombo.addItem("VST3 Only", 3);
    formatCombo.addItem("VST2 (.dll) Only", 4);
    formatCombo.setSelectedId(1, juce::dontSendNotification);
    formatCombo.onChange = [this]() {
        int id = formatCombo.getSelectedId();
        formatFilter = (id == 2) ? FormatFilter::BuiltInOnly
                     : ((id == 3) ? FormatFilter::VST3Only
                     : ((id == 4) ? FormatFilter::VST2Only : FormatFilter::Both));
        rebuildFilteredList();
    };
    addAndMakeVisible(formatCombo);

    scanBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.35f));
    scanBtn.onClick = [this]() {
        if (scanning.load()) {
            cancelScan.store(true);
            statusLabel.setText("Stopping scan...", juce::dontSendNotification);
        } else {
            startScan(false);
        }
    };
    addAndMakeVisible(scanBtn);

    rescanBtn.setTooltip("Clear plugin cache and rescan all VST2 & VST3 directories from scratch");
    rescanBtn.onClick = [this]() {
        if (!scanning.load())
            startScan(true);
    };
    addAndMakeVisible(rescanBtn);

    addFolderBtn.setTooltip("Add a custom VST2 or VST3 folder to scan");
    addFolderBtn.onClick = [this]() { addCustomFolder(); };
    addAndMakeVisible(addFolderBtn);

    browseFileBtn.setTooltip("Load any .vst3 or .dll plugin file directly");
    browseFileBtn.onClick = [this]() { browseSinglePlugin(); };
    addAndMakeVisible(browseFileBtn);

    logBtn.setTooltip("View detailed log of searched folders and every scanned VST/VST3 file");
    logBtn.onClick = [this]() {
        auto* te = new juce::TextEditor();
        te->setMultiLine(true);
        te->setReadOnly(true);
        te->setScrollbarsShown(true);
        te->setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));
        te->setText(vstManager.getLastScanLog(), false);
        te->setSize(760, 460);

        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "tab.io - Plugin Scan Log";
        opts.dialogBackgroundColour = theme::bgDarkest;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = true;
        opts.resizable = true;
        opts.content.setOwned(te);
        opts.launchAsync();
    };
    addAndMakeVisible(logBtn);

    loadSelectedBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.35f));
    loadSelectedBtn.setVisible(isPicker);
    loadSelectedBtn.onClick = [this]() {
        int r = listBox.getSelectedRow();
        if (r >= 0 && r < filtered.size() && onChosen) {
            onChosen(filtered[r]);
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState(1);
        }
    };
    addAndMakeVisible(loadSelectedBtn);

    statusLabel.setFont(juce::Font(11.5f));
    statusLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(statusLabel);

    listBox.setModel(this);
    listBox.setRowHeight(32);
    addAndMakeVisible(listBox);

    rebuildFilteredList();
    setSize(780, 540);
}

PluginManagerComponent::~PluginManagerComponent() {
    cancelScan.store(true);
    if (scanThread && scanThread->joinable())
        scanThread->join();
}

void PluginManagerComponent::rebuildFilteredList() {
    filtered.clear();
    auto q = searchBox.getText().trim().toLowerCase();
    auto allTypes = vstManager.getAllPluginsSnapshot();

    for (const auto& t : allTypes) {
        if (filterMode == FilterMode::Instruments && !t.isInstrument) continue;
        if (filterMode == FilterMode::Effects && t.isInstrument) continue;
        if (formatFilter == FormatFilter::BuiltInOnly && !t.pluginFormatName.equalsIgnoreCase("Built-in")) continue;
        if (formatFilter == FormatFilter::VST3Only && !t.pluginFormatName.equalsIgnoreCase("VST3")) continue;
        if (formatFilter == FormatFilter::VST2Only && !t.pluginFormatName.equalsIgnoreCase("VST")) continue;

        if (q.isNotEmpty()) {
            if (!t.name.toLowerCase().contains(q)
                && !t.manufacturerName.toLowerCase().contains(q)
                && !t.pluginFormatName.toLowerCase().contains(q)
                && !t.category.toLowerCase().contains(q))
                continue;
        }
        filtered.add(t);
    }

    std::sort(filtered.begin(), filtered.end(), [](const juce::PluginDescription& a, const juce::PluginDescription& b) {
        bool aBuiltIn = a.pluginFormatName.equalsIgnoreCase("Built-in");
        bool bBuiltIn = b.pluginFormatName.equalsIgnoreCase("Built-in");
        if (aBuiltIn != bBuiltIn)
            return aBuiltIn; // Always pin tab.io Built-in Studio FX to the top!
        return a.name.compareIgnoreCase(b.name) < 0;
    });

    listBox.updateContent();
    listBox.repaint();

    if (!scanning.load()) {
        int totalCached = allTypes.size();
        statusLabel.setText(juce::String(filtered.size()) + " plugins shown (Total cached: "
            + juce::String(totalCached) + ")  |  Folders: " + vstManager.getAllSearchPathsSummary(),
            juce::dontSendNotification);
    }
}

void PluginManagerComponent::startScan(bool forceRescan) {
    if (scanning.load()) return;
    scanning.store(true);
    cancelScan.store(false);
    scanProgressFrac = 0.0f;

    scanBtn.setButtonText("Stop Scan");
    scanBtn.setColour(juce::TextButton::buttonColourId, theme::accentRed.darker(0.3f));
    rescanBtn.setEnabled(false);
    statusLabel.setText(forceRescan
        ? "Clearing cache and scanning all VST3 & VST2 (.dll) directories safely..."
        : "Scanning VST3 & VST2 (.dll) directories safely (out-of-process)...",
        juce::dontSendNotification);

    if (scanThread && scanThread->joinable())
        scanThread->join();

    juce::Component::SafePointer<PluginManagerComponent> safeThis(this);
    scanThread = std::make_unique<std::thread>([safeThis, this, forceRescan]() {
        vstManager.scanAllPaths(forceRescan, cancelScan, [safeThis](const VstHostManager::ScanProgress& prog) {
            juce::MessageManager::callAsync([safeThis, prog]() {
                if (!safeThis) return;
                safeThis->scanProgressFrac = prog.totalFiles > 0
                    ? static_cast<float>(prog.currentIndex) / static_cast<float>(prog.totalFiles)
                    : 0.0f;
                safeThis->statusLabel.setText(
                    "Scanning " + juce::String(prog.currentIndex) + "/" + juce::String(prog.totalFiles)
                    + " [" + prog.formatName + "]: " + prog.currentFile
                    + "  (Found: " + juce::String(prog.foundCount) + ")",
                    juce::dontSendNotification);
                safeThis->rebuildFilteredList();
                safeThis->repaint();
            });
        });

        juce::MessageManager::callAsync([safeThis]() {
            if (!safeThis) return;
            safeThis->scanning.store(false);
            safeThis->scanProgressFrac = 0.0f;
            safeThis->scanBtn.setButtonText("Scan VST / VST3");
            safeThis->scanBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.35f));
            safeThis->rescanBtn.setEnabled(true);
            safeThis->rebuildFilteredList();
            safeThis->repaint();
        });
    });
}

void PluginManagerComponent::addCustomFolder() {
    fileChooser = std::make_unique<juce::FileChooser>("Select VST2 or VST3 Plugin Folder", juce::File("C:\\Program Files\\VSTPlugins"));
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [this](const juce::FileChooser& fc) {
            auto dir = fc.getResult();
            if (dir.isDirectory()) {
                vstManager.addCustomSearchPath(dir);
                rebuildFilteredList();
                startScan(false);
            }
        });
}

void PluginManagerComponent::browseSinglePlugin() {
    fileChooser = std::make_unique<juce::FileChooser>("Select a .vst3 or .dll (VST2) Plugin",
        juce::File("C:\\Program Files\\VSTPlugins"), "*.vst3;*.dll");
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectDirectories,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (!f.exists()) return;
            juce::Array<juce::PluginDescription> found;
            if (vstManager.scanSingleFileOnMessageThread(f, found) && !found.isEmpty()) {
                rebuildFilteredList();
                if (isPicker && onChosen) {
                    onChosen(found[0]);
                    if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                        dw->exitModalState(1);
                }
            } else {
                statusLabel.setText(i18n::tr("No valid 64-bit VST2 (.dll) or VST3 plugin found: ",
                                             "Geçerli 64-bit VST2 (.dll) veya VST3 eklentisi bulunamadı: ") + f.getFileName(),
                                    juce::dontSendNotification);
            }
        });
}

int PluginManagerComponent::getNumRows() {
    return filtered.size();
}

void PluginManagerComponent::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) {
    if (row < 0 || row >= filtered.size()) return;
    const auto& desc = filtered[row];

    g.fillAll(selected ? theme::accentBlue.withAlpha(0.35f)
                       : (row % 2 == 0 ? theme::bgPanel : theme::bgPanel.brighter(0.04f)));

    bool isBuiltIn = desc.pluginFormatName.equalsIgnoreCase("Built-in");
    bool isVst3 = desc.pluginFormatName.equalsIgnoreCase("VST3");
    juce::String badge = isBuiltIn ? "BUILT-IN"
        : (isVst3 ? (desc.isInstrument ? "VST3i" : "VST3")
                  : (desc.isInstrument ? "VST2i" : "VST2"));

    juce::Colour pillCol = isBuiltIn
        ? (desc.isInstrument ? theme::accentGreen : juce::Colour(0xfff59e0b))
        : (desc.isInstrument ? (isVst3 ? theme::accentGreen : theme::accentCyan)
                             : (isVst3 ? theme::accentAmber : juce::Colour(0xfff97316)));

    g.setColour(pillCol.withAlpha(isBuiltIn ? 0.28f : 0.22f));
    g.fillRoundedRectangle(8.0f, 6.0f, 60.0f, static_cast<float>(height - 12), 4.0f);
    g.setColour(pillCol);
    g.setFont(juce::Font(10.0f, juce::Font::bold));
    g.drawText(badge, 8, 6, 60, height - 12, juce::Justification::centred);

    g.setColour(isBuiltIn ? juce::Colour(0xfffef3c7) : theme::textPrimary);
    g.setFont(juce::Font(13.0f, juce::Font::bold));
    g.drawText(desc.name, 76, 0, width - 276, height, juce::Justification::centredLeft, true);

    g.setColour(theme::textSecondary);
    g.setFont(juce::Font(11.5f));
    g.drawText(desc.manufacturerName, width - 195, 0, 185, height, juce::Justification::centredRight, true);
}

void PluginManagerComponent::listBoxItemDoubleClicked(int row, const juce::MouseEvent&) {
    if (isPicker && row >= 0 && row < filtered.size() && onChosen) {
        onChosen(filtered[row]);
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    }
}

void PluginManagerComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);

    if (scanning.load() && scanProgressFrac > 0.0f) {
        auto bar = juce::Rectangle<float>(12.0f, static_cast<float>(getHeight() - 38),
                                          static_cast<float>(getWidth() - 24), 4.0f);
        g.setColour(theme::bgElevated);
        g.fillRoundedRectangle(bar, 2.0f);
        g.setColour(theme::accentCyan);
        g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * std::clamp(scanProgressFrac, 0.0f, 1.0f)), 2.0f);
    }
}

void PluginManagerComponent::resized() {
    auto r = getLocalBounds().reduced(12);

    auto topRow = r.removeFromTop(28);
    rescanBtn.setBounds(topRow.removeFromRight(86));     topRow.removeFromRight(5);
    scanBtn.setBounds(topRow.removeFromRight(118));      topRow.removeFromRight(5);
    addFolderBtn.setBounds(topRow.removeFromRight(72));  topRow.removeFromRight(5);
    browseFileBtn.setBounds(topRow.removeFromRight(122)); topRow.removeFromRight(8);
    searchBox.setBounds(topRow);
    r.removeFromTop(8);

    auto filterRow = r.removeFromTop(26);
    allBtn.setBounds(filterRow.removeFromLeft(46));   filterRow.removeFromLeft(4);
    instBtn.setBounds(filterRow.removeFromLeft(126)); filterRow.removeFromLeft(4);
    fxBtn.setBounds(filterRow.removeFromLeft(86));    filterRow.removeFromLeft(8);
    formatCombo.setBounds(filterRow.removeFromLeft(122)); filterRow.removeFromLeft(6);
    logBtn.setBounds(filterRow.removeFromLeft(72));
    if (isPicker)
        loadSelectedBtn.setBounds(filterRow.removeFromRight(155));
    r.removeFromTop(8);

    statusLabel.setBounds(r.removeFromBottom(22));
    r.removeFromBottom(8);
    listBox.setBounds(r);
}

} // namespace notate
