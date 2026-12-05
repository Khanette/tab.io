#include "AiFillDialog.h"
#include <algorithm>

namespace notate {

AiFillDialogComponent::AiFillDialogComponent(HostBridge hostBridge)
    : host(std::move(hostBridge)) {

    titleLabel.setText(i18n::tr("Fill with AI - Smart Note Composer (Live Window)", "AI ile Doldur - Akıllı Nota Tamamlayıcı (Canlı Pencere)"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(16.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(titleLabel);

    contextSummaryLabel.setFont(juce::Font(12.0f));
    contextSummaryLabel.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(contextSummaryLabel);

    auto styleCaption = [this](juce::Label& l, const juce::String& text) {
        l.setText(text, juce::dontSendNotification);
        l.setFont(juce::Font(12.0f, juce::Font::bold));
        l.setColour(juce::Label::textColourId, theme::textSecondary);
        addAndMakeVisible(l);
    };

    styleCaption(providerLabel, i18n::tr("AI Engine:", "AI Motoru:"));
    providerCombo.addItem(i18n::tr("Offline Smart Composer (100% Free / Instant - Motif & Harmony)", "Offline Akıllı Besteci (%100 Ücretsiz / Anında - Motif & Armoni)"), 2);
    providerCombo.addItem(i18n::tr("Google Gemini Vision (API Key - Live Model List)", "Google Gemini Vision (API Key - Canlı Model Listesi)"), 1);
    providerCombo.addItem(i18n::tr("Local AI / OpenAI Compatible (Ollama, LM Studio, Groq)", "Yerel AI / OpenAI Uyumlu (Ollama, LM Studio, Groq)"), 3);
    providerCombo.setSelectedId(2, juce::dontSendNotification);
    providerCombo.onChange = [this]() { updateProviderControls(); };
    addAndMakeVisible(providerCombo);

    styleCaption(modeLabel, i18n::tr("Target Measures:", "Hedef Ölçüler:"));
    modeCombo.onChange = [this]() {
        hasRegenContext = false;
        regenBtn.setEnabled(false);
        updateModeControls();
    };
    addAndMakeVisible(modeCombo);

    startMeasureSlider.setSliderStyle(juce::Slider::IncDecButtons);
    startMeasureSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 40, 24);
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
    endMeasureSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 40, 24);
    endMeasureSlider.onValueChange = [this]() {
        if (startMeasureSlider.getValue() > endMeasureSlider.getValue())
            startMeasureSlider.setValue(endMeasureSlider.getValue(), juce::dontSendNotification);
    };
    addAndMakeVisible(endMeasureSlider);

    appendCountCombo.addItem(i18n::tr("+2 Bars", "+2 Ölçü"), 2);
    appendCountCombo.addItem(i18n::tr("+4 Bars", "+4 Ölçü"), 4);
    appendCountCombo.addItem(i18n::tr("+8 Bars", "+8 Ölçü"), 8);
    appendCountCombo.setSelectedId(4, juce::dontSendNotification);
    addAndMakeVisible(appendCountCombo);

    styleCaption(styleLabel, i18n::tr("Musical Style:", "Müzikal Stil:"));
    styleCombo.addItem(i18n::tr("Auto (Match Existing Motif & Style)", "Otomatik (Mevcut Stile & Motife Sadık)"), 1);
    styleCombo.addItem(i18n::tr("Rock / Metal Riff (Palm Mute & Power Chords)", "Rock / Metal Riff (Palm Mute & Power Chords)"), 2);
    styleCombo.addItem(i18n::tr("Melodic Lead / Solo (Bend, Slide, H/P, Vibrato)", "Melodik Lead / Solo (Bend, Slide, H/P, Vibrato)"), 3);
    styleCombo.addItem(i18n::tr("Clean Arpeggio / Chords (Let Ring)", "Temiz Arpej / Akor Geçişi (Let Ring)"), 4);
    styleCombo.addItem(i18n::tr("Funk / Rhythmic Groove (Dead Notes & Strum)", "Funk / Ritmik Groove (Dead Notes & Strum)"), 5);
    styleCombo.addItem(i18n::tr("Acoustic Fingerpicking", "Akustik Fingerpicking"), 6);
    styleCombo.addItem(i18n::tr("Bass Guitar Groove (Root + Passing Notes)", "Bas Gitar Groove (Kök + Geçiş Notaları)"), 7);
    styleCombo.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(styleCombo);

    styleCaption(promptLabel, i18n::tr("Custom Prompt (Optional):", "Özel Talimat (Opsiyonel):"));
    promptEditor.setMultiLine(true);
    promptEditor.setReturnKeyStartsNewLine(true);
    promptEditor.setTextToShowWhenEmpty(i18n::tr("e.g., Bridge measures 1 and 4 with a palm-muted transition and melodic turnaround...",
                                                 "Örn: Aradaki boş ölçüleri 1. ölçüdeki riff temasına sadık kalarak palm mute geçiş ve sonraki ölçüye bağlanan fill ile tamamla..."),
                                        theme::textSecondary.withAlpha(0.65f));
    addAndMakeVisible(promptEditor);

    styleCaption(modelLabel, "Gemini Model:");
    modelCombo.setEditableText(true);
    modelCombo.addItem("gemini-flash-latest", 1);
    modelCombo.addItem("gemini-flash-lite-latest", 2);
    modelCombo.addItem("gemini-2.5-flash-lite", 3);
    modelCombo.addItem("gemini-2.5-flash", 4);
    modelCombo.addItem("gemini-2.0-flash", 5);
    modelCombo.setText(AiTabComposer::loadSavedModelId(), juce::dontSendNotification);
    modelCombo.setTooltip(i18n::tr("Type any model ID or click 'Fetch Models' to query active models for your key",
                                   "Herhangi bir model adı yazabilir veya 'Modelleri Getir' ile hesabınızdaki aktif modelleri çekebilirsiniz"));
    addAndMakeVisible(modelCombo);

    fetchModelsBtn.setButtonText(i18n::tr("Fetch Models", "Modelleri Getir"));
    fetchModelsBtn.setTooltip(i18n::tr("Fetch live active Gemini models for your API key",
                                       "API anahtarınızın desteklediği güncel Gemini modellerini Google'dan canlı çeker"));
    fetchModelsBtn.onClick = [this]() { startFetchModels(); };
    addAndMakeVisible(fetchModelsBtn);

    styleCaption(endpointLabel, "Endpoint / Model:");
    endpointEditor.setText("http://localhost:11434/v1/chat/completions", false);
    endpointEditor.setTooltip("Ollama (http://localhost:11434/v1/chat/completions), LM Studio, or OpenAI-compatible URL");
    addAndMakeVisible(endpointEditor);

    customModelEditor.setText("llama3.1", false);
    customModelEditor.setTooltip("Model name (e.g., llama3.1, qwen2.5, mistral)");
    addAndMakeVisible(customModelEditor);

    styleCaption(creativityLabel, i18n::tr("Creativity:", "Yaratıcılık:"));
    creativitySlider.setSliderStyle(juce::Slider::LinearHorizontal);
    creativitySlider.setRange(0.15, 1.15, 0.05);
    creativitySlider.setValue(0.60, juce::dontSendNotification);
    creativitySlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 24);
    addAndMakeVisible(creativitySlider);

    visionToggle.setButtonText(i18n::tr("Send score image (Gemini Vision - reads written notes visually)",
                                        "Skor görselini gönder (Gemini Vision - yazılı notaları görerek tamamlar)"));
    tracksToggle.setButtonText(i18n::tr("Reference other tracks (match bass / rhythm harmony)",
                                        "Diğer kanalları referans al (bas / ritim armonisiyle uyumlu yaz)"));
    autoApplyToggle.setButtonText(i18n::tr("Auto-apply to tab when ready (you can edit freely while open)",
                                           "Oluşturulunca tab'a otomatik uygula (pencere açıkken düzenleyebilirsiniz)"));
    visionToggle.setToggleState(true, juce::dontSendNotification);
    tracksToggle.setToggleState(true, juce::dontSendNotification);
    autoApplyToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(visionToggle);
    addAndMakeVisible(tracksToggle);
    addAndMakeVisible(autoApplyToggle);

    styleCaption(apiKeyLabel, "API Key:");
    apiKeyEditor.setPasswordCharacter(0x2022);
    apiKeyEditor.setTextToShowWhenEmpty(i18n::tr("AIza... (Google AI Studio API key - saved automatically)",
                                                 "AIza... (Google AI Studio API anahtarınız - otomatik kaydedilir)"),
                                        theme::textSecondary.withAlpha(0.65f));
    apiKeyEditor.setText(AiTabComposer::loadSavedApiKey(), false);
    addAndMakeVisible(apiKeyEditor);

    resultBox.setMultiLine(true);
    resultBox.setReadOnly(true);
    resultBox.setScrollbarsShown(true);
    resultBox.setColour(juce::TextEditor::backgroundColourId, theme::bgDarkest.brighter(0.03f));
    resultBox.setText(i18n::tr("While this window is open you can freely edit the tab behind it, press Space or click 'Play' to audition the transition through your VST, and click 'Regenerate' for fresh variations.",
                               "Bu pencere açıkken arka plandaki tab'a tıklayıp düzenleyebilir, Space ile veya aşağıdaki 'Dinle' butonuyla geçişi anında dinleyip 'Tekrar Üret' ile yeni varyasyonlar deneyebilirsiniz."), false);
    addAndMakeVisible(resultBox);

    statusLabel.setText(i18n::tr("Ready (non-modal window: edit and play tab freely while open)",
                                 "Hazır (pencere açıkken tab'ı özgürce düzenleyip dinleyebilirsiniz)"), juce::dontSendNotification);
    statusLabel.setFont(juce::Font(11.8f));
    statusLabel.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(statusLabel);

    generateBtn.setButtonText(i18n::tr("Fill with AI", "AI ile Doldur"));
    generateBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff7c3aed));
    generateBtn.onClick = [this]() { startGeneration(false); };
    addAndMakeVisible(generateBtn);

    regenBtn.setButtonText(i18n::tr("Regenerate", "Tekrar Üret"));
    regenBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.20f));
    regenBtn.setEnabled(false);
    regenBtn.setTooltip(i18n::tr("Generate a new variation for the same gap from original context",
                                 "Aynı boşluk için orijinal bağlam üzerinden yeni bir müzik varyasyonu üretir"));
    regenBtn.onClick = [this]() { startGeneration(true); };
    addAndMakeVisible(regenBtn);

    playPreviewBtn.setButtonText(i18n::tr("Play", "Dinle"));
    playPreviewBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.28f));
    playPreviewBtn.setTooltip(i18n::tr("Play starting 1 bar before the filled region through your VST",
                                       "Doldurulan bölgeden 1 ölçü önce başlatıp geçişi gerçek zamanlı VST ile dinler"));
    playPreviewBtn.onClick = [this]() {
        if (host.isPlaying && host.isPlaying()) {
            if (host.stopPlayback) host.stopPlayback();
        } else if (host.playFromMeasure) {
            int startM = 0;
            if (!lastRunTargets.empty())
                startM = std::max(0, lastRunTargets.front() - 1);
            else if (modeCombo.getSelectedId() == 2)
                startM = std::max(0, static_cast<int>(startMeasureSlider.getValue()) - 2);
            else if (!detectedEmptyMeasures.empty())
                startM = std::max(0, detectedEmptyMeasures.front() - 1);
            host.playFromMeasure(startM);
        }
        updatePlayButtonState();
    };
    addAndMakeVisible(playPreviewBtn);

    undoBtn.setButtonText(i18n::tr("Undo", "Geri Al"));
    undoBtn.setTooltip(i18n::tr("Undo last AI fill (Ctrl+Z)", "Son AI doldurma işlemini geri al (Ctrl+Z)"));
    undoBtn.onClick = [this]() {
        if (host.undoLastEdit) host.undoLastEdit();
        refreshFromLiveSong(false);
        statusLabel.setColour(juce::Label::textColourId, theme::accentAmber);
        statusLabel.setText(i18n::tr("Last action undone.", "Son işlem geri alındı."), juce::dontSendNotification);
    };
    addAndMakeVisible(undoBtn);

    applyBtn.setButtonText(i18n::tr("Apply", "Uygula"));
    applyBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.30f));
    applyBtn.setEnabled(false);
    applyBtn.onClick = [this]() { applyLatestResult(); };
    addAndMakeVisible(applyBtn);

    closeBtn.setButtonText(i18n::tr("Close", "Kapat"));

    closeBtn.onClick = [this]() {
        if (host.closeWindow) host.closeWindow();
    };
    addAndMakeVisible(closeBtn);

    refreshFromLiveSong(true);
    updateProviderControls();
    startTimerHz(10); // Keeps Play/Stop button live-synced & polls background worker
    setSize(680, 620);
}

AiFillDialogComponent::~AiFillDialogComponent() {
    stopTimer();
    if (workerThread && workerThread->joinable())
        workerThread->join();
}

void AiFillDialogComponent::refreshFromLiveSong(bool syncRangeFromSelection) {
    if (!host.getLiveSong) return;
    const auto& song = host.getLiveSong();
    int totalM = std::max(1, song.getMeasureCount());

    if (host.getActiveTrackIndex)
        trackIndex = std::clamp(host.getActiveTrackIndex(), 0, std::max(0, static_cast<int>(song.tracks.size()) - 1));

    detectedEmptyMeasures.clear();
    if (!song.tracks.empty())
        detectedEmptyMeasures = AiTabComposer::findEmptyMeasures(song.tracks[static_cast<size_t>(trackIndex)]);

    int prevMode = modeCombo.getSelectedId();
    modeCombo.clear(juce::dontSendNotification);
    modeCombo.addItem(i18n::tr("Fill Empty Measures (", "Aradaki Boş Ölçüleri Doldur (") + juce::String(detectedEmptyMeasures.size()) + i18n::tr(" empty)", " boş ölçü)"), 1);
    modeCombo.addItem(i18n::tr("Selected / Custom Measure Range", "Seçili / Özel Ölçü Aralığı"), 2);
    modeCombo.addItem(i18n::tr("Append New Measures & Continue", "Sona Yeni Ölçü Ekle & Devamını Yaz"), 3);

    int selS = 0, selE = 0;
    bool hasSel = false;
    if (host.getSelectionRange)
        host.getSelectionRange(selS, selE, hasSel);

    startMeasureSlider.setRange(1, totalM, 1);
    endMeasureSlider.setRange(1, totalM, 1);

    if (syncRangeFromSelection) {
        int s1 = std::clamp(selS + 1, 1, totalM);
        int e1 = std::clamp(selE + 1, s1, totalM);
        startMeasureSlider.setValue(s1, juce::dontSendNotification);
        endMeasureSlider.setValue(e1, juce::dontSendNotification);

        if (hasSel && selE >= selS)
            modeCombo.setSelectedId(2, juce::dontSendNotification);
        else if (!detectedEmptyMeasures.empty())
            modeCombo.setSelectedId(1, juce::dontSendNotification);
        else
            modeCombo.setSelectedId(2, juce::dontSendNotification);
    } else {
        modeCombo.setSelectedId(prevMode >= 1 && prevMode <= 3 ? prevMode : 1, juce::dontSendNotification);
    }

    contextSummaryLabel.setText(buildContextSummary(), juce::dontSendNotification);
    contextSummaryLabel.setColour(juce::Label::textColourId,
        detectedEmptyMeasures.empty() ? theme::accentAmber : theme::accentCyan);
    updateModeControls();
}

juce::String AiFillDialogComponent::buildContextSummary() const {
    if (!host.getLiveSong) return {};
    const auto& song = host.getLiveSong();
    if (song.tracks.empty())
        return i18n::tr("No active track found.", "Aktif kanal bulunamadı.");

    const auto& tr = song.tracks[static_cast<size_t>(std::clamp(trackIndex, 0, static_cast<int>(song.tracks.size()) - 1))];
    juce::String s;
    s << i18n::tr("Active Track: ", "Aktif Kanal: ") << tr.name
      << " (" << tr.getStringCount() << i18n::tr(" strings, ", " tel, ")
      << tr.measures.size() << i18n::tr(" bars)", " ölçü)");
    if (!detectedEmptyMeasures.empty()) {
        juce::StringArray nums;
        for (size_t i = 0; i < detectedEmptyMeasures.size() && i < 12; ++i)
            nums.add(juce::String(detectedEmptyMeasures[i] + 1));
        if (detectedEmptyMeasures.size() > 12)
            nums.add("...");
        s << "\n" << i18n::tr("Empty Measures (", "Boş Ölçüler (") << detectedEmptyMeasures.size()
          << i18n::tr("): Bar ", "): Ölçü ") << nums.joinIntoString(", ");
    } else {
        s << "\n" << i18n::tr("No empty measures - use Selected Range, Append New Measures, or Regenerate.",
                              "Tamamen boş ölçü yok - Seçili Ölçü Aralığı veya 'Tekrar Üret' ile yeniden yazabilirsiniz.");
    }
    return s;
}

void AiFillDialogComponent::updateModeControls() {
    int mode = modeCombo.getSelectedId();
    bool busy = isGenerating.load() || isFetchingModels.load();
    bool showRange = (mode == 2);
    bool showAppend = (mode == 3);

    startMeasureSlider.setVisible(showRange);
    rangeDashLabel.setVisible(showRange);
    endMeasureSlider.setVisible(showRange);
    startMeasureSlider.setEnabled(showRange && !busy);
    endMeasureSlider.setEnabled(showRange && !busy);

    appendCountCombo.setVisible(showAppend);
    appendCountCombo.setEnabled(showAppend && !busy);
    resized();
}

void AiFillDialogComponent::updateProviderControls() {
    int p = providerCombo.getSelectedId();
    bool isGemini = (p == 1);
    bool isOffline = (p == 2);
    bool isCustom = (p == 3);

    modelLabel.setVisible(isGemini);
    modelCombo.setVisible(isGemini);
    fetchModelsBtn.setVisible(isGemini);
    visionToggle.setVisible(isGemini);

    endpointLabel.setVisible(isCustom);
    endpointEditor.setVisible(isCustom);
    customModelEditor.setVisible(isCustom);

    apiKeyLabel.setVisible(!isOffline);
    apiKeyEditor.setVisible(!isOffline);
    apiKeyLabel.setText(isGemini ? "Gemini API Key:" : "API Key (Opsiyonel):", juce::dontSendNotification);

    resized();
}

void AiFillDialogComponent::setControlsEnabled(bool enabled) {
    providerCombo.setEnabled(enabled);
    modeCombo.setEnabled(enabled);
    styleCombo.setEnabled(enabled);
    promptEditor.setEnabled(enabled);
    modelCombo.setEnabled(enabled);
    fetchModelsBtn.setEnabled(enabled);
    endpointEditor.setEnabled(enabled);
    customModelEditor.setEnabled(enabled);
    creativitySlider.setEnabled(enabled);
    visionToggle.setEnabled(enabled);
    tracksToggle.setEnabled(enabled);
    autoApplyToggle.setEnabled(enabled);
    apiKeyEditor.setEnabled(enabled);
    generateBtn.setEnabled(enabled);
    regenBtn.setEnabled(enabled && hasRegenContext);
    updateModeControls();
}

void AiFillDialogComponent::updatePlayButtonState() {
    bool playing = host.isPlaying && host.isPlaying();
    if (playing != lastPlayingState || playPreviewBtn.getButtonText().isEmpty()) {
        lastPlayingState = playing;
        playPreviewBtn.setButtonText(playing ? i18n::tr("Stop", "Durdur") : i18n::tr("Play", "Dinle"));
        playPreviewBtn.setColour(juce::TextButton::buttonColourId,
            playing ? theme::accentAmber.darker(0.20f) : theme::accentGreen.darker(0.28f));
    }
}

void AiFillDialogComponent::startFetchModels() {
    if (isGenerating.load() || isFetchingModels.load()) return;

    auto key = apiKeyEditor.getText().trim();
    if (key.isEmpty()) {
        statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
        statusLabel.setText(i18n::tr("Enter your Gemini API key first.", "Önce Gemini API anahtarınızı girin."), juce::dontSendNotification);
        return;
    }
    AiTabComposer::saveApiKey(key);

    isFetchingModels.store(true, std::memory_order_relaxed);
    fetchFinished.store(false, std::memory_order_release);
    setControlsEnabled(false);
    statusLabel.setColour(juce::Label::textColourId, theme::accentCyan);
    statusLabel.setText(i18n::tr("Fetching active models from Google AI Studio...", "Google AI Studio hesabınızdaki aktif modeller çekiliyor..."), juce::dontSendNotification);

    if (workerThread && workerThread->joinable())
        workerThread->join();

    workerThread = std::make_unique<std::thread>([this, key]() {
        juce::StringArray models;
        juce::String err;
        AiTabComposer::fetchGeminiModels(key, models, err);
        {
            const juce::ScopedLock sl(resultLock);
            fetchedModels = models;
            fetchError = err;
        }
        fetchFinished.store(true, std::memory_order_release);
    });
}

void AiFillDialogComponent::startGeneration(bool isRegenerate) {
    if (isGenerating.load() || isFetchingModels.load() || !host.getLiveSong) return;

    int provId = providerCombo.getSelectedId();
    auto key = apiKeyEditor.getText().trim();
    if (provId == 1 && key.isEmpty()) {
        statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
        statusLabel.setText(i18n::tr("Gemini API key is empty - enter a key or choose 'Offline Smart Composer' above.",
                                     "Gemini API anahtarı boş - anahtar girin veya üstten 'Offline Akıllı Besteci' seçin."), juce::dontSendNotification);
        return;
    }
    if (provId == 1 && key.isNotEmpty()) {
        AiTabComposer::saveApiKey(key);
        AiTabComposer::saveModelId(modelCombo.getText().trim());
    }

    Song workSong;
    std::vector<int> targets;

    if (isRegenerate && hasRegenContext && !lastRunTargets.empty()) {
        // Re-roll cleanly on the exact same pre-AI empty bars so Take 1 doesn't pollute Take 2!
        workSong = preAiSongBackup;
        pendingTargetTrack = lastRunTrackIndex;
        pendingAppendCount = 0; // Measures were already appended on Take 1 if mode 3
        targets = lastRunTargets;
    } else {
        const auto& liveSong = host.getLiveSong();
        if (liveSong.tracks.empty()) return;
        workSong = liveSong;
        pendingTargetTrack = host.getActiveTrackIndex
            ? std::clamp(host.getActiveTrackIndex(), 0, static_cast<int>(workSong.tracks.size()) - 1)
            : trackIndex;
        trackIndex = pendingTargetTrack;

        const int mode = modeCombo.getSelectedId();
        pendingAppendCount = 0;

        if (mode == 1) {
            targets = AiTabComposer::findEmptyMeasures(workSong.tracks[static_cast<size_t>(pendingTargetTrack)]);
            if (targets.empty()) {
                statusLabel.setColour(juce::Label::textColourId, theme::accentAmber);
                statusLabel.setText(i18n::tr("No empty measures found! Choose 'Selected Range' or 'Append New Measures'.",
                                             "Boş ölçü bulunamadı! 'Seçili Ölçü Aralığı' veya 'Sona Yeni Ölçü Ekle' modunu seçin."), juce::dontSendNotification);
                return;
            }
        } else if (mode == 2) {
            int s = static_cast<int>(startMeasureSlider.getValue()) - 1;
            int e = static_cast<int>(endMeasureSlider.getValue()) - 1;
            for (int m = s; m <= e; ++m)
                targets.push_back(m);
        } else {
            int addCount = std::max(1, appendCountCombo.getSelectedId());
            pendingAppendCount = addCount;
            int oldCount = workSong.getMeasureCount();
            int num = 4, den = 4;
            if (!workSong.tracks[static_cast<size_t>(pendingTargetTrack)].measures.empty()) {
                num = workSong.tracks[static_cast<size_t>(pendingTargetTrack)].measures.back().timeSigNumerator;
                den = workSong.tracks[static_cast<size_t>(pendingTargetTrack)].measures.back().timeSigDenominator;
            }
            for (int i = 0; i < addCount; ++i) {
                workSong.appendMeasure(num, den);
                targets.push_back(oldCount + i);
            }
        }

        // Save clean pre-AI context for future "Tekrar Uret" rolls
        preAiSongBackup = workSong;
        lastRunTrackIndex = pendingTargetTrack;
        lastRunAppendCount = pendingAppendCount;
        lastRunTargets = targets;
        hasRegenContext = true;
    }

    AiTabComposer::Options opts;
    opts.provider = (provId == 2) ? AiTabComposer::Provider::OfflineSmart
                  : ((provId == 3) ? AiTabComposer::Provider::OpenAiCompat
                                   : AiTabComposer::Provider::GeminiVision);
    opts.geminiApiKey = key;
    opts.modelId = modelCombo.getText().trim();
    if (opts.modelId.isEmpty()) opts.modelId = "gemini-flash-latest";
    opts.customEndpointUrl = endpointEditor.getText().trim();
    opts.customModelName = customModelEditor.getText().trim();
    opts.stylePreset = styleCombo.getText();
    opts.userPrompt = promptEditor.getText().trim();
    opts.temperature = creativitySlider.getValue();
    opts.includeScoreImage = visionToggle.getToggleState();
    opts.includeOtherTracksContext = tracksToggle.getToggleState();
    opts.trackIndex = pendingTargetTrack;
    opts.targetMeasures = targets;

    juce::Image liveSnap;
    if (opts.provider == AiTabComposer::Provider::GeminiVision && opts.includeScoreImage && host.captureScoreSnapshot)
        liveSnap = host.captureScoreSnapshot();

    isGenerating.store(true, std::memory_order_relaxed);
    workerFinished.store(false, std::memory_order_release);
    animTick = 0;
    setControlsEnabled(false);
    applyBtn.setEnabled(false);
    statusLabel.setColour(juce::Label::textColourId, theme::accentCyan);
    statusLabel.setText(i18n::tr("Analyzing notes and composing ", "Notalar analiz ediliyor ve ")
        + juce::String(targets.size()) + i18n::tr(" measure(s)...", " ölçü besteleniyor..."), juce::dontSendNotification);

    if (workerThread && workerThread->joinable())
        workerThread->join();

    workerThread = std::make_unique<std::thread>([this, workSong = std::move(workSong), liveSnap, opts]() {
        auto res = AiTabComposer::generateFill(workSong, liveSnap, opts);
        {
            const juce::ScopedLock sl(resultLock);
            latestResult = std::move(res);
        }
        workerFinished.store(true, std::memory_order_release);
    });
}

void AiFillDialogComponent::applyLatestResult() {
    AiTabComposer::Result res;
    {
        const juce::ScopedLock sl(resultLock);
        res = latestResult;
    }
    if (!res.success || res.filledMeasures.empty() || !host.applyMeasures)
        return;

    host.applyMeasures(pendingTargetTrack, pendingAppendCount, res.filledMeasures, res.summary);
    pendingAppendCount = 0; // Don't double-append if clicked again

    refreshFromLiveSong(false);
    applyBtn.setEnabled(false);
    regenBtn.setEnabled(hasRegenContext);
    statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
    statusLabel.setText(i18n::tr("Applied! Click 'Play' to audition, edit freely, or click 'Regenerate'.",
                                 "Uygulandı! 'Dinle' ile geçişi dinleyebilir, tab'ı düzenleyebilir veya 'Tekrar Üret' deneyebilirsiniz."), juce::dontSendNotification);
}

void AiFillDialogComponent::timerCallback() {
    updatePlayButtonState();

    if (isFetchingModels.load(std::memory_order_relaxed)) {
        if (!fetchFinished.load(std::memory_order_acquire))
            return;
        if (workerThread && workerThread->joinable())
            workerThread->join();
        workerThread.reset();
        isFetchingModels.store(false, std::memory_order_relaxed);
        setControlsEnabled(true);

        juce::StringArray models;
        juce::String err;
        {
            const juce::ScopedLock sl(resultLock);
            models = fetchedModels;
            err = fetchError;
        }

        if (models.isEmpty()) {
            statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
            statusLabel.setText(i18n::tr("Error: ", "Hata: ") + err, juce::dontSendNotification);
            resultBox.setText(i18n::tr("Failed to fetch models:\n", "Model listesi alınamadı:\n") + err, false);
        } else {
            modelCombo.clear(juce::dontSendNotification);
            for (int i = 0; i < models.size(); ++i)
                modelCombo.addItem(models[i], i + 1);
            modelCombo.setSelectedId(1, juce::dontSendNotification);
            AiTabComposer::saveModelId(models[0]);
            statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
            statusLabel.setText(juce::String(models.size()) + i18n::tr(" active models found: ", " aktif model bulundu: ") + models[0], juce::dontSendNotification);
            resultBox.setText(i18n::tr("Available models on your account (", "Hesabınızda kullanılabilir modeller (")
                + juce::String(models.size()) + "):\n" + models.joinIntoString("\n"), false);
        }
        return;
    }

    if (!isGenerating.load(std::memory_order_relaxed))
        return;

    if (!workerFinished.load(std::memory_order_acquire)) {
        animTick = (animTick + 1) % 4;
        juce::String dots;
        for (int i = 0; i < animTick; ++i) dots << ".";
        statusLabel.setText(i18n::tr("Composing notes", "Notalar besteleniyor") + dots, juce::dontSendNotification);
        return;
    }

    if (workerThread && workerThread->joinable())
        workerThread->join();
    workerThread.reset();

    isGenerating.store(false, std::memory_order_relaxed);
    setControlsEnabled(true);

    AiTabComposer::Result res;
    {
        const juce::ScopedLock sl(resultLock);
        res = latestResult;
    }

    if (!res.success) {
        statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
        statusLabel.setText(i18n::tr("Error: ", "Hata: ") + res.errorMessage, juce::dontSendNotification);
        resultBox.setText(i18n::tr("Error:\n", "Hata:\n") + res.errorMessage, false);
        applyBtn.setEnabled(false);
        return;
    }

    juce::String report;
    report << res.summary << "\n";
    if (res.musicalExplanation.isNotEmpty())
        report << i18n::tr("\nMusical Notes:\n", "\nMüzikal Açıklama:\n") << res.musicalExplanation << "\n";
    report << i18n::tr("\nGenerated Measures:\n", "\nOluşturulan Ölçüler:\n");
    for (const auto& [mIdx, meas] : res.filledMeasures) {
        int nCnt = 0;
        for (const auto& b : meas.beats) nCnt += static_cast<int>(b.notes.size());
        report << i18n::tr("  - Bar ", "  - Ölçü ") << (mIdx + 1)
               << " (" << meas.timeSigNumerator << "/" << meas.timeSigDenominator << "): "
               << meas.beats.size() << i18n::tr(" beats, ", " vuruş, ") << nCnt << i18n::tr(" notes", " nota")
               << " [" << juce::String(meas.getUsedQuarters(), 2) << "/" << juce::String(meas.getCapacityInQuarters(), 2) << "]\n";
    }
    resultBox.setText(report, false);
    regenBtn.setEnabled(hasRegenContext);

    if (autoApplyToggle.getToggleState()) {
        applyLatestResult();
    } else {
        applyBtn.setEnabled(true);
        statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
        statusLabel.setText(i18n::tr("Ready! Click 'Apply' to place notes and 'Play' to audition.",
                                     "Hazır! 'Uygula' ile tab'a yerleştirip 'Dinle' ile test edebilirsiniz."), juce::dontSendNotification);
    }
}

void AiFillDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);

    auto summaryBounds = contextSummaryLabel.getBounds().expanded(8, 5).toFloat();
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(summaryBounds, 6.0f);
    g.setColour(juce::Colour(0xff8b5cf6).withAlpha(0.65f));
    g.drawRoundedRectangle(summaryBounds, 6.0f, 1.0f);
}

void AiFillDialogComponent::resized() {
    auto r = getLocalBounds().reduced(16, 12);

    titleLabel.setBounds(r.removeFromTop(24));
    r.removeFromTop(8);

    contextSummaryLabel.setBounds(r.removeFromTop(40).reduced(8, 2));
    r.removeFromTop(12);

    auto row = [&](int h = 26) {
        auto line = r.removeFromTop(h);
        r.removeFromTop(6);
        return line;
    };

    {
        auto line = row();
        providerLabel.setBounds(line.removeFromLeft(145));
        providerCombo.setBounds(line);
    }
    {
        auto line = row();
        modeLabel.setBounds(line.removeFromLeft(145));
        int mode = modeCombo.getSelectedId();
        if (mode == 2) {
            modeCombo.setBounds(line.removeFromLeft(230));
            line.removeFromLeft(8);
            startMeasureSlider.setBounds(line.removeFromLeft(82));
            rangeDashLabel.setBounds(line.removeFromLeft(16));
            endMeasureSlider.setBounds(line.removeFromLeft(82));
        } else if (mode == 3) {
            modeCombo.setBounds(line.removeFromLeft(300));
            line.removeFromLeft(8);
            appendCountCombo.setBounds(line.removeFromLeft(96));
        } else {
            modeCombo.setBounds(line);
        }
    }
    {
        auto line = row();
        styleLabel.setBounds(line.removeFromLeft(145));
        styleCombo.setBounds(line);
    }
    {
        auto line = row(46);
        promptLabel.setBounds(line.removeFromLeft(145));
        promptEditor.setBounds(line);
    }

    int prov = providerCombo.getSelectedId();
    if (prov == 1) {
        auto line = row();
        modelLabel.setBounds(line.removeFromLeft(145));
        fetchModelsBtn.setBounds(line.removeFromRight(116));
        line.removeFromRight(6);
        modelCombo.setBounds(line);
    } else if (prov == 3) {
        auto line = row();
        endpointLabel.setBounds(line.removeFromLeft(145));
        customModelEditor.setBounds(line.removeFromRight(120));
        line.removeFromRight(6);
        endpointEditor.setBounds(line);
    }

    {
        auto line = row();
        creativityLabel.setBounds(line.removeFromLeft(145));
        creativitySlider.setBounds(line);
    }

    if (prov == 1)
        visionToggle.setBounds(row(21));
    tracksToggle.setBounds(row(21));
    autoApplyToggle.setBounds(row(21));

    if (prov != 2) {
        auto line = row();
        apiKeyLabel.setBounds(line.removeFromLeft(145));
        apiKeyEditor.setBounds(line);
    }

    auto footer = r.removeFromBottom(32);
    r.removeFromBottom(5);
    statusLabel.setBounds(r.removeFromBottom(20));
    r.removeFromBottom(5);
    resultBox.setBounds(r);

    generateBtn.setBounds(footer.removeFromLeft(118));
    footer.removeFromLeft(6);
    regenBtn.setBounds(footer.removeFromLeft(96));
    footer.removeFromLeft(6);
    playPreviewBtn.setBounds(footer.removeFromLeft(78));
    footer.removeFromLeft(6);
    undoBtn.setBounds(footer.removeFromLeft(76));
    footer.removeFromLeft(6);
    applyBtn.setBounds(footer.removeFromLeft(76));
    closeBtn.setBounds(footer.removeFromRight(72));
}

} // namespace notate
