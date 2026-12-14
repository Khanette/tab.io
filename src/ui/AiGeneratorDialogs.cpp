#include "AiGeneratorDialogs.h"
#include <algorithm>

namespace notate {

namespace {
void styleFieldLabel(juce::Label& l, const juce::String& text) {
    l.setText(text, juce::dontSendNotification);
    l.setFont(juce::Font(12.2f, juce::Font::bold));
    l.setColour(juce::Label::textColourId, theme::textPrimary.withAlpha(0.92f));
}

void populateSharedScaleCombo(juce::ComboBox& cb, bool oudFirst, int initialScaleIdx) {
    cb.clear(juce::dontSendNotification);
    const auto& lib = getScaleLibrary();
    auto addItemFor = [&](int idx) {
        juce::String lbl = i18n::isTurkish()
            ? juce::String::fromUTF8(lib[static_cast<size_t>(idx)].nameTr)
            : juce::String(lib[static_cast<size_t>(idx)].nameEn);
        cb.addItem(lbl, idx + 1);
    };

    if (oudFirst) {
        cb.addSectionHeading(i18n::tr("Turkish Makams / Oud", "Türk Makamları / Ud"));
        for (int i = 0; i < static_cast<int>(lib.size()); ++i)
            if (lib[static_cast<size_t>(i)].isMakam) addItemFor(i);
        cb.addSeparator();
    }

    cb.addSectionHeading(i18n::tr("Western Scales & Modes", "Batı Dizileri & Modlar"));
    for (int i = 0; i < static_cast<int>(lib.size()); ++i)
        if (!lib[static_cast<size_t>(i)].isMakam && lib[static_cast<size_t>(i)].noteCount < 12) addItemFor(i);

    if (!oudFirst) {
        cb.addSeparator();
        cb.addSectionHeading(i18n::tr("Turkish Makams / Oud", "Türk Makamları / Ud"));
        for (int i = 0; i < static_cast<int>(lib.size()); ++i)
            if (lib[static_cast<size_t>(i)].isMakam) addItemFor(i);
    }

    int clamped = std::clamp(initialScaleIdx, 0, static_cast<int>(lib.size()) - 1);
    if (cb.indexOfItemId(clamped + 1) >= 0) {
        cb.setSelectedId(clamped + 1, juce::dontSendNotification);
    } else {
        int fallbackIdx = oudFirst ? 26 : 1; // Hicaz for Oud, Natural Minor otherwise
        if (cb.indexOfItemId(fallbackIdx + 1) >= 0)
            cb.setSelectedId(fallbackIdx + 1, juce::dontSendNotification);
        else if (cb.getNumItems() > 0)
            cb.setSelectedItemIndex(0, juce::dontSendNotification);
    }
}

void populateSharedProviderAndModel(juce::ComboBox& providerCombo,
                                    juce::ComboBox& modelCombo,
                                    juce::TextEditor& apiKeyEditor,
                                    juce::TextEditor& endpointEditor,
                                    juce::TextEditor& customModelEditor) {
    providerCombo.addItem(i18n::tr("Offline Smart Music Engine (Free & Instant)", "Offline Akıllı Müzik Motoru (Ücretsiz & Anında)"), 1);
    providerCombo.addItem(i18n::tr("Google Gemini AI (API Key)", "Google Gemini AI (API Anahtarı)"), 2);
    providerCombo.addItem(i18n::tr("Local Ollama / OpenAI-Compatible", "Yerel Ollama / OpenAI Uyumlu"), 3);

    auto savedKey = AiTabComposer::loadSavedApiKey();
    providerCombo.setSelectedId(savedKey.isNotEmpty() ? 2 : 1, juce::dontSendNotification);

    modelCombo.setEditableText(true);
    modelCombo.addItem("gemini-flash-latest", 1);
    modelCombo.addItem("gemini-2.5-flash", 2);
    modelCombo.addItem("gemini-2.5-flash-lite", 3);
    modelCombo.addItem("gemini-2.5-pro", 4);
    modelCombo.setText(AiTabComposer::loadSavedModelId(), juce::dontSendNotification);

    apiKeyEditor.setPasswordCharacter(0x2022);
    apiKeyEditor.setText(savedKey, false);
    apiKeyEditor.setTextToShowWhenEmpty(i18n::tr("Paste Google Gemini API key...", "Google Gemini API anahtarınızı yapıştırın..."), theme::textSecondary);

    endpointEditor.setText("http://localhost:11434/v1/chat/completions", false);
    customModelEditor.setText("llama3.1", false);
}
} // namespace

// ============================================================================
// AiRiffDialogComponent
// ============================================================================
AiRiffDialogComponent::AiRiffDialogComponent(AiGenHostBridge hostBridge)
    : host(std::move(hostBridge)) {
    setSize(620, 625);

    const auto& song = host.getLiveSong();
    trackIndex = std::clamp(host.getActiveTrackIndex(), 0, std::max(0, static_cast<int>(song.tracks.size()) - 1));

    titleLabel.setText(i18n::tr("AI Riff Generator (Guitar / Bass / Oud)", "AI Riff Üretici (Gitar / Bas / Ud)"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(17.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(titleLabel);

    trackInfoBadge.setFont(juce::Font(12.2f, juce::Font::bold));
    trackInfoBadge.setColour(juce::Label::textColourId, theme::accentCyan);
    addAndMakeVisible(trackInfoBadge);

    styleFieldLabel(providerLbl, i18n::tr("AI Engine:", "AI Motoru:"));
    addAndMakeVisible(providerLbl);
    populateSharedProviderAndModel(providerCombo, modelCombo, apiKeyEditor, endpointEditor, customModelEditor);
    providerCombo.onChange = [this]() { updateProviderControls(); };
    addAndMakeVisible(providerCombo);

    styleFieldLabel(keyScaleLbl, i18n::tr("Key & Scale / Makam:", "Ton & Dizi / Makam:"));
    addAndMakeVisible(keyScaleLbl);
    for (int pc = 0; pc < 12; ++pc)
        keyCombo.addItem(pitchClassKeyDisplay(pc), pc + 1);
    keyCombo.setSelectedId(((song.scaleRootPc % 12) + 12) % 12 + 1, juce::dontSendNotification);
    addAndMakeVisible(keyCombo);
    addAndMakeVisible(scaleCombo);

    styleFieldLabel(styleLbl, i18n::tr("Riff Style:", "Riff Stili:"));
    addAndMakeVisible(styleLbl);
    addAndMakeVisible(styleCombo);

    styleFieldLabel(densityLbl, i18n::tr("Rhythm Density:", "Ritim Yoğunluğu:"));
    addAndMakeVisible(densityLbl);
    densityCombo.addItem(i18n::tr("Sparse / Groovy (Breathing Space)", "Seyrek / Groove (Nefes Alan)"), 1);
    densityCombo.addItem(i18n::tr("Balanced (8th Note Riff)", "Dengeli (8'lik Riff)"), 2);
    densityCombo.addItem(i18n::tr("Dense / Fast (16th Note / Technical)", "Yoğun / Hızlı (16'lık / Teknik)"), 3);
    densityCombo.setSelectedId(2, juce::dontSendNotification);
    addAndMakeVisible(densityCombo);

    styleFieldLabel(rangeLbl, i18n::tr("Target Measures:", "Hedef Ölçüler:"));
    addAndMakeVisible(rangeLbl);
    rangeModeCombo.addItem(i18n::tr("Replace Bar Range", "Ölçü Aralığına Yaz"), 1);
    rangeModeCombo.addItem(i18n::tr("Append New Measures at End", "Sona Yeni Ölçü Ekle"), 2);
    int selS = 0, selE = 0; bool hasSel = false;
    host.getSelectionRange(selS, selE, hasSel);
    int maxBar = std::max(1, song.getMeasureCount());
    rangeModeCombo.setSelectedId(1, juce::dontSendNotification);
    rangeModeCombo.onChange = [this]() { updateRangeAndCompanionSummary(); };
    addAndMakeVisible(rangeModeCombo);

    startBarSlider.setSliderStyle(juce::Slider::IncDecButtons);
    startBarSlider.setRange(1, maxBar, 1);
    startBarSlider.setValue(std::clamp(selS + 1, 1, maxBar), juce::dontSendNotification);
    startBarSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 38, 22);
    startBarSlider.onValueChange = [this]() {
        if (endBarSlider.getValue() < startBarSlider.getValue())
            endBarSlider.setValue(startBarSlider.getValue(), juce::dontSendNotification);
        updateRangeAndCompanionSummary();
    };
    addAndMakeVisible(startBarSlider);

    dashLbl.setText("-", juce::dontSendNotification);
    dashLbl.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(dashLbl);

    endBarSlider.setSliderStyle(juce::Slider::IncDecButtons);
    endBarSlider.setRange(1, maxBar, 1);
    int defaultEnd = hasSel ? (selE + 1) : std::min(maxBar, selS + 4);
    endBarSlider.setValue(std::clamp(defaultEnd, 1, maxBar), juce::dontSendNotification);
    endBarSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 38, 22);
    endBarSlider.onValueChange = [this]() {
        if (startBarSlider.getValue() > endBarSlider.getValue())
            startBarSlider.setValue(endBarSlider.getValue(), juce::dontSendNotification);
        updateRangeAndCompanionSummary();
    };
    addAndMakeVisible(endBarSlider);

    appendCountCombo.addItem(i18n::tr("+2 Bars", "+2 Ölçü"), 2);
    appendCountCombo.addItem(i18n::tr("+4 Bars", "+4 Ölçü"), 4);
    appendCountCombo.addItem(i18n::tr("+8 Bars", "+8 Ölçü"), 8);
    appendCountCombo.setSelectedId(4, juce::dontSendNotification);
    addAndMakeVisible(appendCountCombo);

    followCompanionToggle.setButtonText(i18n::tr("Follow chords & rhythm from other tracks (e.g. Bass follows Guitar/Drums)",
                                                 "Diğer kanallardaki akor & ritmi takip et (ör. Bas, Gitar/Davula uysun)"));
    followCompanionToggle.setToggleState(true, juce::dontSendNotification);
    followCompanionToggle.onClick = [this]() { updateRangeAndCompanionSummary(); };
    addAndMakeVisible(followCompanionToggle);

    companionBadge.setFont(juce::Font(11.8f, juce::Font::bold));
    companionBadge.setColour(juce::Label::textColourId, theme::accentAmber);
    addAndMakeVisible(companionBadge);

    syncScaleToggle.setButtonText(i18n::tr("Show selected scale on fretboard", "Seçilen diziyi klavyede göster"));
    syncScaleToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(syncScaleToggle);

    styleFieldLabel(promptLbl, i18n::tr("Extra Direction (Optional):", "Ek Yönlendirme (İsteğe Bağlı):"));
    addAndMakeVisible(promptLbl);
    promptEditor.setMultiLine(false);
    promptEditor.setTextToShowWhenEmpty(i18n::tr("e.g. punchy syncopated bassline with slides, or Hicaz oud intro...",
                                                 "ör. kaydırmalı groove bas yürüyüşü, ya da Hicaz ud girişi..."), theme::textSecondary);
    addAndMakeVisible(promptEditor);

    styleFieldLabel(modelLbl, i18n::tr("Gemini Model:", "Gemini Modeli:"));
    addAndMakeVisible(modelLbl);
    addAndMakeVisible(modelCombo);

    fetchModelsBtn.setButtonText(i18n::tr("Fetch Models", "Modelleri Getir"));
    fetchModelsBtn.onClick = [this]() { startFetchModels(); };
    addAndMakeVisible(fetchModelsBtn);

    styleFieldLabel(endpointLbl, i18n::tr("Endpoint / Model:", "Endpoint / Model:"));
    addAndMakeVisible(endpointLbl);
    addAndMakeVisible(endpointEditor);
    addAndMakeVisible(customModelEditor);

    styleFieldLabel(apiKeyLbl, i18n::tr("Gemini API Key:", "Gemini API Anahtarı:"));
    addAndMakeVisible(apiKeyLbl);
    addAndMakeVisible(apiKeyEditor);

    resultBox.setMultiLine(true, true);
    resultBox.setReadOnly(true);
    resultBox.setFont(juce::Font(12.2f));
    resultBox.setColour(juce::TextEditor::backgroundColourId, theme::bgDarkest);
    resultBox.setColour(juce::TextEditor::textColourId, theme::textPrimary);
    resultBox.setText(i18n::tr("Pick a Key & Scale/Makam and click 'Generate Riff'. If other tracks have notes or chords, this track will automatically lock to their harmony!",
                               "Bir Ton ve Dizi/Makam seçip 'Riff Üret' butonuna basın. Diğer kanallarda akor veya notalar varsa üretilen riff otomatik olarak onlara uyumlu hazırlanır!"));
    addAndMakeVisible(resultBox);

    statusLabel.setFont(juce::Font(12.0f, juce::Font::bold));
    statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
    addAndMakeVisible(statusLabel);

    generateBtn.setButtonText(i18n::tr("Generate Riff", "Riff Üret"));
    generateBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue);
    generateBtn.onClick = [this]() { startGeneration(false); };
    addAndMakeVisible(generateBtn);

    regenBtn.setButtonText(i18n::tr("Regenerate", "Tekrar Üret"));
    regenBtn.setEnabled(false);
    regenBtn.onClick = [this]() { startGeneration(true); };
    addAndMakeVisible(regenBtn);

    playBtn.setButtonText(i18n::tr("Play", "Çal"));
    playBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.35f));
    playBtn.onClick = [this]() {
        if (host.isPlaying && host.isPlaying()) {
            if (host.stopPlayback) host.stopPlayback();
        } else if (host.playFromMeasure) {
            int startM = !lastRunTargets.empty() ? lastRunTargets.front() : (static_cast<int>(startBarSlider.getValue()) - 1);
            host.playFromMeasure(std::max(0, startM));
        }
        updatePlayButtonState();
    };
    addAndMakeVisible(playBtn);

    undoBtn.setButtonText(i18n::tr("Undo", "Geri Al"));
    undoBtn.onClick = [this]() {
        if (host.undoLastEdit) host.undoLastEdit();
        statusLabel.setText(i18n::tr("Undid last edit.", "Son işlem geri alındı."), juce::dontSendNotification);
    };
    addAndMakeVisible(undoBtn);

    closeBtn.setButtonText(i18n::tr("Close", "Kapat"));
    closeBtn.onClick = [this]() {
        if (host.closeWindow) host.closeWindow();
        else if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState(0);
    };
    addAndMakeVisible(closeBtn);

    populateScaleAndStyleCombos();
    updateProviderControls();
    updateRangeAndCompanionSummary();
    startTimerHz(15);
}

AiRiffDialogComponent::~AiRiffDialogComponent() {
    stopTimer();
    if (workerThread && workerThread->joinable())
        workerThread->join();
}

void AiRiffDialogComponent::populateScaleAndStyleCombos() {
    const auto& song = host.getLiveSong();
    const auto& tr = song.tracks[static_cast<size_t>(trackIndex)];
    bool isOud = tr.isOud;
    bool isBass = (tr.clef == ClefType::Bass);

    juce::String instBadge = isOud ? i18n::tr("OUD (Fretless)", "UD (Perdesiz)")
        : (isBass ? i18n::tr("BASS GUITAR", "BAS GİTAR") : i18n::tr("GUITAR", "GİTAR"));
    trackInfoBadge.setText(i18n::tr("Active Track: ", "Aktif Kanal: ") + tr.name + "  [" + instBadge + "]  |  "
                           + juce::String(song.tempo, 0) + " BPM", juce::dontSendNotification);

    int initScale = song.scaleEnabled ? song.scaleIndex : (isOud ? 26 : 1); // Hicaz for Oud, Natural Minor for Guitar/Bass
    populateSharedScaleCombo(scaleCombo, isOud, initScale);

    styleCombo.clear(juce::dontSendNotification);
    if (isOud) {
        styleCombo.addItem(i18n::tr("Traditional Oud Melodic / Taksim", "Geleneksel Ud Ezgisi / Taksim"), 1);
        styleCombo.addItem(i18n::tr("Rhythmic Anatolian / Folk Oud", "Ritmik Anadolu / Halk Müziği Udu"), 2);
        styleCombo.addItem(i18n::tr("Modern Oriental / Fusion Oud", "Modern Oryantal / Fusion Ud"), 3);
        styleCombo.addItem(i18n::tr("Counter-Melody (Follow Companion Chords)", "Karşı Melodi (Diğer Kanallara Eşlik)"), 4);
    } else if (isBass) {
        styleCombo.addItem(i18n::tr("Rock / Picked Bass Groove", "Rock / Penalı Bas Groove"), 1);
        styleCombo.addItem(i18n::tr("Metal / Chug & Gallop Bass", "Metal / Chug & Gallop Bas"), 2);
        styleCombo.addItem(i18n::tr("Funk / Syncopated Slap Groove", "Funk / Senkoplu Groove Bas"), 3);
        styleCombo.addItem(i18n::tr("Melodic / Walking Bassline", "Melodik / Walking Bas Yürüyüşü"), 4);
        styleCombo.addItem(i18n::tr("Anatolian / Makam Bass", "Anadolu / Makam Bas"), 5);
    } else {
        styleCombo.addItem(i18n::tr("Rock / Classic Riff", "Rock / Klasik Riff"), 1);
        styleCombo.addItem(i18n::tr("Metal / Djent Palm-Mute Chug", "Metal / Djent Palm-Mute Riff"), 2);
        styleCombo.addItem(i18n::tr("Blues / Pentatonic Groove", "Blues / Pentatonik Groove"), 3);
        styleCombo.addItem(i18n::tr("Melodic Lead / Hook", "Melodik Lead / Solo Riff"), 4);
        styleCombo.addItem(i18n::tr("Funk / Syncopated Riff", "Funk / Senkoplu Riff"), 5);
        styleCombo.addItem(i18n::tr("Anatolian / Oriental Rock", "Anadolu / Oryantal Rock"), 6);
        styleCombo.addItem(i18n::tr("Arpeggio / Atmospheric", "Arpej / Atmosferik"), 7);
    }
    styleCombo.setSelectedId(1, juce::dontSendNotification);
}

void AiRiffDialogComponent::updateProviderControls() {
    int pid = providerCombo.getSelectedId();
    bool isGemini = (pid == 2);
    bool isOllama = (pid == 3);

    modelLbl.setVisible(isGemini);
    modelCombo.setVisible(isGemini);
    fetchModelsBtn.setVisible(isGemini);
    apiKeyLbl.setVisible(isGemini || isOllama);
    apiKeyEditor.setVisible(isGemini || isOllama);
    endpointLbl.setVisible(isOllama);
    endpointEditor.setVisible(isOllama);
    customModelEditor.setVisible(isOllama);
    resized();
}

std::vector<int> AiRiffDialogComponent::resolveTargetMeasures(int& outAppendCount) const {
    const auto& song = host.getLiveSong();
    int curCount = std::max(1, song.getMeasureCount());
    std::vector<int> targets;
    if (rangeModeCombo.getSelectedId() == 2) {
        outAppendCount = std::max(1, appendCountCombo.getSelectedId());
        for (int i = 0; i < outAppendCount; ++i)
            targets.push_back(curCount + i);
    } else {
        outAppendCount = 0;
        int s = std::clamp(static_cast<int>(startBarSlider.getValue()) - 1, 0, curCount - 1);
        int e = std::clamp(static_cast<int>(endBarSlider.getValue()) - 1, s, curCount - 1);
        for (int m = s; m <= e; ++m)
            targets.push_back(m);
    }
    return targets;
}

void AiRiffDialogComponent::updateRangeAndCompanionSummary() {
    bool isAppend = (rangeModeCombo.getSelectedId() == 2);
    startBarSlider.setVisible(!isAppend);
    dashLbl.setVisible(!isAppend);
    endBarSlider.setVisible(!isAppend);
    appendCountCombo.setVisible(isAppend);

    int appCnt = 0;
    auto targets = resolveTargetMeasures(appCnt);
    if (followCompanionToggle.getToggleState() && !isAppend) {
        auto compText = AiTabComposer::summarizeCompanionContext(host.getLiveSong(), trackIndex, targets);
        if (compText.isNotEmpty()) {
            companionBadge.setText(i18n::tr("Syncing with: ", "Uyumlu kanal(lar): ") + compText, juce::dontSendNotification);
            companionBadge.setColour(juce::Label::textColourId, theme::accentAmber);
        } else {
            companionBadge.setText(i18n::tr("No companion notes in target bars (pure scale riff mode).",
                                            "Hedef ölçülerde başka kanal notası yok (saf dizi riff modu)."),
                                   juce::dontSendNotification);
            companionBadge.setColour(juce::Label::textColourId, theme::textSecondary);
        }
    } else {
        companionBadge.setText(i18n::tr("Companion track sync paused / appending new bars.",
                                        "Diğer kanal senkronizasyonu kapalı / yeni ölçü ekleniyor."),
                               juce::dontSendNotification);
        companionBadge.setColour(juce::Label::textColourId, theme::textSecondary);
    }
    resized();
}

void AiRiffDialogComponent::setControlsEnabled(bool en) {
    generateBtn.setEnabled(en);
    regenBtn.setEnabled(en && hasRegenContext);
    providerCombo.setEnabled(en);
    keyCombo.setEnabled(en);
    scaleCombo.setEnabled(en);
    styleCombo.setEnabled(en);
    densityCombo.setEnabled(en);
    rangeModeCombo.setEnabled(en);
    fetchModelsBtn.setEnabled(en);
}

void AiRiffDialogComponent::startFetchModels() {
    if (isWorking.load() || isFetchingModels.load()) return;
    auto key = apiKeyEditor.getText().trim();
    if (key.isEmpty()) {
        statusLabel.setText(i18n::tr("Enter Gemini API key first.", "Önce Gemini API anahtarını girin."), juce::dontSendNotification);
        return;
    }
    AiTabComposer::saveApiKey(key);
    isFetchingModels.store(true);
    fetchDone.store(false);
    setControlsEnabled(false);
    statusLabel.setText(i18n::tr("Fetching Gemini models...", "Gemini modelleri alınıyor..."), juce::dontSendNotification);

    if (workerThread && workerThread->joinable()) workerThread->join();
    workerThread = std::make_unique<std::thread>([this, key]() {
        juce::StringArray models;
        juce::String err;
        AiTabComposer::fetchGeminiModels(key, models, err);
        fetchedModels = std::move(models);
        fetchError = err;
        fetchDone.store(true);
    });
}

void AiRiffDialogComponent::startGeneration(bool isRegenerate) {
    if (isWorking.load() || isFetchingModels.load()) return;

    Song workingSong;
    int appendCount = 0;
    std::vector<int> targets;
    int targetTrack = trackIndex;

    if (isRegenerate && hasRegenContext) {
        workingSong = preGenSongBackup;
        targetTrack = lastRunTrackIndex;
        appendCount = lastRunAppendCount;
        targets = lastRunTargets;
    } else {
        workingSong = host.getLiveSong();
        targets = resolveTargetMeasures(appendCount);
        preGenSongBackup = workingSong;
        lastRunTrackIndex = targetTrack;
        lastRunAppendCount = appendCount;
        lastRunTargets = targets;
    }

    for (int i = 0; i < appendCount; ++i) {
        int num = 4, den = 4;
        if (!workingSong.tracks.empty() && !workingSong.tracks.front().measures.empty()) {
            num = workingSong.tracks.front().measures.back().timeSigNumerator;
            den = workingSong.tracks.front().measures.back().timeSigDenominator;
        }
        workingSong.appendMeasure(num, den);
    }

    AiTabComposer::RiffOptions opts;
    int pid = providerCombo.getSelectedId();
    opts.provider = (pid == 2) ? AiTabComposer::Provider::GeminiVision
                  : ((pid == 3) ? AiTabComposer::Provider::OpenAiCompat : AiTabComposer::Provider::OfflineSmart);
    opts.geminiApiKey = apiKeyEditor.getText().trim();
    opts.modelId = modelCombo.getText().trim();
    opts.customEndpointUrl = endpointEditor.getText().trim();
    opts.customModelName = customModelEditor.getText().trim();
    if (opts.geminiApiKey.isNotEmpty()) AiTabComposer::saveApiKey(opts.geminiApiKey);
    if (opts.modelId.isNotEmpty()) AiTabComposer::saveModelId(opts.modelId);

    opts.trackIndex = targetTrack;
    opts.rootPc = std::max(0, keyCombo.getSelectedId() - 1);
    opts.scaleIndex = std::max(0, scaleCombo.getSelectedId() - 1);
    opts.riffStyle = styleCombo.getText();
    opts.densityLevel = std::clamp(densityCombo.getSelectedId() - 1, 0, 2);
    opts.followCompanionTracks = followCompanionToggle.getToggleState();
    opts.userPrompt = promptEditor.getText().trim();
    opts.targetMeasures = targets;
    opts.randomSeed = 0; // Fresh creative take every click!

    int maxTargetM = 0;
    for (int tm : targets) maxTargetM = std::max(maxTargetM, tm);
    pendingAppendCount = isRegenerate
        ? std::max(0, (maxTargetM + 1) - host.getLiveSong().getMeasureCount())
        : appendCount;
    pendingTrackIndex = targetTrack;
    pendingRootPc = opts.rootPc;
    pendingScaleIndex = opts.scaleIndex;

    isWorking.store(true);
    workDone.store(false);
    setControlsEnabled(false);
    statusLabel.setColour(juce::Label::textColourId, theme::accentCyan);
    statusLabel.setText(i18n::tr("Generating riff...", "Riff üretiliyor..."), juce::dontSendNotification);

    if (workerThread && workerThread->joinable()) workerThread->join();
    workerThread = std::make_unique<std::thread>([this, workingSong = std::move(workingSong), opts]() mutable {
        latestResult = AiTabComposer::generateRiff(workingSong, opts);
        workDone.store(true);
    });
}

void AiRiffDialogComponent::updatePlayButtonState() {
    bool playing = host.isPlaying && host.isPlaying();
    playBtn.setButtonText(playing ? i18n::tr("Stop", "Durdur") : i18n::tr("Play", "Çal"));
    playBtn.setColour(juce::TextButton::buttonColourId,
                      playing ? theme::accentRed.darker(0.25f) : theme::accentGreen.darker(0.35f));
}

void AiRiffDialogComponent::timerCallback() {
    updatePlayButtonState();

    if (fetchDone.exchange(false)) {
        isFetchingModels.store(false);
        setControlsEnabled(true);
        if (!fetchedModels.isEmpty()) {
            auto prev = modelCombo.getText();
            modelCombo.clear(juce::dontSendNotification);
            for (int i = 0; i < fetchedModels.size(); ++i)
                modelCombo.addItem(fetchedModels[i], i + 1);
            modelCombo.setText(fetchedModels.contains(prev) ? prev : fetchedModels[0], juce::dontSendNotification);
            statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
            statusLabel.setText(juce::String(fetchedModels.size()) + i18n::tr(" models loaded.", " model yüklendi."), juce::dontSendNotification);
        } else {
            statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
            statusLabel.setText(fetchError, juce::dontSendNotification);
        }
    }

    if (workDone.exchange(false)) {
        isWorking.store(false);
        setControlsEnabled(true);
        if (latestResult.success) {
            resultBox.setText(latestResult.musicalExplanation + "\n" + latestResult.summary);
            statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
            statusLabel.setText(latestResult.summary, juce::dontSendNotification);
            if (host.applyGeneratedMeasures) {
                host.applyGeneratedMeasures(pendingTrackIndex, pendingAppendCount, latestResult.filledMeasures,
                                            pendingRootPc, pendingScaleIndex, syncScaleToggle.getToggleState(),
                                            latestResult.summary);
            }
            hasRegenContext = true;
            // Refresh end bar range if bars were appended
            int newMax = std::max(1, host.getLiveSong().getMeasureCount());
            startBarSlider.setRange(1, newMax, 1);
            endBarSlider.setRange(1, newMax, 1);
            regenBtn.setEnabled(true);
        } else {
            resultBox.setText(latestResult.errorMessage);
            statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
            statusLabel.setText(latestResult.errorMessage, juce::dontSendNotification);
        }
    }
}

void AiRiffDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
    auto card = getLocalBounds().reduced(12).toFloat();
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(card, 7.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(card, 7.0f, 1.0f);
}

void AiRiffDialogComponent::resized() {
    auto r = getLocalBounds().reduced(24, 20);
    titleLabel.setBounds(r.removeFromTop(24));
    trackInfoBadge.setBounds(r.removeFromTop(22));
    r.removeFromTop(8);

    auto placeRow = [&](juce::Label& lbl, juce::Component& ctrl, int h = 26) {
        auto row = r.removeFromTop(h);
        lbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        ctrl.setBounds(row);
        r.removeFromTop(7);
    };

    placeRow(providerLbl, providerCombo);

    {
        auto row = r.removeFromTop(26);
        keyScaleLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        keyCombo.setBounds(row.removeFromLeft(96));
        row.removeFromLeft(6);
        scaleCombo.setBounds(row);
        r.removeFromTop(7);
    }

    placeRow(styleLbl, styleCombo);
    placeRow(densityLbl, densityCombo);

    {
        auto row = r.removeFromTop(26);
        rangeLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        rangeModeCombo.setBounds(row.removeFromLeft(178));
        row.removeFromLeft(8);
        if (rangeModeCombo.getSelectedId() == 2) {
            appendCountCombo.setBounds(row.removeFromLeft(110));
        } else {
            startBarSlider.setBounds(row.removeFromLeft(78));
            dashLbl.setBounds(row.removeFromLeft(18));
            endBarSlider.setBounds(row.removeFromLeft(78));
        }
        r.removeFromTop(6);
    }

    followCompanionToggle.setBounds(r.removeFromTop(22));
    companionBadge.setBounds(r.removeFromTop(20).withTrimmedLeft(22));
    syncScaleToggle.setBounds(r.removeFromTop(22));
    r.removeFromTop(6);

    placeRow(promptLbl, promptEditor, 26);

    int pid = providerCombo.getSelectedId();
    if (pid == 2) {
        auto row = r.removeFromTop(26);
        modelLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        fetchModelsBtn.setBounds(row.removeFromRight(106));
        row.removeFromRight(6);
        modelCombo.setBounds(row);
        r.removeFromTop(6);
        placeRow(apiKeyLbl, apiKeyEditor, 25);
    } else if (pid == 3) {
        auto row = r.removeFromTop(26);
        endpointLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        customModelEditor.setBounds(row.removeFromRight(124));
        row.removeFromRight(6);
        endpointEditor.setBounds(row);
        r.removeFromTop(6);
        placeRow(apiKeyLbl, apiKeyEditor, 25);
    }

    auto btnRow = r.removeFromBottom(32);
    r.removeFromBottom(6);
    statusLabel.setBounds(r.removeFromBottom(20));
    r.removeFromBottom(6);
    resultBox.setBounds(r);

    closeBtn.setBounds(btnRow.removeFromRight(76)); btnRow.removeFromRight(6);
    undoBtn.setBounds(btnRow.removeFromRight(76));  btnRow.removeFromRight(6);
    playBtn.setBounds(btnRow.removeFromRight(76));  btnRow.removeFromRight(8);
    regenBtn.setBounds(btnRow.removeFromRight(108)); btnRow.removeFromRight(8);
    generateBtn.setBounds(btnRow);
}

// ============================================================================
// AiStrumDialogComponent
// ============================================================================
AiStrumDialogComponent::AiStrumDialogComponent(AiGenHostBridge hostBridge)
    : host(std::move(hostBridge)) {
    setSize(620, 686);

    const auto& song = host.getLiveSong();
    trackIndex = std::clamp(host.getActiveTrackIndex(), 0, std::max(0, static_cast<int>(song.tracks.size()) - 1));
    const auto& tr = song.tracks[static_cast<size_t>(trackIndex)];

    titleLabel.setText(i18n::tr("AI Strum & Chord Progression Generator", "AI Strum & Akor Yürüyüşü Üretici"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(17.5f, juce::Font::bold));
    titleLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    addAndMakeVisible(titleLabel);

    trackInfoBadge.setText(i18n::tr("Active Track: ", "Aktif Kanal: ") + tr.name + "  |  " + juce::String(song.tempo, 0) + " BPM",
                           juce::dontSendNotification);
    trackInfoBadge.setFont(juce::Font(12.2f, juce::Font::bold));
    trackInfoBadge.setColour(juce::Label::textColourId, theme::accentCyan);
    addAndMakeVisible(trackInfoBadge);

    styleFieldLabel(providerLbl, i18n::tr("AI Engine:", "AI Motoru:"));
    addAndMakeVisible(providerLbl);
    populateSharedProviderAndModel(providerCombo, modelCombo, apiKeyEditor, endpointEditor, customModelEditor);
    providerCombo.onChange = [this]() { updateProviderControls(); };
    addAndMakeVisible(providerCombo);

    styleFieldLabel(keyScaleLbl, i18n::tr("Key & Scale / Makam:", "Ton & Dizi / Makam:"));
    addAndMakeVisible(keyScaleLbl);
    for (int pc = 0; pc < 12; ++pc)
        keyCombo.addItem(pitchClassKeyDisplay(pc), pc + 1);
    keyCombo.setSelectedId(((song.scaleRootPc % 12) + 12) % 12 + 1, juce::dontSendNotification);
    addAndMakeVisible(keyCombo);
    populateScaleCombo();
    addAndMakeVisible(scaleCombo);

    styleFieldLabel(vibeLbl, i18n::tr("Progression Vibe:", "Akor Yürüyüşü Havası:"));
    addAndMakeVisible(vibeLbl);
    vibeCombo.addItem(i18n::tr("Pop / Rock Classic (I-V-vi-IV / i-VI-III-VII)", "Pop / Rock Klasik (I-V-vi-IV / i-VI-III-VII)"), 1);
    vibeCombo.addItem(i18n::tr("Emotional / Ballad (Add9 / Lush)", "Duygusal / Ballad (Add9 / Akıcı)"), 2);
    vibeCombo.addItem(i18n::tr("Dark / Metal / Power Chords", "Karanlık / Metal / Power Chord"), 3);
    vibeCombo.addItem(i18n::tr("Anatolian / Hicaz / Oriental", "Anadolu / Hicaz / Oryantal"), 4);
    vibeCombo.addItem(i18n::tr("Jazz / Neo-Soul (7th / Maj7)", "Caz / Neo-Soul (7'li / Maj7)"), 5);
    vibeCombo.addItem(i18n::tr("Funk / Upbeat Groove", "Funk / Hareketli Groove"), 6);
    vibeCombo.setSelectedId(tr.isOud ? 4 : 1, juce::dontSendNotification);
    addAndMakeVisible(vibeCombo);

    styleFieldLabel(customChordsLbl, i18n::tr("Custom Chords (Optional):", "Özel Akorlar (İsteğe Bağlı):"));
    addAndMakeVisible(customChordsLbl);
    customChordsEditor.setMultiLine(false);
    customChordsEditor.setTextToShowWhenEmpty(i18n::tr("Leave blank for auto scale chords, or type e.g. Em - C - G - D",
                                                       "Otomatik dizi akorları için boş bırakın veya yazın: Em - C - G - D"), theme::textSecondary);
    addAndMakeVisible(customChordsEditor);

    styleFieldLabel(patternLbl, i18n::tr("Rhythm & Chord Rate:", "Ritim Kalıbı & Akor Hızı:"));
    addAndMakeVisible(patternLbl);
    patternCombo.addItem(i18n::tr("1. Campfire / Acoustic Pop (D - D U - U D U)", "1. Akustik Pop / Campfire (D - D U - U D U)"), 1);
    patternCombo.addItem(i18n::tr("2. Pop / Indie Percussive Chuck (D - D U X U D U)", "2. Pop / Indie X Susturmalı (D - D U X U D U)"), 2);
    patternCombo.addItem(i18n::tr("3. Modern 16th Acoustic Groove (16'lık Dinamik)", "3. Modern 16'lık Akustik Groove"), 3);
    patternCombo.addItem(i18n::tr("4. Folk / Country Boom-Chicka (Bass -> Strum)", "4. Folk / Country Boom-Chicka (Bas -> Strum)"), 4);
    patternCombo.addItem(i18n::tr("5. Driving Rock 8th Push (PM + Ringing Accents)", "5. 8'lik Rock İtişi (PM + Vurgulu Akorlar)"), 5);
    patternCombo.addItem(i18n::tr("6. Funk / R&B 16th Scratch Groove (Staccato + X)", "6. Funk / R&B 16'lık Groove (Staccato + X)"), 6);
    patternCombo.addItem(i18n::tr("7. Ballad Arpeggio + Lush Slow Brush", "7. Ballad Arpej + Yavaş Akıcı Strum"), 7);
    patternCombo.addItem(i18n::tr("8. Metal / Hard Rock Gallop Power Strum", "8. Metal / Hard Rock Gallop Ritim"), 8);
    patternCombo.addItem(i18n::tr("9. Reggae / Ska Off-Beat Skank (- U - U)", "9. Reggae / Ska Off-Beat Skank (- U - U)"), 9);
    patternCombo.addItem(i18n::tr("10. Anatolian / Mediterranean Rasgueado", "10. Anadolu / Akdeniz Rasgueado Ritim"), 10);
    patternCombo.setSelectedId(tr.isOud ? 10 : 2, juce::dontSendNotification);
    addAndMakeVisible(patternCombo);

    chordRateCombo.addItem(i18n::tr("1 Chord / Bar", "Ölçüde 1 Akor"), 1);
    chordRateCombo.addItem(i18n::tr("2 Chords / Bar", "Ölçüde 2 Akor"), 2);
    chordRateCombo.addItem(i18n::tr("Auto Varied", "Otomatik Değişken"), 3);
    chordRateCombo.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(chordRateCombo);

    styleFieldLabel(voicingLbl, i18n::tr("Voicing & Brush Speed:", "Pozisyon & Strum Hızı:"));
    addAndMakeVisible(voicingLbl);
    voicingCombo.addItem(i18n::tr("Open / Acoustic Chords", "Açık / Akustik Akorlar"), 1);
    voicingCombo.addItem(i18n::tr("Barre / Movable Chords", "Bareli / Taşınabilir Akorlar"), 2);
    voicingCombo.addItem(i18n::tr("Power Chords (5)", "Power Chord (5)"), 3);
    voicingCombo.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(voicingCombo);

    strumSpeedCombo.addItem("1/128 (Very Fast)", 128);
    strumSpeedCombo.addItem("1/64 (Fast)", 64);
    strumSpeedCombo.addItem("1/32 (Normal)", 32);
    strumSpeedCombo.addItem("1/16 (Medium)", 16);
    strumSpeedCombo.addItem("1/8 (Slow Brush)", 8);
    strumSpeedCombo.addItem("1/4 (Very Slow)", 4);
    strumSpeedCombo.setSelectedId(32, juce::dontSendNotification);
    addAndMakeVisible(strumSpeedCombo);

    styleFieldLabel(rangeLbl, i18n::tr("Target Measures:", "Hedef Ölçüler:"));
    addAndMakeVisible(rangeLbl);
    rangeModeCombo.addItem(i18n::tr("Replace Bar Range", "Ölçü Aralığına Yaz"), 1);
    rangeModeCombo.addItem(i18n::tr("Append New Measures at End", "Sona Yeni Ölçü Ekle"), 2);
    int selS = 0, selE = 0; bool hasSel = false;
    host.getSelectionRange(selS, selE, hasSel);
    int maxBar = std::max(1, song.getMeasureCount());
    rangeModeCombo.setSelectedId(1, juce::dontSendNotification);
    rangeModeCombo.onChange = [this]() { updateRangeSummary(); };
    addAndMakeVisible(rangeModeCombo);

    startBarSlider.setSliderStyle(juce::Slider::IncDecButtons);
    startBarSlider.setRange(1, maxBar, 1);
    startBarSlider.setValue(std::clamp(selS + 1, 1, maxBar), juce::dontSendNotification);
    startBarSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 38, 22);
    startBarSlider.onValueChange = [this]() {
        if (endBarSlider.getValue() < startBarSlider.getValue())
            endBarSlider.setValue(startBarSlider.getValue(), juce::dontSendNotification);
        updateRangeSummary();
    };
    addAndMakeVisible(startBarSlider);

    dashLbl.setText("-", juce::dontSendNotification);
    dashLbl.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(dashLbl);

    endBarSlider.setSliderStyle(juce::Slider::IncDecButtons);
    endBarSlider.setRange(1, maxBar, 1);
    int defaultEnd = hasSel ? (selE + 1) : std::min(maxBar, selS + 4);
    endBarSlider.setValue(std::clamp(defaultEnd, 1, maxBar), juce::dontSendNotification);
    endBarSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 38, 22);
    endBarSlider.onValueChange = [this]() {
        if (startBarSlider.getValue() > endBarSlider.getValue())
            startBarSlider.setValue(endBarSlider.getValue(), juce::dontSendNotification);
        updateRangeSummary();
    };
    addAndMakeVisible(endBarSlider);

    appendCountCombo.addItem(i18n::tr("+4 Bars", "+4 Ölçü"), 4);
    appendCountCombo.addItem(i18n::tr("+8 Bars", "+8 Ölçü"), 8);
    appendCountCombo.setSelectedId(4, juce::dontSendNotification);
    addAndMakeVisible(appendCountCombo);

    followCompanionToggle.setButtonText(i18n::tr("Build chord progression from other tracks' notes (Bass / Lead / Oud)",
                                                 "Akor yürüyüşünü diğer kanallardaki notalara göre üret (Bas / Lead / Ud)"));
    followCompanionToggle.setToggleState(false, juce::dontSendNotification);
    followCompanionToggle.onClick = [this]() { updateRangeSummary(); };
    addAndMakeVisible(followCompanionToggle);

    companionBadge.setFont(juce::Font(11.6f, juce::Font::bold));
    companionBadge.setColour(juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(companionBadge);

    showDiagramsToggle.setButtonText(i18n::tr("Show mini chord diagrams above staff", "Porte üstünde akor diyagramlarını göster"));
    showDiagramsToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(showDiagramsToggle);

    syncScaleToggle.setButtonText(i18n::tr("Show selected scale on fretboard", "Seçilen diziyi klavyede göster"));
    syncScaleToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(syncScaleToggle);

    styleFieldLabel(promptLbl, i18n::tr("Extra Direction (Optional):", "Ek Yönlendirme (İsteğe Bağlı):"));
    addAndMakeVisible(promptLbl);
    promptEditor.setMultiLine(false);
    promptEditor.setTextToShowWhenEmpty(i18n::tr("e.g. build energy into bar 4 with upbeat strums...",
                                                 "ör. 4. ölçüde enerjiyi artıran ritmik vuruşlar..."), theme::textSecondary);
    addAndMakeVisible(promptEditor);

    styleFieldLabel(modelLbl, i18n::tr("Gemini Model:", "Gemini Modeli:"));
    addAndMakeVisible(modelLbl);
    addAndMakeVisible(modelCombo);

    fetchModelsBtn.setButtonText(i18n::tr("Fetch Models", "Modelleri Getir"));
    fetchModelsBtn.onClick = [this]() { startFetchModels(); };
    addAndMakeVisible(fetchModelsBtn);

    styleFieldLabel(endpointLbl, i18n::tr("Endpoint / Model:", "Endpoint / Model:"));
    addAndMakeVisible(endpointLbl);
    addAndMakeVisible(endpointEditor);
    addAndMakeVisible(customModelEditor);

    styleFieldLabel(apiKeyLbl, i18n::tr("Gemini API Key:", "Gemini API Anahtarı:"));
    addAndMakeVisible(apiKeyLbl);
    addAndMakeVisible(apiKeyEditor);

    resultBox.setMultiLine(true, true);
    resultBox.setReadOnly(true);
    resultBox.setFont(juce::Font(12.2f));
    resultBox.setColour(juce::TextEditor::backgroundColourId, theme::bgDarkest);
    resultBox.setColour(juce::TextEditor::textColourId, theme::textPrimary);
    resultBox.setText(i18n::tr("Choose your Key & Scale, pick a Progression Vibe and Strum Pattern, then click 'Generate Strum'!",
                               "Ton ve Dizi seçin, akor yürüyüşü havasını ve strum ritmini belirleyip 'Strum Üret' butonuna basın!"));
    addAndMakeVisible(resultBox);

    statusLabel.setFont(juce::Font(12.0f, juce::Font::bold));
    statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
    addAndMakeVisible(statusLabel);

    generateBtn.setButtonText(i18n::tr("Generate Strum", "Strum Üret"));
    generateBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue);
    generateBtn.onClick = [this]() { startGeneration(false); };
    addAndMakeVisible(generateBtn);

    regenBtn.setButtonText(i18n::tr("Regenerate", "Tekrar Üret"));
    regenBtn.setEnabled(false);
    regenBtn.onClick = [this]() { startGeneration(true); };
    addAndMakeVisible(regenBtn);

    playBtn.setButtonText(i18n::tr("Play", "Çal"));
    playBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.35f));
    playBtn.onClick = [this]() {
        if (host.isPlaying && host.isPlaying()) {
            if (host.stopPlayback) host.stopPlayback();
        } else if (host.playFromMeasure) {
            int startM = !lastRunTargets.empty() ? lastRunTargets.front() : (static_cast<int>(startBarSlider.getValue()) - 1);
            host.playFromMeasure(std::max(0, startM));
        }
        updatePlayButtonState();
    };
    addAndMakeVisible(playBtn);

    undoBtn.setButtonText(i18n::tr("Undo", "Geri Al"));
    undoBtn.onClick = [this]() {
        if (host.undoLastEdit) host.undoLastEdit();
        statusLabel.setText(i18n::tr("Undid last edit.", "Son işlem geri alındı."), juce::dontSendNotification);
    };
    addAndMakeVisible(undoBtn);

    closeBtn.setButtonText(i18n::tr("Close", "Kapat"));
    closeBtn.onClick = [this]() {
        if (host.closeWindow) host.closeWindow();
        else if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState(0);
    };
    addAndMakeVisible(closeBtn);

    updateProviderControls();
    updateRangeSummary();
    startTimerHz(15);
}

AiStrumDialogComponent::~AiStrumDialogComponent() {
    stopTimer();
    if (workerThread && workerThread->joinable())
        workerThread->join();
}

void AiStrumDialogComponent::populateScaleCombo() {
    const auto& song = host.getLiveSong();
    bool isOud = song.tracks[static_cast<size_t>(trackIndex)].isOud;
    int initScale = song.scaleEnabled ? song.scaleIndex : (isOud ? 26 : 1);
    populateSharedScaleCombo(scaleCombo, isOud, initScale);
}

void AiStrumDialogComponent::updateProviderControls() {
    int pid = providerCombo.getSelectedId();
    bool isGemini = (pid == 2);
    bool isOllama = (pid == 3);
    modelLbl.setVisible(isGemini);
    modelCombo.setVisible(isGemini);
    fetchModelsBtn.setVisible(isGemini);
    apiKeyLbl.setVisible(isGemini || isOllama);
    apiKeyEditor.setVisible(isGemini || isOllama);
    endpointLbl.setVisible(isOllama);
    endpointEditor.setVisible(isOllama);
    customModelEditor.setVisible(isOllama);
    resized();
}

void AiStrumDialogComponent::updateRangeSummary() {
    bool isAppend = (rangeModeCombo.getSelectedId() == 2);
    startBarSlider.setVisible(!isAppend);
    dashLbl.setVisible(!isAppend);
    endBarSlider.setVisible(!isAppend);
    appendCountCombo.setVisible(isAppend);

    int appCnt = 0;
    auto targets = resolveTargetMeasures(appCnt);
    if (isAppend) {
        companionBadge.setText(i18n::tr("Appending new bars (uses scale/custom progression).",
                                        "Sona yeni ölçü ekleniyor (dizi/özel akor yürüyüşü kullanılır)."),
                               juce::dontSendNotification);
        companionBadge.setColour(juce::Label::textColourId, theme::textSecondary);
    } else {
        auto compText = AiTabComposer::summarizeCompanionContext(host.getLiveSong(), trackIndex, targets);
        if (followCompanionToggle.getToggleState()) {
            if (compText.isNotEmpty()) {
                companionBadge.setText(i18n::tr("Harmonizing chords to: ", "Akorlar şu kanala uyarlanacak: ") + compText,
                                       juce::dontSendNotification);
                companionBadge.setColour(juce::Label::textColourId, theme::accentAmber);
            } else {
                companionBadge.setText(i18n::tr("No notes found in other tracks for target bars (fallback to scale chords).",
                                                "Hedef ölçülerde diğer kanallarda nota yok (dizi akorları kullanılacak)."),
                                       juce::dontSendNotification);
                companionBadge.setColour(juce::Label::textColourId, theme::textSecondary);
            }
        } else if (compText.isNotEmpty()) {
            companionBadge.setText(i18n::tr("Other tracks detected: ", "Diğer kanallar algılandı: ") + compText
                                   + i18n::tr(" (enable checkbox above to match)", " (uydurmak için yukarıyı işaretleyin)"),
                                   juce::dontSendNotification);
            companionBadge.setColour(juce::Label::textColourId, theme::textSecondary);
        } else {
            companionBadge.setText(i18n::tr("Pure scale chord progression mode.",
                                            "Saf dizi akor yürüyüşü modu."),
                                   juce::dontSendNotification);
            companionBadge.setColour(juce::Label::textColourId, theme::textSecondary);
        }
    }
    resized();
}

std::vector<int> AiStrumDialogComponent::resolveTargetMeasures(int& outAppendCount) const {
    const auto& song = host.getLiveSong();
    int curCount = std::max(1, song.getMeasureCount());
    std::vector<int> targets;
    if (rangeModeCombo.getSelectedId() == 2) {
        outAppendCount = std::max(1, appendCountCombo.getSelectedId());
        for (int i = 0; i < outAppendCount; ++i)
            targets.push_back(curCount + i);
    } else {
        outAppendCount = 0;
        int s = std::clamp(static_cast<int>(startBarSlider.getValue()) - 1, 0, curCount - 1);
        int e = std::clamp(static_cast<int>(endBarSlider.getValue()) - 1, s, curCount - 1);
        for (int m = s; m <= e; ++m)
            targets.push_back(m);
    }
    return targets;
}

void AiStrumDialogComponent::setControlsEnabled(bool en) {
    generateBtn.setEnabled(en);
    regenBtn.setEnabled(en && hasRegenContext);
    providerCombo.setEnabled(en);
    keyCombo.setEnabled(en);
    scaleCombo.setEnabled(en);
    vibeCombo.setEnabled(en);
    patternCombo.setEnabled(en);
    chordRateCombo.setEnabled(en);
    voicingCombo.setEnabled(en);
    strumSpeedCombo.setEnabled(en);
    followCompanionToggle.setEnabled(en);
    fetchModelsBtn.setEnabled(en);
}

void AiStrumDialogComponent::startFetchModels() {
    if (isWorking.load() || isFetchingModels.load()) return;
    auto key = apiKeyEditor.getText().trim();
    if (key.isEmpty()) {
        statusLabel.setText(i18n::tr("Enter Gemini API key first.", "Önce Gemini API anahtarını girin."), juce::dontSendNotification);
        return;
    }
    AiTabComposer::saveApiKey(key);
    isFetchingModels.store(true);
    fetchDone.store(false);
    setControlsEnabled(false);
    statusLabel.setText(i18n::tr("Fetching Gemini models...", "Gemini modelleri alınıyor..."), juce::dontSendNotification);

    if (workerThread && workerThread->joinable()) workerThread->join();
    workerThread = std::make_unique<std::thread>([this, key]() {
        juce::StringArray models;
        juce::String err;
        AiTabComposer::fetchGeminiModels(key, models, err);
        fetchedModels = std::move(models);
        fetchError = err;
        fetchDone.store(true);
    });
}

void AiStrumDialogComponent::startGeneration(bool isRegenerate) {
    if (isWorking.load() || isFetchingModels.load()) return;

    Song workingSong;
    int appendCount = 0;
    std::vector<int> targets;
    int targetTrack = trackIndex;

    if (isRegenerate && hasRegenContext) {
        workingSong = preGenSongBackup;
        targetTrack = lastRunTrackIndex;
        appendCount = lastRunAppendCount;
        targets = lastRunTargets;
    } else {
        workingSong = host.getLiveSong();
        targets = resolveTargetMeasures(appendCount);
        preGenSongBackup = workingSong;
        lastRunTrackIndex = targetTrack;
        lastRunAppendCount = appendCount;
        lastRunTargets = targets;
    }

    for (int i = 0; i < appendCount; ++i) {
        int num = 4, den = 4;
        if (!workingSong.tracks.empty() && !workingSong.tracks.front().measures.empty()) {
            num = workingSong.tracks.front().measures.back().timeSigNumerator;
            den = workingSong.tracks.front().measures.back().timeSigDenominator;
        }
        workingSong.appendMeasure(num, den);
    }

    AiTabComposer::StrumOptions opts;
    int pid = providerCombo.getSelectedId();
    opts.provider = (pid == 2) ? AiTabComposer::Provider::GeminiVision
                  : ((pid == 3) ? AiTabComposer::Provider::OpenAiCompat : AiTabComposer::Provider::OfflineSmart);
    opts.geminiApiKey = apiKeyEditor.getText().trim();
    opts.modelId = modelCombo.getText().trim();
    opts.customEndpointUrl = endpointEditor.getText().trim();
    opts.customModelName = customModelEditor.getText().trim();
    if (opts.geminiApiKey.isNotEmpty()) AiTabComposer::saveApiKey(opts.geminiApiKey);
    if (opts.modelId.isNotEmpty()) AiTabComposer::saveModelId(opts.modelId);

    opts.trackIndex = targetTrack;
    opts.rootPc = std::max(0, keyCombo.getSelectedId() - 1);
    opts.scaleIndex = std::max(0, scaleCombo.getSelectedId() - 1);
    opts.progressionVibe = vibeCombo.getText();
    opts.customProgression = customChordsEditor.getText().trim();
    opts.strumPattern = patternCombo.getText();
    opts.patternId = std::clamp(patternCombo.getSelectedId(), 1, 10);
    int crId = chordRateCombo.getSelectedId();
    opts.chordsPerBar = (crId == 2) ? 2 : ((crId == 3) ? 0 : 1);
    opts.voicingStyle = std::clamp(voicingCombo.getSelectedId() - 1, 0, 2);
    opts.strumDuration = std::clamp(strumSpeedCombo.getSelectedId(), 4, 128);
    opts.followCompanionTracks = followCompanionToggle.getToggleState();
    opts.showChordDiagrams = showDiagramsToggle.getToggleState();
    opts.userPrompt = promptEditor.getText().trim();
    opts.targetMeasures = targets;
    opts.randomSeed = 0;

    int maxTargetM = 0;
    for (int tm : targets) maxTargetM = std::max(maxTargetM, tm);
    pendingAppendCount = isRegenerate
        ? std::max(0, (maxTargetM + 1) - host.getLiveSong().getMeasureCount())
        : appendCount;
    pendingTrackIndex = targetTrack;
    pendingRootPc = opts.rootPc;
    pendingScaleIndex = opts.scaleIndex;

    isWorking.store(true);
    workDone.store(false);
    setControlsEnabled(false);
    statusLabel.setColour(juce::Label::textColourId, theme::accentCyan);
    statusLabel.setText(i18n::tr("Generating chord progression & strums...", "Akor yürüyüşü ve strum üretiliyor..."), juce::dontSendNotification);

    if (workerThread && workerThread->joinable()) workerThread->join();
    workerThread = std::make_unique<std::thread>([this, workingSong = std::move(workingSong), opts]() mutable {
        latestResult = AiTabComposer::generateStrum(workingSong, opts);
        workDone.store(true);
    });
}

void AiStrumDialogComponent::updatePlayButtonState() {
    bool playing = host.isPlaying && host.isPlaying();
    playBtn.setButtonText(playing ? i18n::tr("Stop", "Durdur") : i18n::tr("Play", "Çal"));
    playBtn.setColour(juce::TextButton::buttonColourId,
                      playing ? theme::accentRed.darker(0.25f) : theme::accentGreen.darker(0.35f));
}

void AiStrumDialogComponent::timerCallback() {
    updatePlayButtonState();

    if (fetchDone.exchange(false)) {
        isFetchingModels.store(false);
        setControlsEnabled(true);
        if (!fetchedModels.isEmpty()) {
            auto prev = modelCombo.getText();
            modelCombo.clear(juce::dontSendNotification);
            for (int i = 0; i < fetchedModels.size(); ++i)
                modelCombo.addItem(fetchedModels[i], i + 1);
            modelCombo.setText(fetchedModels.contains(prev) ? prev : fetchedModels[0], juce::dontSendNotification);
            statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
            statusLabel.setText(juce::String(fetchedModels.size()) + i18n::tr(" models loaded.", " model yüklendi."), juce::dontSendNotification);
        } else {
            statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
            statusLabel.setText(fetchError, juce::dontSendNotification);
        }
    }

    if (workDone.exchange(false)) {
        isWorking.store(false);
        setControlsEnabled(true);
        if (latestResult.success) {
            resultBox.setText(latestResult.musicalExplanation + "\n" + latestResult.summary);
            statusLabel.setColour(juce::Label::textColourId, theme::accentGreen);
            statusLabel.setText(latestResult.summary, juce::dontSendNotification);
            if (host.applyGeneratedMeasures) {
                host.applyGeneratedMeasures(pendingTrackIndex, pendingAppendCount, latestResult.filledMeasures,
                                            pendingRootPc, pendingScaleIndex, syncScaleToggle.getToggleState(),
                                            latestResult.summary);
            }
            hasRegenContext = true;
            int newMax = std::max(1, host.getLiveSong().getMeasureCount());
            startBarSlider.setRange(1, newMax, 1);
            endBarSlider.setRange(1, newMax, 1);
            regenBtn.setEnabled(true);
        } else {
            resultBox.setText(latestResult.errorMessage);
            statusLabel.setColour(juce::Label::textColourId, theme::accentRed);
            statusLabel.setText(latestResult.errorMessage, juce::dontSendNotification);
        }
    }
}

void AiStrumDialogComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
    auto card = getLocalBounds().reduced(12).toFloat();
    g.setColour(theme::bgPanel);
    g.fillRoundedRectangle(card, 7.0f);
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(card, 7.0f, 1.0f);
}

void AiStrumDialogComponent::resized() {
    auto r = getLocalBounds().reduced(24, 20);
    titleLabel.setBounds(r.removeFromTop(24));
    trackInfoBadge.setBounds(r.removeFromTop(22));
    r.removeFromTop(8);

    auto placeRow = [&](juce::Label& lbl, juce::Component& ctrl, int h = 25) {
        auto row = r.removeFromTop(h);
        lbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        ctrl.setBounds(row);
        r.removeFromTop(6);
    };

    placeRow(providerLbl, providerCombo);

    {
        auto row = r.removeFromTop(25);
        keyScaleLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        keyCombo.setBounds(row.removeFromLeft(96));
        row.removeFromLeft(6);
        scaleCombo.setBounds(row);
        r.removeFromTop(6);
    }

    placeRow(vibeLbl, vibeCombo);
    placeRow(customChordsLbl, customChordsEditor);
    {
        auto row = r.removeFromTop(25);
        patternLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        chordRateCombo.setBounds(row.removeFromRight(138));
        row.removeFromRight(6);
        patternCombo.setBounds(row);
        r.removeFromTop(6);
    }

    {
        auto row = r.removeFromTop(25);
        voicingLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        strumSpeedCombo.setBounds(row.removeFromRight(138));
        row.removeFromRight(6);
        voicingCombo.setBounds(row);
        r.removeFromTop(6);
    }

    {
        auto row = r.removeFromTop(25);
        rangeLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        rangeModeCombo.setBounds(row.removeFromLeft(178));
        row.removeFromLeft(8);
        if (rangeModeCombo.getSelectedId() == 2) {
            appendCountCombo.setBounds(row.removeFromLeft(110));
        } else {
            startBarSlider.setBounds(row.removeFromLeft(78));
            dashLbl.setBounds(row.removeFromLeft(18));
            endBarSlider.setBounds(row.removeFromLeft(78));
        }
        r.removeFromTop(6);
    }

    followCompanionToggle.setBounds(r.removeFromTop(22));
    companionBadge.setBounds(r.removeFromTop(18).withTrimmedLeft(22));
    r.removeFromTop(5);

    {
        auto togRow = r.removeFromTop(22);
        showDiagramsToggle.setBounds(togRow.removeFromLeft(280));
        syncScaleToggle.setBounds(togRow);
        r.removeFromTop(6);
    }

    placeRow(promptLbl, promptEditor, 25);

    int pid = providerCombo.getSelectedId();
    if (pid == 2) {
        auto row = r.removeFromTop(25);
        modelLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        fetchModelsBtn.setBounds(row.removeFromRight(106));
        row.removeFromRight(6);
        modelCombo.setBounds(row);
        r.removeFromTop(6);
        placeRow(apiKeyLbl, apiKeyEditor, 24);
    } else if (pid == 3) {
        auto row = r.removeFromTop(25);
        endpointLbl.setBounds(row.removeFromLeft(156));
        row.removeFromLeft(8);
        customModelEditor.setBounds(row.removeFromRight(124));
        row.removeFromRight(6);
        endpointEditor.setBounds(row);
        r.removeFromTop(6);
        placeRow(apiKeyLbl, apiKeyEditor, 24);
    }

    auto btnRow = r.removeFromBottom(32);
    r.removeFromBottom(6);
    statusLabel.setBounds(r.removeFromBottom(20));
    r.removeFromBottom(6);
    resultBox.setBounds(r);

    closeBtn.setBounds(btnRow.removeFromRight(76)); btnRow.removeFromRight(6);
    undoBtn.setBounds(btnRow.removeFromRight(76));  btnRow.removeFromRight(6);
    playBtn.setBounds(btnRow.removeFromRight(76));  btnRow.removeFromRight(8);
    regenBtn.setBounds(btnRow.removeFromRight(108)); btnRow.removeFromRight(8);
    generateBtn.setBounds(btnRow);
}

} // namespace notate
