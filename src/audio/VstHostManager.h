#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace notate {

class PluginEditorWindow : public juce::DocumentWindow {
public:
    PluginEditorWindow(const juce::String& title,
                       juce::AudioProcessorEditor* editor,
                       std::function<void()> onCloseCallback);
    ~PluginEditorWindow() override;

    void closeButtonPressed() override;

private:
    std::function<void()> onClose;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditorWindow)
};

class VstHostManager {
public:
    struct ScanProgress {
        int currentIndex = 0;
        int totalFiles = 0;
        int foundCount = 0;
        juce::String currentFile;
        juce::String formatName;
    };

    VstHostManager();
    ~VstHostManager();

    juce::AudioPluginFormatManager& getFormatManager() { return formatManager; }
    juce::KnownPluginList& getKnownPluginList() { return knownPlugins; }
    const juce::KnownPluginList& getKnownPluginList() const { return knownPlugins; }

    juce::FileSearchPath getVst3SearchPaths() const { return vst3Paths; }
    juce::FileSearchPath getVst2SearchPaths() const { return vst2Paths; }
    juce::FileSearchPath getCustomSearchPaths() const { return customPaths; }
    juce::String getAllSearchPathsSummary() const;
    juce::String getLastScanLog() const;

    void addCustomSearchPath(const juce::File& dir);
    void clearCache();

    // Runs out-of-process probing so buggy/DRM/32-bit plugins never crash or stall scanning,
    // and every plugin's DLL factory initializes cleanly on a real Windows STA Message Thread.
    int scanAllPaths(bool forceRescan,
                     std::atomic<bool>& cancelFlag,
                     std::function<void(const ScanProgress&)> progressCallback = nullptr);

    // Invoked when Notate.io.exe is spawned with --probe-plugin
    static int runOutOfProcessProbe(const juce::String& formatName,
                                    const juce::String& pathBase64,
                                    const juce::String& outXmlBase64);

    // Scans a single .vst3 or .dll file on the calling (Message) thread
    bool scanSingleFileOnMessageThread(const juce::File& file, juce::Array<juce::PluginDescription>& outFound);

    std::unique_ptr<juce::AudioPluginInstance> createPluginInstance(
        const juce::PluginDescription& desc,
        double sampleRate,
        int blockSize,
        juce::String& errorOut);

    std::unique_ptr<juce::AudioPluginInstance> createPluginByIdentifier(
        const juce::String& fileOrIdentifier,
        double sampleRate,
        int blockSize,
        juce::String& errorOut);

    void openPluginWindow(juce::AudioProcessor* processor, const juce::String& title);
    void closePluginWindow(juce::AudioProcessor* processor);
    void closeAllPluginWindows();

    void saveCache();
    void loadCache();

    juce::Array<juce::PluginDescription> getAllPluginsSnapshot() const;
    juce::Array<juce::PluginDescription> getInstruments() const;
    juce::Array<juce::PluginDescription> getEffects() const;

private:
    struct CandidateFile {
        juce::String formatName; // "VST3" or "VST"
        juce::File file;
    };

    static bool is64BitPEBinary(const juce::File& file);
    static bool isLikelyNonPluginDllName(const juce::String& lowerName);
    std::vector<CandidateFile> collectCandidateFiles() const;
    bool probeCandidateOutOfProcess(const CandidateFile& cand,
                                    std::atomic<bool>& cancelFlag,
                                    juce::Array<juce::PluginDescription>& outDescs,
                                    juce::String& outStatus) const;

    juce::File getSettingsDir() const;
    juce::File getPluginCacheFile() const;
    juce::File getCustomPathsFile() const;
    juce::File getScanLogFile() const;

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    mutable juce::CriticalSection listLock;

    juce::FileSearchPath vst3Paths;
    juce::FileSearchPath vst2Paths;
    juce::FileSearchPath customPaths;
    std::map<juce::AudioProcessor*, std::unique_ptr<PluginEditorWindow>> openWindows;
    std::shared_ptr<bool> aliveToken = std::make_shared<bool>(true);
};

} // namespace notate
