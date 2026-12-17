#include "VstHostManager.h"
#include "BuiltInFx.h"
#include <set>
#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace notate {

PluginEditorWindow::PluginEditorWindow(const juce::String& title,
                                       juce::AudioProcessorEditor* editor,
                                       std::function<void()> onCloseCallback)
    : juce::DocumentWindow(title, juce::Colour(0xff181b22), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      onClose(std::move(onCloseCallback)) {
    setUsingNativeTitleBar(true);
    setContentOwned(editor, true);
    setResizable(editor->isResizable(), false);
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
    toFront(true);
}

PluginEditorWindow::~PluginEditorWindow() {
    clearContentComponent();
}

void PluginEditorWindow::closeButtonPressed() {
    if (onClose)
        onClose();
}

static juce::String encodePathB64(const juce::String& s) {
    auto utf8 = s.toUTF8();
    return juce::Base64::toBase64(utf8.getAddress(), utf8.sizeInBytes() - 1);
}

static juce::String decodePathB64(const juce::String& b64) {
    juce::MemoryOutputStream mos;
    if (juce::Base64::convertFromBase64(mos, b64))
        return mos.toString();
    return {};
}

VstHostManager::VstHostManager() {
    formatManager.addDefaultFormats();

    // Default Windows VST3 paths
    auto addIfExists = [](juce::FileSearchPath& sp, const juce::File& dir) {
        if (dir.isDirectory())
            sp.addIfNotAlreadyThere(dir);
    };

    addIfExists(vst3Paths, juce::File("C:\\Program Files\\Common Files\\VST3"));
    addIfExists(vst3Paths, juce::File("C:\\Program Files (x86)\\Common Files\\VST3"));
    addIfExists(vst3Paths, juce::File("C:\\VST3"));
    addIfExists(vst3Paths, juce::File("D:\\VST3"));
    auto localAppData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                            .getParentDirectory().getChildFile("Local");
    addIfExists(vst3Paths, localAppData.getChildFile("Programs\\Common\\VST3"));

    // Default Windows VST2 (.dll) paths (Kontakt, Falcon, Neural DSP, BIAS FX, etc.)
    addIfExists(vst2Paths, juce::File("C:\\Program Files\\VSTPlugins"));
    addIfExists(vst2Paths, juce::File("C:\\Program Files\\Steinberg\\VSTPlugins"));
    addIfExists(vst2Paths, juce::File("C:\\Program Files\\Common Files\\VST2"));
    addIfExists(vst2Paths, juce::File("C:\\Program Files\\Common Files\\Steinberg\\VST2"));
    addIfExists(vst2Paths, juce::File("C:\\Program Files\\Native Instruments\\VSTPlugins 64 bit"));
    addIfExists(vst2Paths, juce::File("C:\\Program Files\\Steinberg\\Cubase\\VSTPlugins"));
    addIfExists(vst2Paths, juce::File("C:\\VSTPlugins"));
    addIfExists(vst2Paths, juce::File("D:\\VSTPlugins"));

   #if JUCE_WINDOWS
    auto addRegistryVstPath = [&](const juce::String& regPath) {
        auto val = juce::WindowsRegistry::getValue(regPath);
        if (val.isNotEmpty()) {
            juce::File d(val);
            if (d.isDirectory()) {
                vst2Paths.addIfNotAlreadyThere(d);
                vst3Paths.addIfNotAlreadyThere(d);
            }
        }
    };
    addRegistryVstPath("HKEY_LOCAL_MACHINE\\SOFTWARE\\VST\\VSTPluginsPath");
    addRegistryVstPath("HKEY_CURRENT_USER\\SOFTWARE\\VST\\VSTPluginsPath");
   #endif

    loadCache();
}

VstHostManager::~VstHostManager() {
    closeAllPluginWindows();
    saveCache();
}

juce::File VstHostManager::getSettingsDir() const {
    auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    auto dir = appData.getChildFile("tab.io");
    if (!dir.exists()) {
        dir.createDirectory();
        // Migrate legacy NotateIO cache & custom VST folders automatically
        auto legacyDir = appData.getChildFile("NotateIO");
        if (legacyDir.isDirectory()) {
            for (const auto* name : { "plugins_cache_v2.xml", "plugin_custom_paths.txt", "last_scan_log.txt" }) {
                auto src = legacyDir.getChildFile(name);
                auto dst = dir.getChildFile(name);
                if (src.existsAsFile() && !dst.existsAsFile())
                    src.copyFileTo(dst);
            }
        }
    }
    return dir;
}

juce::File VstHostManager::getPluginCacheFile() const {
    return getSettingsDir().getChildFile("plugins_cache_v2.xml");
}

juce::File VstHostManager::getCustomPathsFile() const {
    return getSettingsDir().getChildFile("plugin_custom_paths.txt");
}

juce::File VstHostManager::getScanLogFile() const {
    return getSettingsDir().getChildFile("last_scan_log.txt");
}

juce::String VstHostManager::getLastScanLog() const {
    auto f = getScanLogFile();
    if (f.existsAsFile())
        return f.loadFileAsString();
    return "Henuz tarama yapilmadi. 'Full Rescan' butonuna tiklayin.\n\nTaranacak klasorler:\n" + getAllSearchPathsSummary();
}

juce::String VstHostManager::getAllSearchPathsSummary() const {
    juce::StringArray parts;
    for (int i = 0; i < vst3Paths.getNumPaths(); ++i) parts.addIfNotAlreadyThere(vst3Paths[i].getFullPathName());
    for (int i = 0; i < vst2Paths.getNumPaths(); ++i) parts.addIfNotAlreadyThere(vst2Paths[i].getFullPathName());
    for (int i = 0; i < customPaths.getNumPaths(); ++i) parts.addIfNotAlreadyThere(customPaths[i].getFullPathName());
    return parts.joinIntoString(" ; ");
}

void VstHostManager::addCustomSearchPath(const juce::File& dir) {
    if (dir.isDirectory()) {
        customPaths.addIfNotAlreadyThere(dir);
        getCustomPathsFile().replaceWithText(customPaths.toString());
    }
}

void VstHostManager::clearCache() {
    const juce::ScopedLock sl(listLock);
    knownPlugins.clear();
    knownPlugins.clearBlacklistedFiles();
    getPluginCacheFile().deleteFile();
}

void VstHostManager::saveCache() {
    const juce::ScopedLock sl(listLock);
    if (auto xml = knownPlugins.createXml())
        xml->writeTo(getPluginCacheFile());
    getCustomPathsFile().replaceWithText(customPaths.toString());
}

void VstHostManager::loadCache() {
    auto pathsFile = getCustomPathsFile();
    if (pathsFile.existsAsFile()) {
        auto text = pathsFile.loadFileAsString().trim();
        if (text.isNotEmpty())
            customPaths = juce::FileSearchPath(text);
    }

    auto cacheFile = getPluginCacheFile();
    if (cacheFile.existsAsFile()) {
        if (auto xml = juce::XmlDocument::parse(cacheFile)) {
            const juce::ScopedLock sl(listLock);
            knownPlugins.recreateFromXml(*xml);
        }
    }
}

bool VstHostManager::is64BitPEBinary(const juce::File& file) {
    juce::FileInputStream in(file);
    if (!in.openedOk() || in.getTotalLength() < 128)
        return false;

    uint8_t dosHdr[64] {};
    if (in.read(dosHdr, 64) != 64)
        return false;
    if (dosHdr[0] != 'M' || dosHdr[1] != 'Z')
        return false;

    uint32_t peOffset = static_cast<uint32_t>(dosHdr[60])
                      | (static_cast<uint32_t>(dosHdr[61]) << 8)
                      | (static_cast<uint32_t>(dosHdr[62]) << 16)
                      | (static_cast<uint32_t>(dosHdr[63]) << 24);
    if (peOffset > 0x100000 || !in.setPosition(static_cast<juce::int64>(peOffset)))
        return false;

    uint8_t peHdr[6] {};
    if (in.read(peHdr, 6) != 6)
        return false;
    if (peHdr[0] != 'P' || peHdr[1] != 'E' || peHdr[2] != 0 || peHdr[3] != 0)
        return false;

    uint16_t machine = static_cast<uint16_t>(peHdr[4]) | (static_cast<uint16_t>(peHdr[5]) << 8);
    return machine == 0x8664; // IMAGE_FILE_MACHINE_AMD64 (x64)
}

bool VstHostManager::isLikelyNonPluginDllName(const juce::String& lowerName) {
    static const char* skipPrefixes[] = {
        "vcruntime", "msvcp", "msvcr", "ucrtbase", "api-ms-", "concrt", "vcomp",
        "mfc", "d3d", "dxcompiler", "opengl", "vulkan", "qt5", "qt6", "icu",
        "libcef", "chrome_elf", "cef", "ffmpeg", "avcodec", "avformat", "avutil",
        "swresample", "swscale", "libcrypto", "libssl", "python", "zlib",
        "unins", "webview2", "d3dcompiler", "libeay", "ssleay", "libcurl",
        "libxml", "libpng", "libjpeg", "freetype", "harfbuzz", "cairo", "pango",
        "sndfile", "portaudio", "openal", "xinput", "dbghelp", "symsrv"
    };
    for (const auto* pre : skipPrefixes)
        if (lowerName.startsWith(pre))
            return true;
    if (lowerName.endsWith(".resources.dll") || lowerName.contains("uninstall"))
        return true;
    return false;
}

std::vector<VstHostManager::CandidateFile> VstHostManager::collectCandidateFiles() const {
    std::vector<CandidateFile> out;
    std::set<juce::String> seenFilesLower;

    auto addCandidate = [&](const juce::String& fmt, const juce::File& f) {
        auto key = fmt + "|" + f.getFullPathName().toLowerCase();
        if (seenFilesLower.insert(key).second)
            out.push_back({ fmt, f });
    };

    // Recursive VST3 collector (handles .vst3 bundles, standalone .vst3 files, and .lnk shortcuts)
    std::function<void(const juce::File&, int)> scanVst3Dir = [&](const juce::File& dir, int depth) {
        if (!dir.isDirectory() || depth > 8) return;
        for (const auto& entry : juce::RangedDirectoryIterator(dir, false, "*", juce::File::findFilesAndDirectories)) {
            auto f = entry.getFile();
            if (f.isSymbolicLink()) f = f.getLinkedTarget();
            auto nameLower = f.getFileName().toLowerCase();
            if (nameLower.endsWith(".vst3")) {
                addCandidate("VST3", f);
                continue; // Never descend inside a .vst3 bundle
            }
            if (f.isDirectory() && nameLower != "contents" && nameLower != "resources") {
                scanVst3Dir(f, depth + 1);
            }
        }
    };

    // Recursive VST2 (.dll) collector (skips .vst3 bundles, 32-bit DLLs, and known runtime DLLs)
    std::function<void(const juce::File&, int)> scanVst2Dir = [&](const juce::File& dir, int depth) {
        if (!dir.isDirectory() || depth > 8) return;
        for (const auto& entry : juce::RangedDirectoryIterator(dir, false, "*", juce::File::findFilesAndDirectories)) {
            auto f = entry.getFile();
            if (f.isSymbolicLink()) f = f.getLinkedTarget();
            auto nameLower = f.getFileName().toLowerCase();
            if (nameLower.endsWith(".vst3"))
                continue;
            if (f.isDirectory()) {
                if (nameLower != "contents" && nameLower != "resources" && nameLower != "documentation" && nameLower != "manual")
                    scanVst2Dir(f, depth + 1);
            } else if (nameLower.endsWith(".dll")) {
                if (!isLikelyNonPluginDllName(nameLower) && is64BitPEBinary(f))
                    addCandidate("VST", f);
            }
        }
    };

    auto scanPathList = [](const juce::FileSearchPath& sp, const std::function<void(const juce::File&, int)>& fn) {
        std::set<juce::String> seenDirs;
        for (int i = 0; i < sp.getNumPaths(); ++i) {
            auto d = sp[i];
            if (d.isDirectory() && seenDirs.insert(d.getFullPathName().toLowerCase()).second)
                fn(d, 0);
        }
    };

    // Scan ALL configured folders for BOTH VST3 (.vst3) and VST2 (.dll)
    juce::FileSearchPath allPaths;
    auto mergePaths = [&](const juce::FileSearchPath& sp) {
        for (int i = 0; i < sp.getNumPaths(); ++i)
            allPaths.addIfNotAlreadyThere(sp[i]);
    };
    mergePaths(vst3Paths);
    mergePaths(vst2Paths);
    mergePaths(customPaths);

    scanPathList(allPaths, scanVst3Dir);
    scanPathList(allPaths, scanVst2Dir);

    return out;
}

bool VstHostManager::probeCandidateOutOfProcess(const CandidateFile& cand,
                                                std::atomic<bool>& cancelFlag,
                                                juce::Array<juce::PluginDescription>& outDescs,
                                                juce::String& outStatus) const {
    auto selfExe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    auto tempXml = juce::File::createTempFile(".tabio_probe.xml");

    juce::StringArray args;
    args.add(selfExe.getFullPathName());
    args.add("--probe-plugin");
    args.add(cand.formatName);
    args.add(encodePathB64(cand.file.getFullPathName()));
    args.add(encodePathB64(tempXml.getFullPathName()));

    juce::ChildProcess proc;
    if (!proc.start(args, 0)) {
        tempXml.deleteFile();
        outStatus = "SPAWN_FAILED";
        return false;
    }

    // Wait up to 20 seconds per plugin (for heavy samplers like Kontakt / Falcon), checking cancelFlag every 25ms
    constexpr int maxWaitMs = 20000;
    int waited = 0;
    while (proc.isRunning() && waited < maxWaitMs) {
        if (cancelFlag.load(std::memory_order_relaxed)) {
            proc.kill();
            tempXml.deleteFile();
            outStatus = "CANCELLED";
            return false;
        }
        juce::Thread::sleep(25);
        waited += 25;
    }

    if (proc.isRunning()) {
        proc.kill();
        tempXml.deleteFile();
        outStatus = "TIMEOUT (>20s)";
        return false;
    }

    auto exitCode = proc.getExitCode();
    bool gotAny = false;
    if (tempXml.existsAsFile() && tempXml.getSize() > 10) {
        if (auto root = juce::XmlDocument::parse(tempXml)) {
            for (auto* el : root->getChildWithTagNameIterator("PLUGIN")) {
                juce::PluginDescription desc;
                if (desc.loadFromXml(*el)) {
                    outDescs.add(desc);
                    gotAny = true;
                }
            }
        }
    }

    tempXml.deleteFile();
    if (gotAny) {
        juce::StringArray names;
        for (const auto& d : outDescs) names.add(d.name);
        outStatus = "OK (" + names.joinIntoString(", ") + ")";
    } else if (exitCode != 0) {
        outStatus = "CRASH/ERR (exit=" + juce::String(static_cast<int>(exitCode)) + ")";
    } else {
        outStatus = "EMPTY (0 plugins inside)";
    }
    return gotAny;
}

int VstHostManager::runOutOfProcessProbe(const juce::String& formatName,
                                         const juce::String& pathBase64,
                                         const juce::String& outXmlBase64) {
   #if JUCE_WINDOWS
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
   #endif

    auto pluginPath = decodePathB64(pathBase64);
    auto outXmlPath = decodePathB64(outXmlBase64);
    if (pluginPath.isEmpty() || outXmlPath.isEmpty())
        return 1;

    juce::File pluginFile(pluginPath);
    auto parentDir = pluginFile.getParentDirectory();
    if (parentDir.isDirectory()) {
        parentDir.setAsCurrentWorkingDirectory();
       #if JUCE_WINDOWS
        SetDllDirectoryW(parentDir.getFullPathName().toWideCharPointer());
       #endif
    }

    juce::AudioPluginFormatManager fm;
    fm.addDefaultFormats();

    juce::AudioPluginFormat* targetFmt = nullptr;
    for (int i = 0; i < fm.getNumFormats(); ++i) {
        if (auto* f = fm.getFormat(i)) {
            if (f->getName().equalsIgnoreCase(formatName)) {
                targetFmt = f;
                break;
            }
        }
    }
    if (!targetFmt)
        return 2;

    juce::OwnedArray<juce::PluginDescription> found;
    try {
        if (targetFmt->fileMightContainThisPluginType(pluginPath))
            targetFmt->findAllTypesForFile(found, pluginPath);
    } catch (...) {
        return 3;
    }

    juce::XmlElement root("PLUGINS");
    for (auto* desc : found) {
        if (auto xml = desc->createXml())
            root.addChildElement(xml.release());
    }
    root.writeTo(juce::File(outXmlPath));

    // Terminate cleanly immediately after writing XML so buggy plugin DLL destructors
    // (e.g. background threads on FreeLibrary) cannot crash the probe process.
   #if JUCE_WINDOWS
    ExitProcess(0);
   #else
    std::_Exit(0);
   #endif
    return 0;
}

int VstHostManager::scanAllPaths(bool forceRescan,
                                 std::atomic<bool>& cancelFlag,
                                 std::function<void(const ScanProgress&)> progressCallback) {
    if (forceRescan)
        clearCache();

    auto candidates = collectCandidateFiles();
    int total = static_cast<int>(candidates.size());

    juce::String logText;
    logText << "=== tab.io Plugin Scan Log ===\n";
    logText << "Time: " << juce::Time::getCurrentTime().toString(true, true) << "\n";
    logText << "Searched Folders: " << getAllSearchPathsSummary() << "\n";
    logText << "Candidate files discovered: " << total << "\n\n";

    // Snapshot already-cached file paths so incremental scan is super fast
    std::set<juce::String> cachedFilePaths;
    if (!forceRescan) {
        const juce::ScopedLock sl(listLock);
        for (const auto& t : knownPlugins.getTypes())
            cachedFilePaths.insert(t.pluginFormatName + "|" + t.fileOrIdentifier.toLowerCase());
    }

    int newlyAdded = 0;
    for (int i = 0; i < total; ++i) {
        if (cancelFlag.load(std::memory_order_relaxed)) {
            logText << "\n[CANCELLED BY USER]\n";
            break;
        }

        const auto& cand = candidates[static_cast<size_t>(i)];
        auto cacheKey = cand.formatName + "|" + cand.file.getFullPathName().toLowerCase();

        if (progressCallback) {
            int curTotal = 0;
            {
                const juce::ScopedLock sl(listLock);
                curTotal = knownPlugins.getNumTypes();
            }
            progressCallback({ i + 1, total, curTotal, cand.file.getFileName(), cand.formatName });
        }

        if (!forceRescan && cachedFilePaths.count(cacheKey) > 0) {
            logText << "[" << cand.formatName << "] CACHED: " << cand.file.getFullPathName() << "\n";
            continue;
        }

        juce::Array<juce::PluginDescription> descs;
        juce::String probeStatus;
        if (probeCandidateOutOfProcess(cand, cancelFlag, descs, probeStatus)) {
            const juce::ScopedLock sl(listLock);
            for (const auto& d : descs) {
                knownPlugins.addType(d);
                ++newlyAdded;
            }
        }
        logText << "[" << cand.formatName << "] " << probeStatus << "  --  " << cand.file.getFullPathName() << "\n";

        if (newlyAdded > 0 && (i % 5 == 0))
            saveCache();
    }

    saveCache();
    int finalCount = 0;
    {
        const juce::ScopedLock sl(listLock);
        finalCount = knownPlugins.getNumTypes();
    }
    logText << "\nTotal plugins in library: " << finalCount << "\n";
    getScanLogFile().replaceWithText(logText);
    return finalCount;
}

bool VstHostManager::scanSingleFileOnMessageThread(const juce::File& file, juce::Array<juce::PluginDescription>& outFound) {
    if (!file.exists()) return false;

    auto prevCwd = juce::File::getCurrentWorkingDirectory();
    auto parentDir = file.getParentDirectory();
    if (parentDir.isDirectory()) {
        parentDir.setAsCurrentWorkingDirectory();
       #if JUCE_WINDOWS
        SetDllDirectoryW(parentDir.getFullPathName().toWideCharPointer());
       #endif
    }

    bool ok = false;
    for (int i = 0; i < formatManager.getNumFormats(); ++i) {
        auto* fmt = formatManager.getFormat(i);
        if (!fmt) continue;
        if (fmt->fileMightContainThisPluginType(file.getFullPathName())) {
            juce::OwnedArray<juce::PluginDescription> found;
            try {
                fmt->findAllTypesForFile(found, file.getFullPathName());
            } catch (...) {}

            if (!found.isEmpty()) {
                const juce::ScopedLock sl(listLock);
                for (auto* d : found) {
                    knownPlugins.addType(*d);
                    outFound.add(*d);
                }
                saveCache();
                ok = true;
                break;
            }
        }
    }

   #if JUCE_WINDOWS
    SetDllDirectoryW(nullptr);
   #endif
    prevCwd.setAsCurrentWorkingDirectory();
    return ok;
}

std::unique_ptr<juce::AudioPluginInstance> VstHostManager::createPluginInstance(
    const juce::PluginDescription& desc,
    double sampleRate,
    int blockSize,
    juce::String& errorOut) {
    if (BuiltInFxRegistry::isBuiltInDescription(desc)) {
        auto inst = BuiltInFxRegistry::createInstance(desc.fileOrIdentifier, sampleRate, blockSize);
        if (!inst)
            errorOut = "Dahili FX bulunamadi: " + desc.name;
        return inst;
    }

    auto prevCwd = juce::File::getCurrentWorkingDirectory();
    juce::File pluginFile(desc.fileOrIdentifier);
    auto parentDir = pluginFile.getParentDirectory();
    if (parentDir.isDirectory()) {
        parentDir.setAsCurrentWorkingDirectory();
       #if JUCE_WINDOWS
        SetDllDirectoryW(parentDir.getFullPathName().toWideCharPointer());
       #endif
    }
    auto inst = formatManager.createPluginInstance(desc, sampleRate, blockSize, errorOut);
   #if JUCE_WINDOWS
    SetDllDirectoryW(nullptr);
   #endif
    prevCwd.setAsCurrentWorkingDirectory();
    return inst;
}

std::unique_ptr<juce::AudioPluginInstance> VstHostManager::createPluginByIdentifier(
    const juce::String& fileOrIdentifier,
    double sampleRate,
    int blockSize,
    juce::String& errorOut) {
    if (BuiltInFxRegistry::isBuiltInIdentifier(fileOrIdentifier)) {
        auto inst = BuiltInFxRegistry::createInstance(fileOrIdentifier, sampleRate, blockSize);
        if (!inst)
            errorOut = "Dahili FX bulunamadi: " + fileOrIdentifier;
        return inst;
    }

    std::unique_ptr<juce::PluginDescription> desc;
    {
        const juce::ScopedLock sl(listLock);
        desc = knownPlugins.getTypeForIdentifierString(fileOrIdentifier);
        if (!desc)
            desc = knownPlugins.getTypeForFile(fileOrIdentifier);
    }
    if (desc)
        return createPluginInstance(*desc, sampleRate, blockSize, errorOut);

    if (juce::File::isAbsolutePath(fileOrIdentifier)) {
        juce::File f(fileOrIdentifier);
        if (f.exists()) {
            juce::Array<juce::PluginDescription> found;
            if (scanSingleFileOnMessageThread(f, found) && !found.isEmpty())
                return createPluginInstance(found[0], sampleRate, blockSize, errorOut);
        }
    }

    errorOut = "VST/VST3 eklentisi bulunamadi: " + fileOrIdentifier;
    return nullptr;
}

void VstHostManager::openPluginWindow(juce::AudioProcessor* processor, const juce::String& title) {
    if (!processor) return;

    auto it = openWindows.find(processor);
    if (it != openWindows.end() && it->second) {
        it->second->setVisible(true);
        it->second->toFront(true);
        return;
    }

    juce::AudioProcessorEditor* editor = processor->hasEditor()
        ? processor->createEditorIfNeeded()
        : new juce::GenericAudioProcessorEditor(*processor);

    if (!editor)
        return;

    std::weak_ptr<bool> weakAlive = aliveToken;
    auto win = std::make_unique<PluginEditorWindow>(title, editor, [this, weakAlive, processor]() {
        juce::MessageManager::callAsync([this, weakAlive, processor]() {
            if (!weakAlive.expired())
                closePluginWindow(processor);
        });
    });
    openWindows[processor] = std::move(win);
}

void VstHostManager::closePluginWindow(juce::AudioProcessor* processor) {
    openWindows.erase(processor);
}

void VstHostManager::closeAllPluginWindows() {
    openWindows.clear();
}

juce::Array<juce::PluginDescription> VstHostManager::getAllPluginsSnapshot() const {
    juce::Array<juce::PluginDescription> list = BuiltInFxRegistry::getAllDescriptions();
    const juce::ScopedLock sl(listLock);
    for (const auto& t : knownPlugins.getTypes())
        list.add(t);
    return list;
}

juce::Array<juce::PluginDescription> VstHostManager::getInstruments() const {
    juce::Array<juce::PluginDescription> list = BuiltInFxRegistry::getInstrumentDescriptions();
    const juce::ScopedLock sl(listLock);
    for (const auto& t : knownPlugins.getTypes()) {
        if (t.isInstrument)
            list.add(t);
    }
    return list;
}

juce::Array<juce::PluginDescription> VstHostManager::getEffects() const {
    juce::Array<juce::PluginDescription> list = BuiltInFxRegistry::getDescriptions();
    const juce::ScopedLock sl(listLock);
    for (const auto& t : knownPlugins.getTypes()) {
        if (!t.isInstrument)
            list.add(t);
    }
    return list;
}

} // namespace notate
