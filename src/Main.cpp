#include <juce_gui_extra/juce_gui_extra.h>
#include "BinaryData.h"
#include "audio/VstHostManager.h"
#include "model/PdfImageTabImporter.h"
#include "ui/MainComponent.h"

namespace notate {

class NotateApplication : public juce::JUCEApplication {
public:
    NotateApplication() = default;

    const juce::String getApplicationName() override    { return "tab.io"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise(const juce::String& commandLine) override {
        // Out-of-process single-plugin probe mode (runs safely on main STA COM thread with active message pump)
        auto args = juce::JUCEApplicationBase::getCommandLineParameterArray();
        if (args.size() >= 4 && args[0] == "--probe-plugin") {
            auto fmt = args[1];
            auto b1 = args[2];
            auto b2 = args[3];
            juce::MessageManager::callAsync([this, fmt, b1, b2]() {
                int rc = VstHostManager::runOutOfProcessProbe(fmt, b1, b2);
                setApplicationReturnValue(rc);
                quit();
            });
            return;
        }
        // Automated CLI test mode for PDF/Image Optical Tab Recognition
        if (args.size() >= 3 && args[0] == "--test-otr") {
            juce::File inFile(args[1]);
            juce::File outFile(args[2]);
            PdfImageTabImporter::Options opts;
            auto res = PdfImageTabImporter::analyzeFile(inFile, opts);
            juce::String report;
            report << "SUCCESS=" << (res.success ? "1" : "0") << "\n";
            report << "SUMMARY=" << res.summary << "\n";
            report << "ERROR=" << res.errorMessage << "\n";
            if (res.success && !res.song.tracks.empty()) {
                const auto& tr = res.song.tracks.front();
                for (size_t mi = 0; mi < tr.measures.size(); ++mi) {
                    report << "M" << static_cast<int>(mi + 1) << ": ";
                    for (const auto& b : tr.measures[mi].beats) {
                        report << "[";
                        for (size_t ni = 0; ni < b.notes.size(); ++ni) {
                            if (ni > 0) report << ",";
                            report << "s" << b.notes[ni].stringIndex << "=";
                            report << (b.notes[ni].isDead ? juce::String("X") : juce::String(b.notes[ni].fret));
                        }
                        report << "] ";
                    }
                    report << "\n";
                }
            }
            outFile.replaceWithText(report);
            setApplicationReturnValue(res.success ? 0 : 1);
            quit();
            return;
        }
        (void)commandLine;

        mainWindow = std::make_unique<MainWindow>(getApplicationName() + " - Guitar Tab & Real-Time VST/VST3 Studio");
    }

    void shutdown() override {
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override {
        if (mainWindow != nullptr) {
            if (auto* mc = dynamic_cast<MainComponent*>(mainWindow->getContentComponent())) {
                mc->requestQuitWithSavePrompt([this]() { quit(); });
                return;
            }
        }
        quit();
    }

    class MainWindow : public juce::DocumentWindow {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name, theme::bgDarkest, DocumentWindow::allButtons) {
            setUsingNativeTitleBar(true);
            auto iconImg = juce::ImageCache::getFromMemory(BinaryData::tab_io_icon_png, BinaryData::tab_io_icon_pngSize);
            if (iconImg.isValid())
                setIcon(iconImg);
            setContentOwned(new MainComponent(), true);
            setResizable(true, true);
            setResizeLimits(960, 620, 4096, 2160);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
            if (auto* peer = getPeer(); peer != nullptr && iconImg.isValid())
                peer->setIcon(iconImg);
        }

        void closeButtonPressed() override {
            JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

} // namespace notate

START_JUCE_APPLICATION(notate::NotateApplication)
