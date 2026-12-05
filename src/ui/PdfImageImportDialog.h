#pragma once

#include "../model/PdfImageTabImporter.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <thread>

namespace notate {

class PdfImageImportDialogComponent : public juce::Component,
                                      public juce::FileDragAndDropTarget {
public:
    PdfImageImportDialogComponent(std::function<void(const Song& importedSong, bool asNewTrack)> onImportCallback);
    ~PdfImageImportDialogComponent() override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void chooseFile();
    void loadSelectedFile(const juce::File& file);
    void runAnalysis();
    void updatePageControls();
    juce::File getApiKeyFile() const;
    void loadSavedApiKey();
    void saveApiKey();

    std::function<void(const Song&, bool)> onImport;

    juce::File selectedFile;
    PdfImageTabImporter::Result lastResult;
    int currentPreviewPage = 0;

    std::atomic<bool> analyzing { false };
    std::unique_ptr<std::thread> workerThread;
    std::unique_ptr<juce::FileChooser> fileChooser;

    // Top bar
    juce::TextButton browseBtn { "Choose PDF / Image..." };
    juce::Label fileLabel;

    // Left controls column
    juce::Label sourceModeLbl { {}, "Document Type:" };
    juce::ComboBox sourceModeCombo;

    juce::Label clefLbl { {}, "Sheet Clef & Key Signature:" };
    juce::ComboBox clefCombo;
    juce::ComboBox keySigCombo;

    juce::Label engineLbl { {}, "Recognition Engine:" };
    juce::ComboBox engineCombo;

    juce::Label apiKeyLbl { {}, "Gemini API Key (AI Mode):" };
    juce::TextEditor apiKeyEditor;

    juce::Label stringsLbl { {}, "Instrument Strings:" };
    juce::ComboBox stringsCombo;

    juce::Label pagesLbl { {}, "PDF Pages (From / To):" };
    juce::Slider startPageSlider;
    juce::Slider endPageSlider;

    juce::Label tempoLbl { {}, "Default Tempo (BPM):" };
    juce::Slider tempoSlider;

    juce::Label timeSigLbl { {}, "Default Time Signature:" };
    juce::ComboBox timeSigCombo;

    juce::Label sensLbl { {}, "Scan Sensitivity (Offline):" };
    juce::Slider sensSlider;

    juce::ToggleButton showOverlayToggle { "Show Detected Tab Overlay" };
    juce::TextButton analyzeBtn { "Analyze & Preview" };
    juce::Label statusLabel;

    // Preview controls & bottom import buttons
    juce::TextButton prevPageBtn { "<" };
    juce::Label pageNumLabel;
    juce::TextButton nextPageBtn { ">" };

    juce::TextButton importReplaceBtn { "Import as New Song" };
    juce::TextButton importTrackBtn { "Add as New Track" };

    juce::Rectangle<int> previewArea;
};

} // namespace notate
