#include "WavExportDialog.h"
#include <cmath>

namespace notate {

static juce::String sanitizeFileName(const juce::String& raw) {
    juce::String s = juce::File::createLegalFileName(raw.trim());
    if (s.isEmpty())
        s = "tab_io_export";
    return s;
}

WavExportDialogComponent::WavExportDialogComponent(
    AudioEngine& engine,
    const Song& songRef,
    std::function<void(const juce::File&, const WavExportResult&)> onExportFinished)
    : audioEngine(engine),
      songSnapshot(songRef),
      finishedCallback(std::move(onExportFinished)) {

    titleLabel.setText(i18n::tr("Export Audio as WAV (VST Render)", "VST Sesini WAV Olarak Dışa Aktar"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(17.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(titleLabel);

    bool hasVst = audioEngine.hasAnyTrackInstrument();
    vstSummaryLabel.setText(buildVstSummaryText(), juce::dontSendNotification);
    vstSummaryLabel.setFont(juce::Font(12.0f));
    vstSummaryLabel.setColour(juce::Label::textColourId, hasVst ? theme::accentCyan : theme::accentAmber);
    vstSummaryLabel.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(vstSummaryLabel);

    auto styleCaption = [this](juce::Label& l, const juce::String& text) {
        l.setText(text, juce::dontSendNotification);
        l.setFont(juce::Font(12.5f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, theme::textSecondary);
        addAndMakeVisible(l);
    };

    styleCaption(fileLabel, i18n::tr("Output WAV File:", "Çıktı WAV Dosyası:"));
    auto defaultFile = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile(sanitizeFileName(songSnapshot.title) + ".wav");
    filePathEditor.setText(defaultFile.getFullPathName(), false);
    addAndMakeVisible(filePathEditor);

    browseBtn.setButtonText(i18n::tr("Browse...", "Gözat..."));
    browseBtn.onClick = [this]() { browseOutputFile(); };
    addAndMakeVisible(browseBtn);

    styleCaption(sampleRateLabel, i18n::tr("Sample Rate:", "Örnekleme Hızı:"));
    sampleRateCombo.addItem(i18n::tr("44100 Hz (CD Standard)", "44100 Hz (CD Standart)"), 44100);
    sampleRateCombo.addItem(i18n::tr("48000 Hz (Video / Studio)", "48000 Hz (Video / Stüdyo)"), 48000);
    sampleRateCombo.addItem(i18n::tr("88200 Hz (High)", "88200 Hz (Yüksek)"), 88200);
    sampleRateCombo.addItem("96000 Hz (Hi-Res)", 96000);
    int curSr = static_cast<int>(std::round(audioEngine.getCurrentSampleRate()));
    if (curSr == 48000 || curSr == 88200 || curSr == 96000)
        sampleRateCombo.setSelectedId(curSr, juce::dontSendNotification);
    else
        sampleRateCombo.setSelectedId(44100, juce::dontSendNotification);
    addAndMakeVisible(sampleRateCombo);

    styleCaption(bitDepthLabel, i18n::tr("Bit Depth:", "Bit Derinliği:"));
    bitDepthCombo.addItem("16-bit PCM (CD)", 16);
    bitDepthCombo.addItem(i18n::tr("24-bit PCM (Studio - Recommended)", "24-bit PCM (Stüdyo - Önerilen)"), 24);
    bitDepthCombo.addItem("32-bit IEEE Float (Mastering)", 32);
    bitDepthCombo.setSelectedId(24, juce::dontSendNotification);
    addAndMakeVisible(bitDepthCombo);

    styleCaption(modeLabel, i18n::tr("Render Mode:", "Render Modu:"));
    modeCombo.addItem(i18n::tr("Fast Offline Render (Recommended)", "Hızlı Offline Render (Önerilen)"), 1);
    modeCombo.addItem(i18n::tr("Real-Time 1x Render (Safe for heavy Kontakt DFD)", "Gerçek Zamanlı 1x Render (Ağır Kontakt DFD için güvenli)"), 2);
    modeCombo.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(modeCombo);

    styleCaption(rangeLabel, i18n::tr("Measure Range:", "Ölçü Aralığı:"));
    int totalM = std::max(1, songSnapshot.getMeasureCount());
    rangeCombo.addItem(i18n::tr("Full Song (Bar 1 - ", "Tüm Şarkı (Ölçü 1 - ") + juce::String(totalM) + ")", 1);
    rangeCombo.addItem(i18n::tr("Custom Measure Range", "Özel Ölçü Aralığı"), 2);
    rangeCombo.setSelectedId(1, juce::dontSendNotification);
    rangeCombo.onChange = [this]() {
        bool custom = (rangeCombo.getSelectedId() == 2);
        startMeasureSlider.setEnabled(custom && !isRendering.load());
        endMeasureSlider.setEnabled(custom && !isRendering.load());
    };
    addAndMakeVisible(rangeCombo);

    startMeasureSlider.setSliderStyle(juce::Slider::IncDecButtons);
    startMeasureSlider.setRange(1, totalM, 1);
    startMeasureSlider.setValue(1, juce::dontSendNotification);
    startMeasureSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 44, 24);
    startMeasureSlider.setEnabled(false);
    startMeasureSlider.onValueChange = [this]() {
        if (endMeasureSlider.getValue() < startMeasureSlider.getValue())
            endMeasureSlider.setValue(startMeasureSlider.getValue(), juce::dontSendNotification);
    };
    addAndMakeVisible(startMeasureSlider);

    rangeDashLabel.setText("-", juce::dontSendNotification);
    rangeDashLabel.setJustificationType(juce::Justification::centred);
    rangeDashLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(rangeDashLabel);

    endMeasureSlider.setSliderStyle(juce::Slider::IncDecButtons);
    endMeasureSlider.setRange(1, totalM, 1);
    endMeasureSlider.setValue(totalM, juce::dontSendNotification);
    endMeasureSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 44, 24);
    endMeasureSlider.setEnabled(false);
    endMeasureSlider.onValueChange = [this]() {
        if (startMeasureSlider.getValue() > endMeasureSlider.getValue())
            startMeasureSlider.setValue(endMeasureSlider.getValue(), juce::dontSendNotification);
    };
    addAndMakeVisible(endMeasureSlider);

    styleCaption(tailLabel, i18n::tr("Reverb / Decay Tail (sec):", "Kuyruk / Reverb Süresi (sn):"));
    tailSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    tailSlider.setRange(0.0, 10.0, 0.5);
    tailSlider.setValue(2.5, juce::dontSendNotification);
    tailSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 24);
    tailSlider.setTextValueSuffix(i18n::tr(" s", " sn"));
    addAndMakeVisible(tailSlider);

    normalizeToggle.setButtonText(i18n::tr("Normalize output peak (-0.5 dBFS)", "Ses seviyesini normalize et (-0.5 dB peak)"));
    normalizeToggle.setToggleState(false, juce::dontSendNotification);
    addAndMakeVisible(normalizeToggle);

    metronomeToggle.setButtonText(i18n::tr("Include metronome click in WAV", "Metronom tik sesini WAV dosyasına dahil et"));
    metronomeToggle.setToggleState(false, juce::dontSendNotification);
    addAndMakeVisible(metronomeToggle);

    progressBar.setPercentageDisplay(true);
    addAndMakeVisible(progressBar);

    statusLabel.setText(i18n::tr("Ready. Renders stereo WAV through all active VST instruments, FX chains, and track mixer.",
                                 "Hazır. Tüm aktif VST enstrümanlar, FX zinciri ve mikser ayarlarıyla stereo WAV oluşturulur."),
                        juce::dontSendNotification);
    statusLabel.setFont(juce::Font(12.0f));
    statusLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(statusLabel);

    exportBtn.setButtonText(i18n::tr("Export WAV", "WAV Olarak Dışa Aktar"));
    exportBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.32f));
    exportBtn.onClick = [this]() { startExport(); };
    addAndMakeVisible(exportBtn);

    revealBtn.setButtonText(i18n::tr("Show in Folder", "Klasörde Göster"));
    revealBtn.setEnabled(false);
    revealBtn.onClick = [this]() {
        if (lastExportedFile.existsAsFile())
            lastExportedFile.revealToUser();
    };
    addAndMakeVisible(revealBtn);

    closeBtn.setButtonText(i18n::tr("Close", "Kapat"));

    closeBtn.onClick = [this]() {
        if (isRendering.load()) {
            cancelExport();
        } else if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) {
            dw->exitModalState(0);
            dw->setVisible(false);
        }
    };
    addAndMakeVisible(closeBtn);

    setSize(590, 470);
}

WavExportDialogComponent::~WavExportDialogComponent() {
    stopTimer();
    cancelFlag.store(true, std::memory_order_relaxed);
    if (workerThread && workerThread->joinable())
        workerThread->join();
    workerThread.reset();
    if (audioEngine.isExportSessionActive())
        audioEngine.endWavExportSession();
}

juce::String WavExportDialogComponent::buildVstSummaryText() const {
    if (!audioEngine.hasAnyTrackInstrument()) {
        return i18n::tr("WARNING: No active VST/VST3 instrument is loaded on any track!\n"
                        "Load at least one VST instrument on the right panel to export audible WAV audio.",
                        "UYARI: Hiçbir kanalda aktif VST/VST3 enstrüman yüklü değil!\n"
                        "Sesli WAV elde etmek için önce sağ panelden en az bir kanala VST enstrüman yükleyin.");
    }

    bool anySolo = false;
    for (const auto& t : songSnapshot.tracks)
        if (t.soloed) { anySolo = true; break; }

    juce::StringArray lines;
    for (size_t i = 0; i < songSnapshot.tracks.size(); ++i) {
        const auto& tr = songSnapshot.tracks[i];
        int idx = static_cast<int>(i);
        juce::String inst = audioEngine.getTrackInstrumentName(idx);
        int fxCount = 0;
        for (int s = 0; s < 4; ++s)
            if (audioEngine.getTrackFxName(idx, s).isNotEmpty())
                fxCount++;
        bool audible = anySolo ? tr.soloed : !tr.muted;
        juce::String line = tr.name + ": " + (inst.isNotEmpty() ? inst : i18n::tr("(No VST)", "(VST yok)"));
        if (fxCount > 0) line += " + " + juce::String(fxCount) + " FX";
        if (!audible) line += i18n::tr(" [MUTED]", " [SESSİZ]");
        lines.add(line);
    }
    return i18n::tr("Active VST Chain: ", "Aktif VST Zinciri: ") + lines.joinIntoString("  |  ");
}

void WavExportDialogComponent::browseOutputFile() {
    juce::File current(filePathEditor.getText().trim());
    if (current == juce::File()) {
        current = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile(sanitizeFileName(songSnapshot.title) + ".wav");
    }

    fileChooser = std::make_unique<juce::FileChooser>(i18n::tr("Save WAV File", "WAV Dosyasını Kaydet"), current, "*.wav");
    fileChooser->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (!f.hasFileExtension(".wav"))
                f = f.withFileExtension(".wav");
            filePathEditor.setText(f.getFullPathName(), false);
        });
}

void WavExportDialogComponent::setControlsEnabled(bool enabled) {
    filePathEditor.setEnabled(enabled);
    browseBtn.setEnabled(enabled);
    sampleRateCombo.setEnabled(enabled);
    bitDepthCombo.setEnabled(enabled);
    modeCombo.setEnabled(enabled);
    rangeCombo.setEnabled(enabled);
    bool customRange = (rangeCombo.getSelectedId() == 2);
    startMeasureSlider.setEnabled(enabled && customRange);
    endMeasureSlider.setEnabled(enabled && customRange);
    tailSlider.setEnabled(enabled);
    normalizeToggle.setEnabled(enabled);
    metronomeToggle.setEnabled(enabled);
    exportBtn.setEnabled(enabled);
}

void WavExportDialogComponent::startExport() {
    if (isRendering.load()) return;

    juce::File outFile(filePathEditor.getText().trim());
    if (outFile == juce::File()) {
        statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
        statusLabel.setText(i18n::tr("Please choose a valid output .wav file path.", "Lütfen geçerli bir çıktı .wav dosya yolu seçin."), juce::dontSendNotification);
        return;
    }
    if (!outFile.hasFileExtension(".wav")) {
        outFile = outFile.withFileExtension(".wav");
        filePathEditor.setText(outFile.getFullPathName(), false);
    }

    WavExportOptions opts;
    opts.outputFile = outFile;
    opts.sampleRate = static_cast<double>(sampleRateCombo.getSelectedId());
    opts.bitDepth = bitDepthCombo.getSelectedId();
    opts.blockSize = 512;
    opts.tailSeconds = tailSlider.getValue();
    opts.normalizePeak = normalizeToggle.getToggleState();
    opts.includeMetronome = metronomeToggle.getToggleState();
    opts.realtimePacing = (modeCombo.getSelectedId() == 2);
    opts.useMeasureRange = (rangeCombo.getSelectedId() == 2);
    opts.startMeasure = static_cast<int>(startMeasureSlider.getValue()) - 1;
    opts.endMeasure = static_cast<int>(endMeasureSlider.getValue()) - 1;

    juce::String err;
    if (!audioEngine.beginWavExportSession(songSnapshot, opts, err)) {
        statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
        statusLabel.setText(i18n::tr("Start error: ", "Başlatma hatası: ") + err, juce::dontSendNotification);
        return;
    }

    cancelFlag.store(false, std::memory_order_relaxed);
    workerFinished.store(false, std::memory_order_relaxed);
    isRendering.store(true, std::memory_order_relaxed);
    atomicProgress.store(0.0, std::memory_order_relaxed);
    progressValue = 0.0;
    lastExportedFile = outFile;

    {
        const juce::ScopedLock sl(phaseLock);
        latestPhaseText = opts.realtimePacing
            ? i18n::tr("Real-time (1x) VST render started...", "Gerçek zamanlı (1x) VST kaydı başladı...")
            : i18n::tr("Rendering VST audio in fast offline mode...", "VST sesleri hızlı offline modda işleniyor...");
    }

    setControlsEnabled(false);
    revealBtn.setEnabled(false);
    closeBtn.setButtonText(i18n::tr("Cancel", "İptal Et"));
    statusLabel.setColour(juce::Label::textColourId, theme::accentCyan);
    statusLabel.setText(latestPhaseText, juce::dontSendNotification);

    workerThread = std::make_unique<std::thread>([this, opts]() {
        auto result = audioEngine.runWavExportWorker(
            opts,
            [this](double prog, const juce::String& phase) {
                atomicProgress.store(prog, std::memory_order_relaxed);
                const juce::ScopedLock sl(phaseLock);
                latestPhaseText = phase;
            },
            cancelFlag);

        {
            const juce::ScopedLock sl(phaseLock);
            latestResult = result;
        }
        workerFinished.store(true, std::memory_order_release);
    });

    startTimerHz(20);
}

void WavExportDialogComponent::cancelExport() {
    if (!isRendering.load()) return;
    cancelFlag.store(true, std::memory_order_relaxed);
    statusLabel.setColour(juce::Label::textColourId, theme::accentAmber);
    statusLabel.setText(i18n::tr("Cancelling...", "İptal ediliyor..."), juce::dontSendNotification);
}

void WavExportDialogComponent::timerCallback() {
    progressValue = atomicProgress.load(std::memory_order_relaxed);

    juce::String phase;
    {
        const juce::ScopedLock sl(phaseLock);
        phase = latestPhaseText;
    }

    if (!workerFinished.load(std::memory_order_acquire)) {
        if (phase.isNotEmpty() && !cancelFlag.load())
            statusLabel.setText(phase, juce::dontSendNotification);
        progressBar.repaint();
        return;
    }

    // Worker completed -> join & restore live audio safely on Message Thread
    stopTimer();
    if (workerThread && workerThread->joinable())
        workerThread->join();
    workerThread.reset();

    audioEngine.endWavExportSession();
    isRendering.store(false, std::memory_order_relaxed);
    setControlsEnabled(true);
    closeBtn.setButtonText(i18n::tr("Close", "Kapat"));

    WavExportResult res;
    {
        const juce::ScopedLock sl(phaseLock);
        res = latestResult;
    }

    if (res.cancelled) {
        progressValue = 0.0;
        statusLabel.setColour(juce::Label::textColourId, theme::accentAmber);
        statusLabel.setText(i18n::tr("WAV export cancelled.", "WAV dışa aktarma iptal edildi."), juce::dontSendNotification);
    } else if (res.success) {
        progressValue = 1.0;
        revealBtn.setEnabled(true);
        statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
        juce::String peakTxt = (res.peakLevelDb <= -95.0f)
            ? i18n::tr("-inf dB (Silent)", "-inf dB (Sessiz)")
            : (juce::String(res.peakLevelDb, 1) + " dBFS");
        statusLabel.setText(i18n::tr("Done! ", "Tamamlandı! ") + lastExportedFile.getFileName() +
                            " (" + juce::String(res.renderedSeconds, 1) + i18n::tr(" s, Peak: ", " sn, Tepe: ") + peakTxt + ")",
                            juce::dontSendNotification);
        if (finishedCallback)
            finishedCallback(lastExportedFile, res);
    } else {
        progressValue = 0.0;
        statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
        statusLabel.setText(i18n::tr("Error: ", "Hata: ") + res.errorMessage, juce::dontSendNotification);
    }

    progressBar.repaint();
}

void WavExportDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);

    // Subtle card around VST summary
    auto summaryBounds = vstSummaryLabel.getBounds().expanded(8, 5).toFloat();
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(summaryBounds, 6.0f);
    g.setColour(audioEngine.hasAnyTrackInstrument() ? theme::accentCyan.withAlpha(0.45f) : theme::accentAmber.withAlpha(0.75f));
    g.drawRoundedRectangle(summaryBounds, 6.0f, 1.0f);
}

void WavExportDialogComponent::resized() {
    auto r = getLocalBounds().reduced(18, 14);

    titleLabel.setBounds(r.removeFromTop(26));
    r.removeFromTop(8);

    vstSummaryLabel.setBounds(r.removeFromTop(42).reduced(8, 2));
    r.removeFromTop(14);

    auto row = [&](int h = 28) {
        auto line = r.removeFromTop(h);
        r.removeFromTop(8);
        return line;
    };

    {
        auto line = row();
        fileLabel.setBounds(line.removeFromLeft(160));
        browseBtn.setBounds(line.removeFromRight(84));
        line.removeFromRight(6);
        filePathEditor.setBounds(line);
    }
    {
        auto line = row();
        sampleRateLabel.setBounds(line.removeFromLeft(160));
        sampleRateCombo.setBounds(line);
    }
    {
        auto line = row();
        bitDepthLabel.setBounds(line.removeFromLeft(160));
        bitDepthCombo.setBounds(line);
    }
    {
        auto line = row();
        modeLabel.setBounds(line.removeFromLeft(160));
        modeCombo.setBounds(line);
    }
    {
        auto line = row();
        rangeLabel.setBounds(line.removeFromLeft(160));
        rangeCombo.setBounds(line.removeFromLeft(195));
        line.removeFromLeft(8);
        startMeasureSlider.setBounds(line.removeFromLeft(84));
        rangeDashLabel.setBounds(line.removeFromLeft(16));
        endMeasureSlider.setBounds(line.removeFromLeft(84));
    }
    {
        auto line = row();
        tailLabel.setBounds(line.removeFromLeft(160));
        tailSlider.setBounds(line);
    }

    normalizeToggle.setBounds(row(24));
    metronomeToggle.setBounds(row(24));

    r.removeFromTop(4);
    progressBar.setBounds(row(22));
    statusLabel.setBounds(row(24));

    auto footer = r.removeFromBottom(32);
    closeBtn.setBounds(footer.removeFromRight(92));
    footer.removeFromRight(8);
    revealBtn.setBounds(footer.removeFromRight(126));
    footer.removeFromRight(8);
    exportBtn.setBounds(footer.removeFromLeft(190));
}

} // namespace notate
