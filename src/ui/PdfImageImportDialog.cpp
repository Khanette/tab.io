#include "PdfImageImportDialog.h"

namespace notate {

PdfImageImportDialogComponent::PdfImageImportDialogComponent(
    std::function<void(const Song& importedSong, bool asNewTrack)> onImportCallback)
    : onImport(std::move(onImportCallback)) {

    browseBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.3f));
    browseBtn.onClick = [this]() { chooseFile(); };

    fileLabel.setText("Drop a Sheet Music or TAB PDF / PNG / JPG here, or click 'Choose PDF / Image...'", juce::dontSendNotification);
    fileLabel.setFont(juce::Font(12.5f, juce::Font::bold));
    fileLabel.setColour(juce::Label::textColourId, theme::textSecondary);

    sourceModeCombo.addItem("Auto (Sheet Music -> TAB or TAB)", 1);
    sourceModeCombo.addItem("Sheet Music (5-Line Staff -> TAB)", 2);
    sourceModeCombo.addItem("Tablature (6/4/7-Line TAB)", 3);
    sourceModeCombo.setSelectedId(1, juce::dontSendNotification);

    clefCombo.addItem("Guitar Treble (8vb)", 1);
    clefCombo.addItem("Concert Treble (Piano/Violin)", 2);
    clefCombo.addItem("Bass Clef (F)", 3);
    clefCombo.setSelectedId(1, juce::dontSendNotification);

    keySigCombo.addItem("C / Am (0)", 1);
    keySigCombo.addItem("G / Em (1#)", 2);
    keySigCombo.addItem("D / Bm (2#)", 3);
    keySigCombo.addItem("A / F#m (3#)", 4);
    keySigCombo.addItem("E / C#m (4#)", 5);
    keySigCombo.addItem("F / Dm (1b)", 6);
    keySigCombo.addItem("Bb / Gm (2b)", 7);
    keySigCombo.addItem("Eb / Cm (3b)", 8);
    keySigCombo.setSelectedId(1, juce::dontSendNotification);

    engineCombo.addItem("Offline OMR / OTR (Built-in, Free)", 1);
    engineCombo.addItem("AI Vision (Gemini API — High Accuracy)", 2);
    engineCombo.setSelectedId(1, juce::dontSendNotification);
    engineCombo.onChange = [this]() {
        bool ai = (engineCombo.getSelectedId() == 2);
        apiKeyEditor.setEnabled(ai);
        apiKeyLbl.setAlpha(ai ? 1.0f : 0.45f);
        sensSlider.setEnabled(!ai);
    };

    apiKeyEditor.setPasswordCharacter('*');
    apiKeyEditor.setTextToShowWhenEmpty("Paste Gemini API key (optional)...", theme::textSecondary);
    apiKeyEditor.setEnabled(false);
    apiKeyLbl.setAlpha(0.45f);
    loadSavedApiKey();

    stringsCombo.addItem("Auto Detect (6 / 4 / 7 Strings)", 1);
    stringsCombo.addItem("6-String Guitar", 2);
    stringsCombo.addItem("4-String Bass", 3);
    stringsCombo.addItem("7-String Guitar", 4);
    stringsCombo.setSelectedId(1, juce::dontSendNotification);

    startPageSlider.setSliderStyle(juce::Slider::IncDecButtons);
    startPageSlider.setRange(1, 50, 1);
    startPageSlider.setValue(1, juce::dontSendNotification);
    startPageSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 36, 22);

    endPageSlider.setSliderStyle(juce::Slider::IncDecButtons);
    endPageSlider.setRange(1, 50, 1);
    endPageSlider.setValue(4, juce::dontSendNotification);
    endPageSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 36, 22);

    tempoSlider.setSliderStyle(juce::Slider::IncDecButtons);
    tempoSlider.setRange(40, 260, 1);
    tempoSlider.setValue(120, juce::dontSendNotification);
    tempoSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 44, 22);

    timeSigCombo.addItem("4/4", 1);
    timeSigCombo.addItem("3/4", 2);
    timeSigCombo.addItem("6/8", 3);
    timeSigCombo.addItem("2/4", 4);
    timeSigCombo.addItem("5/4", 5);
    timeSigCombo.setSelectedId(1, juce::dontSendNotification);

    sensSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    sensSlider.setRange(-0.25, 0.25, 0.02);
    sensSlider.setValue(0.0, juce::dontSendNotification);
    sensSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 20);

    showOverlayToggle.setToggleState(true, juce::dontSendNotification);
    showOverlayToggle.onClick = [this]() { repaint(); };

    analyzeBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.25f));
    analyzeBtn.setEnabled(false);
    analyzeBtn.onClick = [this]() { runAnalysis(); };

    statusLabel.setFont(juce::Font(11.5f));
    statusLabel.setColour(juce::Label::textColourId, theme::accentCyan);
    statusLabel.setJustificationType(juce::Justification::topLeft);

    prevPageBtn.onClick = [this]() {
        if (currentPreviewPage > 0) { currentPreviewPage--; updatePageControls(); repaint(); }
    };
    nextPageBtn.onClick = [this]() {
        if (currentPreviewPage + 1 < static_cast<int>(lastResult.renderedPages.size())) {
            currentPreviewPage++; updatePageControls(); repaint();
        }
    };
    pageNumLabel.setJustificationType(juce::Justification::centred);
    pageNumLabel.setFont(juce::Font(12.0f, juce::Font::bold));

    importReplaceBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.35f));
    importReplaceBtn.setEnabled(false);
    importReplaceBtn.onClick = [this]() {
        if (lastResult.success && onImport) {
            onImport(lastResult.song, false);
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState(1);
        }
    };

    importTrackBtn.setColour(juce::TextButton::buttonColourId, theme::accentCyan.darker(0.45f));
    importTrackBtn.setEnabled(false);
    importTrackBtn.onClick = [this]() {
        if (lastResult.success && onImport) {
            onImport(lastResult.song, true);
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState(1);
        }
    };

    for (auto* c : std::initializer_list<juce::Component*>{
        &browseBtn, &fileLabel,
        &sourceModeLbl, &sourceModeCombo, &clefLbl, &clefCombo, &keySigCombo,
        &engineLbl, &engineCombo, &apiKeyLbl, &apiKeyEditor,
        &stringsLbl, &stringsCombo, &pagesLbl, &startPageSlider, &endPageSlider,
        &tempoLbl, &tempoSlider, &timeSigLbl, &timeSigCombo,
        &sensLbl, &sensSlider, &showOverlayToggle, &analyzeBtn, &statusLabel,
        &prevPageBtn, &pageNumLabel, &nextPageBtn, &importReplaceBtn, &importTrackBtn
    }) {
        addAndMakeVisible(c);
    }

    updatePageControls();
    setSize(1020, 720);
}

PdfImageImportDialogComponent::~PdfImageImportDialogComponent() {
    if (workerThread && workerThread->joinable())
        workerThread->join();
}

juce::File PdfImageImportDialogComponent::getApiKeyFile() const {
    auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    auto dir = appData.getChildFile("tab.io");
    if (!dir.exists())
        dir.createDirectory();
    auto keyFile = dir.getChildFile("gemini_key.txt");
    if (!keyFile.existsAsFile()) {
        auto legacyKey = appData.getChildFile("NotateIO").getChildFile("gemini_key.txt");
        if (legacyKey.existsAsFile())
            legacyKey.copyFileTo(keyFile);
    }
    return keyFile;
}

void PdfImageImportDialogComponent::loadSavedApiKey() {
    auto f = getApiKeyFile();
    if (f.existsAsFile())
        apiKeyEditor.setText(f.loadFileAsString().trim(), false);
}

void PdfImageImportDialogComponent::saveApiKey() {
    auto key = apiKeyEditor.getText().trim();
    if (key.isNotEmpty())
        getApiKeyFile().replaceWithText(key);
}

bool PdfImageImportDialogComponent::isInterestedInFileDrag(const juce::StringArray& files) {
    if (files.isEmpty()) return false;
    auto ext = juce::File(files[0]).getFileExtension().toLowerCase();
    return ext == ".pdf" || ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".gif";
}

void PdfImageImportDialogComponent::filesDropped(const juce::StringArray& files, int, int) {
    if (!files.isEmpty())
        loadSelectedFile(juce::File(files[0]));
}

void PdfImageImportDialogComponent::chooseFile() {
    fileChooser = std::make_unique<juce::FileChooser>(
        "Select Guitar Tab PDF or Image",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        "*.pdf;*.png;*.jpg;*.jpeg;*.bmp;*.gif");

    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile())
                loadSelectedFile(f);
        });
}

void PdfImageImportDialogComponent::loadSelectedFile(const juce::File& file) {
    selectedFile = file;
    fileLabel.setText(file.getFullPathName(), juce::dontSendNotification);
    fileLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    analyzeBtn.setEnabled(true);
    runAnalysis();
}

void PdfImageImportDialogComponent::runAnalysis() {
    if (analyzing.load() || !selectedFile.existsAsFile()) return;

    analyzing.store(true);
    analyzeBtn.setEnabled(false);
    importReplaceBtn.setEnabled(false);
    importTrackBtn.setEnabled(false);
    statusLabel.setColour(juce::Label::textColourId, theme::accentAmber);
    statusLabel.setText("Analyzing tab... Please wait...", juce::dontSendNotification);

    PdfImageTabImporter::Options opts;
    int smId = sourceModeCombo.getSelectedId();
    opts.sourceMode = (smId == 2) ? PdfImageTabImporter::SourceMode::SheetMusic
                    : ((smId == 3) ? PdfImageTabImporter::SourceMode::Tablature : PdfImageTabImporter::SourceMode::Auto);

    int clId = clefCombo.getSelectedId();
    opts.sheetClef = (clId == 2) ? PdfImageTabImporter::SheetClef::ConcertTreble
                   : ((clId == 3) ? PdfImageTabImporter::SheetClef::BassClef : PdfImageTabImporter::SheetClef::GuitarTreble8vb);

    static const int keyFifthsTable[] = { 0, 0, 1, 2, 3, 4, -1, -2, -3 };
    int ksId = std::clamp(keySigCombo.getSelectedId(), 1, 8);
    opts.keySignatureFifths = keyFifthsTable[ksId];

    int sId = stringsCombo.getSelectedId();
    opts.expectedStrings = (sId == 2) ? 6 : ((sId == 3) ? 4 : ((sId == 4) ? 7 : 0));
    opts.startPage = static_cast<int>(startPageSlider.getValue());
    opts.endPage = std::max(opts.startPage, static_cast<int>(endPageSlider.getValue()));
    opts.defaultTempo = tempoSlider.getValue();
    auto tsTxt = timeSigCombo.getText();
    opts.defaultTimeSigNum = std::max(1, tsTxt.upToFirstOccurrenceOf("/", false, false).getIntValue());
    opts.defaultTimeSigDen = std::max(1, tsTxt.fromFirstOccurrenceOf("/", false, false).getIntValue());
    opts.thresholdBias = static_cast<float>(sensSlider.getValue());
    opts.useAiVision = (engineCombo.getSelectedId() == 2);
    opts.geminiApiKey = apiKeyEditor.getText().trim();
    if (opts.useAiVision) saveApiKey();

    auto fileCopy = selectedFile;
    if (workerThread && workerThread->joinable())
        workerThread->join();

    juce::Component::SafePointer<PdfImageImportDialogComponent> safeThis(this);
    workerThread = std::make_unique<std::thread>([safeThis, fileCopy, opts]() {
        auto result = PdfImageTabImporter::analyzeFile(fileCopy, opts);
        juce::MessageManager::callAsync([safeThis, res = std::move(result)]() mutable {
            if (!safeThis) return;
            safeThis->lastResult = std::move(res);
            safeThis->currentPreviewPage = 0;
            safeThis->analyzing.store(false);
            safeThis->analyzeBtn.setEnabled(true);

            if (safeThis->lastResult.success) {
                safeThis->statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
                safeThis->statusLabel.setText(safeThis->lastResult.summary, juce::dontSendNotification);
                safeThis->importReplaceBtn.setEnabled(true);
                safeThis->importTrackBtn.setEnabled(true);
            } else {
                safeThis->statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
                safeThis->statusLabel.setText(safeThis->lastResult.errorMessage, juce::dontSendNotification);
            }
            safeThis->updatePageControls();
            safeThis->repaint();
        });
    });
}

void PdfImageImportDialogComponent::updatePageControls() {
    int count = static_cast<int>(lastResult.renderedPages.size());
    prevPageBtn.setEnabled(currentPreviewPage > 0);
    nextPageBtn.setEnabled(currentPreviewPage + 1 < count);
    if (count > 0)
        pageNumLabel.setText("Page " + juce::String(currentPreviewPage + 1) + " / " + juce::String(count), juce::dontSendNotification);
    else
        pageNumLabel.setText("No Preview", juce::dontSendNotification);
}

void PdfImageImportDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);

    // Preview canvas frame
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(previewArea.toFloat(), 6.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(previewArea.toFloat(), 6.0f, 1.0f);

    if (currentPreviewPage >= 0 && currentPreviewPage < static_cast<int>(lastResult.renderedPages.size())) {
        const auto& img = lastResult.renderedPages[static_cast<size_t>(currentPreviewPage)];
        if (img.isValid()) {
            auto inner = previewArea.reduced(8).toFloat();
            float scale = std::min(inner.getWidth() / static_cast<float>(img.getWidth()),
                                   inner.getHeight() / static_cast<float>(img.getHeight()));
            float dw = img.getWidth() * scale;
            float dh = img.getHeight() * scale;
            float ox = inner.getCentreX() - dw * 0.5f;
            float oy = inner.getCentreY() - dh * 0.5f;

            g.drawImage(img, juce::Rectangle<float>(ox, oy, dw, dh), juce::RectanglePlacement::stretchToFit);

            // Draw visual OTR detection overlays
            if (showOverlayToggle.getToggleState() && currentPreviewPage < static_cast<int>(lastResult.overlays.size())) {
                const auto& ov = lastResult.overlays[static_cast<size_t>(currentPreviewPage)];
                for (const auto& sys : ov.systems) {
                    float lx = ox + sys.xLeft * scale;
                    float rx = ox + sys.xRight * scale;
                    g.setColour(theme::accentGreen.withAlpha(0.70f));
                    for (int sy : sys.stringYs) {
                        float y = oy + sy * scale;
                        g.drawLine(lx, y, rx, y, 1.0f);
                    }
                    if (!sys.stringYs.empty()) {
                        float yt = oy + sys.stringYs.front() * scale;
                        float yb = oy + sys.stringYs.back() * scale;
                        g.setColour(theme::accentBlue.withAlpha(0.75f));
                        for (int bx : sys.barlineXs) {
                            float x = ox + bx * scale;
                            g.drawLine(x, yt - 3.0f, x, yb + 3.0f, 1.5f);
                        }
                    }
                }

                for (const auto& gl : ov.glyphs) {
                    auto r = juce::Rectangle<float>(
                        ox + gl.bounds.getX() * scale,
                        oy + gl.bounds.getY() * scale,
                        std::max(8.0f, gl.bounds.getWidth() * scale),
                        std::max(8.0f, gl.bounds.getHeight() * scale));
                    g.setColour(theme::accentCyan.withAlpha(0.28f));
                    g.fillRect(r);
                    g.setColour(theme::accentCyan);
                    g.drawRect(r, 1.0f);

                    g.setColour(juce::Colour(0xffdc2626));
                    g.setFont(juce::Font(9.5f, juce::Font::bold));
                    g.drawText(gl.text, static_cast<int>(r.getX() - 4), static_cast<int>(r.getY() - 10),
                               static_cast<int>(r.getWidth() + 8), 10, juce::Justification::centred);
                }
            }
        }
    } else {
        g.setColour(theme::textSecondary);
        g.setFont(juce::Font(14.0f));
        g.drawText("Drop a PDF / PNG / JPG Guitar Tab Here\n\nGreen lines = Detected TAB Strings\nBlue lines = Measure Barlines\nCyan boxes = Recognized Fret Numbers",
                   previewArea.reduced(24), juce::Justification::centred);
    }
}

void PdfImageImportDialogComponent::resized() {
    auto r = getLocalBounds().reduced(12);

    // Top bar
    auto topBar = r.removeFromTop(30);
    browseBtn.setBounds(topBar.removeFromLeft(165));
    topBar.removeFromLeft(10);
    fileLabel.setBounds(topBar);
    r.removeFromTop(10);

    // Bottom action bar
    auto botBar = r.removeFromBottom(32);
    importReplaceBtn.setBounds(botBar.removeFromRight(156)); botBar.removeFromRight(8);
    importTrackBtn.setBounds(botBar.removeFromRight(146));   botBar.removeFromRight(16);

    // Page navigation centered under preview
    prevPageBtn.setBounds(botBar.removeFromLeft(32)); botBar.removeFromLeft(4);
    pageNumLabel.setBounds(botBar.removeFromLeft(100)); botBar.removeFromLeft(4);
    nextPageBtn.setBounds(botBar.removeFromLeft(32));
    r.removeFromBottom(10);

    // Left settings column (292px)
    auto left = r.removeFromLeft(292);
    r.removeFromLeft(12);
    previewArea = r;

    auto field = [&](juce::Label& l, juce::Component& c, int h = 23) {
        l.setBounds(left.removeFromTop(17));
        c.setBounds(left.removeFromTop(h));
        left.removeFromTop(6);
    };

    field(sourceModeLbl, sourceModeCombo);

    clefLbl.setBounds(left.removeFromTop(17));
    auto ckRow = left.removeFromTop(23);
    clefCombo.setBounds(ckRow.removeFromLeft(166));
    ckRow.removeFromLeft(6);
    keySigCombo.setBounds(ckRow);
    left.removeFromTop(6);

    field(engineLbl, engineCombo);
    field(apiKeyLbl, apiKeyEditor);
    field(stringsLbl, stringsCombo);

    pagesLbl.setBounds(left.removeFromTop(17));
    auto pgRow = left.removeFromTop(23);
    startPageSlider.setBounds(pgRow.removeFromLeft(134));
    pgRow.removeFromLeft(10);
    endPageSlider.setBounds(pgRow.removeFromLeft(134));
    left.removeFromTop(6);

    auto ttRowLbl = left.removeFromTop(17);
    tempoLbl.setBounds(ttRowLbl.removeFromLeft(150));
    timeSigLbl.setBounds(ttRowLbl);
    auto ttRow = left.removeFromTop(23);
    tempoSlider.setBounds(ttRow.removeFromLeft(144));
    ttRow.removeFromLeft(8);
    timeSigCombo.setBounds(ttRow);
    left.removeFromTop(6);

    field(sensLbl, sensSlider);

    showOverlayToggle.setBounds(left.removeFromTop(22));
    left.removeFromTop(6);
    analyzeBtn.setBounds(left.removeFromTop(30));
    left.removeFromTop(8);
    statusLabel.setBounds(left);
}

} // namespace notate
