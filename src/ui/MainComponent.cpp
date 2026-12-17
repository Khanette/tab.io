#include "MainComponent.h"

namespace notate {

MainComponent::MainComponent()
    : menuBar(this), inspectorPanel(audioEngine) {
    setLookAndFeel(&lnf);

    // Start with a clean empty song (no demo riff) and show the Guitar Pro 8-style Welcome Screen
    song = Song();
    song.title = "Untitled Tab";
    song.artist = "";
    song.tempo = 120.0;
    song.tracks.push_back(Track::createGuitar6String("Electric Guitar"));
    for (int i = 0; i < 4; ++i)
        song.appendMeasure(4, 4);

    juce::String audioErr;
    if (!audioEngine.initialiseAudio(audioErr))
        setStatusMessage(i18n::tr("Audio device warning: ", "Ses aygıtı uyarısı: ") + audioErr);
    else
        setStatusMessage(i18n::tr("Ready - Load a VST/VST3 instrument on the right panel and press Space to play in real time.",
                                  "Hazır - Sağ panelden kanalınız için VST/VST3 enstrüman yükleyip Space ile gerçek zamanlı çalabilirsiniz."));

    audioEngine.syncTracksWithSong(song);

    // Wire Score callbacks
    scoreComponent.setSong(&song);
    scoreComponent.onSongModified = [this]() { onSongEdited(); };
    scoreComponent.onCursorMoved = [this](const CursorPos& c) {
        if (!audioEngine.isPlaying())
            audioEngine.setPlayheadPosition(c.measureIndex, c.beatIndex, c.trackIndex);
        syncAllUiFromCursor();
    };
    scoreComponent.onAuditionNote = [this](int trackIdx, const Note& note) {
        if (!transportBar.isAuditionEnabled()) return;
        if (trackIdx >= 0 && trackIdx < static_cast<int>(song.tracks.size())) {
            if (!audioEngine.hasTrackInstrument(trackIdx)) {
                setStatusMessage(i18n::tr("No VST/VST3 instrument loaded on this track - click '+ Load VSTi / VST3 Instrument' on the right panel.",
                                          "Bu kanalda VST/VST3 enstrüman yüklü değil - Sağ panelden '+ VSTi / VST3 Enstrüman Yükle' tıklayın."));
                return;
            }
            audioEngine.auditionNote(trackIdx, song.tracks[static_cast<size_t>(trackIdx)], note);
        }
    };
    scoreComponent.onAuditionBeat = [this](int trackIdx, const Beat& beat) {
        if (!transportBar.isAuditionEnabled()) return;
        if (trackIdx >= 0 && trackIdx < static_cast<int>(song.tracks.size()) && audioEngine.hasTrackInstrument(trackIdx))
            audioEngine.auditionBeat(trackIdx, song.tracks[static_cast<size_t>(trackIdx)], beat);
    };
    scoreComponent.onTogglePlay = [this]() {
        if (audioEngine.isPlaying()) audioEngine.pause();
        else {
            auto cur = scoreComponent.getCursor();
            audioEngine.setPlayheadPosition(cur.measureIndex, cur.beatIndex, cur.trackIndex);
            audioEngine.play();
        }
        transportBar.setPlaying(audioEngine.isPlaying());
    };
    scoreComponent.onStopPlay = [this]() {
        audioEngine.stop();
        transportBar.setPlaying(false);
        scoreComponent.setPlayhead(0, 0, false);
        transportBar.setPositionDisplay(1, 1, song.tempo);
    };
    scoreComponent.onStatusHint = [this](const juce::String& msg) {
        setStatusMessage(msg);
    };
    scoreComponent.onRequestAiFill = [this]() { doOpenAiFillDialog(); };
    scoreComponent.onRequestAiRiff = [this]() { doOpenAiRiffDialog(); };
    scoreComponent.onRequestAiStrum = [this]() { doOpenAiStrumDialog(); };
    scoreComponent.onRequestChordDialog = [this]() { doOpenChordDialog(); };
    scoreComponent.onRequestBendDialog = [this]() { doOpenBendDialog(); };
    scoreComponent.onRequestHumanizeDialog = [this]() { doOpenHumanizeDialog(); };
    scoreComponent.onRequestSwingDialog = [this]() { doOpenSwingDialog(); };
    scoreComponent.onVelocityLaneVisibilityChanged = [this](bool vis) {
        techniqueToolbar.setVelocityLaneVisible(vis);
    };

    scoreViewport.setViewedComponent(&scoreComponent, false);
    scoreViewport.setScrollBarsShown(true, true);

    // Wire TransportBar
    transportBar.setTempoValue(song.tempo);
    transportBar.onPlayPause = [this]() {
        if (audioEngine.isPlaying()) {
            audioEngine.pause();
        } else {
            bool anyVst = false;
            for (size_t i = 0; i < song.tracks.size(); ++i)
                if (audioEngine.hasTrackInstrument(static_cast<int>(i))) { anyVst = true; break; }
            if (!anyVst)
                setStatusMessage(i18n::tr("Warning: No VST/VST3 instrument loaded on any track! Load a VST instrument on the right panel.",
                                          "Uyarı: Hiçbir kanalda VST/VST3 enstrüman yüklü değil! Sağ panelden bir VST yükleyin."));
            audioEngine.play();
        }
        transportBar.setPlaying(audioEngine.isPlaying());
        scoreComponent.grabKeyboardFocus();
    };
    transportBar.onStop = [this]() {
        audioEngine.stop();
        transportBar.setPlaying(false);
        scoreComponent.setPlayhead(0, 0, false);
        transportBar.setPositionDisplay(1, 1, song.tempo);
        scoreComponent.grabKeyboardFocus();
    };
    transportBar.onRewind = [this]() {
        audioEngine.setPlayheadPosition(0, 0);
        auto cur = scoreComponent.getCursor();
        cur.measureIndex = 0; cur.beatIndex = 0;
        scoreComponent.setCursor(cur);
        scoreViewport.setViewPosition(0, 0);
    };
    transportBar.onLoopChanged = [this](bool enabled) {
        int lastM = std::max(0, song.getMeasureCount() - 1);
        audioEngine.setLoopMeasures(0, lastM);
        audioEngine.setLoopEnabled(enabled);
        scoreComponent.setLoopRange(enabled, 0, lastM);
    };
    transportBar.onMetronomeChanged = [this](bool enabled) {
        audioEngine.setMetronomeEnabled(enabled);
    };
    transportBar.onTempoChanged = [this](double bpm) {
        if (std::abs(song.tempo - bpm) > 0.001) {
            song.tempo = bpm;
            audioEngine.updateTimeline(song);
            scoreComponent.repaint();
            markDocumentDirty();
        }
    };
    transportBar.onTimeSigChanged = [this](int num, int den) {
        int mIdx = scoreComponent.getCursor().measureIndex;
        song.setMeasureTimeSignature(mIdx, num, den);
        scoreComponent.setCursor(scoreComponent.getCursor());
        onSongEdited();
        scoreComponent.refreshLayout();
        setStatusMessage(i18n::tr("Measure ", "Ölçü ") + juce::String(mIdx + 1) + " -> " +
                         juce::String(num) + "/" + juce::String(den));
    };
    transportBar.onNotationToggle = [this](bool show) {
        scoreComponent.setShowStandardNotation(show);
    };
    transportBar.onZoomChanged = [this](float z) {
        scoreComponent.setZoom(z);
    };
    transportBar.onOpenPluginManager = [this]() {
        openPluginBrowser(scoreComponent.getCursor().trackIndex, true, -1, false);
    };
    transportBar.onOpenAudioSettings = [this]() { openAudioSettings(); };
    transportBar.onOpenPdfImageImport = [this]() { doImportPdfOrImage(); };
    transportBar.onExportWav = [this]() { doExportWav(); };
    transportBar.onAiFill = [this]() { doOpenAiFillDialog(); };
    transportBar.onAiRiff = [this]() { doOpenAiRiffDialog(); };
    transportBar.onAiStrum = [this]() { doOpenAiStrumDialog(); };

    // Wire TechniqueToolbar
    techniqueToolbar.onDurationSelected = [this](Duration d) { scoreComponent.setDurationAtCursor(d); };
    techniqueToolbar.onToggleDot        = [this]() { scoreComponent.toggleDottedAtCursor(); };
    techniqueToolbar.onToggleTriplet    = [this]() { scoreComponent.toggleTripletAtCursor(); };
    techniqueToolbar.onToggleRest       = [this]() { scoreComponent.toggleRestAtCursor(); };
    techniqueToolbar.onToggleTechnique  = [this](const juce::String& t) { scoreComponent.toggleTechniqueAtCursor(t); };
    techniqueToolbar.onOpenBendDialog   = [this]() { doOpenBendDialog(); };
    techniqueToolbar.onToggleDownstrum  = [this]() { scoreComponent.toggleDownstrumAtCursor(); };
    techniqueToolbar.onToggleUpstrum    = [this]() { scoreComponent.toggleUpstrumAtCursor(); };
    techniqueToolbar.onStrumDurationSelected = [this](int div) { scoreComponent.setStrumDurationAtCursor(div); };
    techniqueToolbar.onOpenChordDialog  = [this]() { doOpenChordDialog(); };
    techniqueToolbar.onOpenSwingDialog  = [this]() { doOpenSwingDialog(); };
    techniqueToolbar.onToggleVelocityLane = [this]() {
        scoreComponent.setShowVelocityLane(!scoreComponent.getShowVelocityLane());
    };
    techniqueToolbar.onDynamicSelected  = [this](Dynamic d) { scoreComponent.setDynamicAtCursor(d); };
    techniqueToolbar.onInsertBeat       = [this]() { scoreComponent.insertBeatAfterCursor(); };
    techniqueToolbar.onDeleteBeat       = [this]() { scoreComponent.deleteBeatAtCursor(); };
    techniqueToolbar.onAppendMeasure    = [this]() {
        int num = 4, den = 4;
        if (!song.tracks.empty() && !song.tracks.front().measures.empty()) {
            num = song.tracks.front().measures.back().timeSigNumerator;
            den = song.tracks.front().measures.back().timeSigDenominator;
        }
        song.appendMeasure(num, den);
        onSongEdited();
        scoreComponent.refreshLayout();
    };

    // Wire TrackInspectorPanel
    inspectorPanel.setSongAndTrack(&song, 0);
    inspectorPanel.onTrackSelected = [this](int idx) {
        auto cur = scoreComponent.getCursor();
        cur.trackIndex = idx;
        cur.stringIndex = 0;
        scoreComponent.setCursor(cur);
        scoreComponent.refreshLayout();
        syncAllUiFromCursor();
    };
    inspectorPanel.onAddTrackRequested = [this](const juce::String& type) { addTrackByTemplate(type); };
    inspectorPanel.onDeleteTrackRequested = [this](int idx) { deleteTrack(idx); };
    inspectorPanel.onOpenTrackSettings = [this](int idx) { openTrackSettings(idx); };
    inspectorPanel.onDuplicateTrackRequested = [this](int idx) { duplicateTrack(idx); };
    inspectorPanel.onMoveTrackRequested = [this](int fromIdx, int toIdx) { moveTrack(fromIdx, toIdx); };
    inspectorPanel.onMixerChanged = [this]() {
        audioEngine.updateMixerParams(song);
        markDocumentDirty();
    };
    inspectorPanel.onTrackSettingsChanged = [this]() {
        pushUndoSnapshot();
        audioEngine.updateTimeline(song);
        scoreComponent.setCursor(scoreComponent.getCursor());
        scoreComponent.refreshLayout();
        syncAllUiFromCursor();
    };
    inspectorPanel.onRequestLoadPlugin = [this](int trackIdx, bool isInst, int fxSlot) {
        openPluginBrowser(trackIdx, isInst, fxSlot, true);
    };
    inspectorPanel.onQuickLoadInstrument = [this](int trackIdx, const juce::PluginDescription& desc) {
        if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;
        juce::String err;
        if (audioEngine.loadTrackInstrument(trackIdx, desc, err)) {
            markDocumentDirty();
            inspectorPanel.refreshDisplay();
            syncAllUiFromCursor();
            setStatusMessage(i18n::tr("Built-in Instrument loaded: ", "Dahili Enstrüman yüklendi: ") + desc.name);
            audioEngine.openTrackInstrumentEditor(trackIdx);
        } else {
            juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                i18n::tr("Instrument Load Error", "Enstrüman Yükleme Hatası"), err);
        }
    };
    inspectorPanel.onQuickLoadFx = [this](int trackIdx, int fxSlot, const juce::PluginDescription& desc) {
        if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;
        juce::String err;
        if (audioEngine.loadTrackFx(trackIdx, fxSlot, desc, err)) {
            markDocumentDirty();
            inspectorPanel.refreshDisplay();
            syncAllUiFromCursor();
            setStatusMessage(i18n::tr("Built-in FX loaded: ", "Dahili FX yüklendi: ") + desc.name);
            audioEngine.openTrackFxEditor(trackIdx, fxSlot);
        } else {
            juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                i18n::tr("FX Load Error", "FX Yükleme Hatası"), err);
        }
    };
    inspectorPanel.onMoveFxRequested = [this](int trackIdx, int fromSlot, int toSlot) {
        if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;
        if (fromSlot < 0 || fromSlot >= 4 || toSlot < 0 || toSlot >= 4 || fromSlot == toSlot) return;

        audioEngine.moveTrackFx(trackIdx, fromSlot, toSlot);
        auto& fxList = song.tracks[static_cast<size_t>(trackIdx)].fxPlugins;
        if (fxList.size() < 4) fxList.resize(4);
        auto moved = std::move(fxList[static_cast<size_t>(fromSlot)]);
        if (fromSlot < toSlot) {
            for (int i = fromSlot; i < toSlot; ++i)
                fxList[static_cast<size_t>(i)] = std::move(fxList[static_cast<size_t>(i + 1)]);
        } else {
            for (int i = fromSlot; i > toSlot; --i)
                fxList[static_cast<size_t>(i)] = std::move(fxList[static_cast<size_t>(i - 1)]);
        }
        fxList[static_cast<size_t>(toSlot)] = std::move(moved);

        markDocumentDirty();
        inspectorPanel.refreshDisplay();
        setStatusMessage(i18n::tr("FX moved: Slot ", "FX taşındı: Slot ") + juce::String(fromSlot + 1)
                         + " -> Slot " + juce::String(toSlot + 1));
    };
    inspectorPanel.onOpenArticulationDialog = [this](int trackIdx) {
        openArticulationMapper(trackIdx);
    };

    // Wire Fretboard & Drum Kit Map
    fretboard.onFretClicked = [this](int stringIdx, int fret) {
        auto cur = scoreComponent.getCursor();
        cur.stringIndex = stringIdx;
        scoreComponent.setCursor(cur);
        scoreComponent.setFretAtCursor(fret, false);
        scoreComponent.grabKeyboardFocus();
    };
    fretboard.onDrumPadClicked = [this](int preferredLane, int gmMidiNote) {
        scoreComponent.toggleDrumHitAtCursor(preferredLane, gmMidiNote);
        scoreComponent.grabKeyboardFocus();
    };
    fretboard.onFindScaleRequested = [this]() {
        doFindScale(false, false);
    };
    fretboard.onScaleChanged = [this](int rootPc, int scaleIdx, bool enabled) {
        bool changed = (song.scaleRootPc != rootPc) || (song.scaleIndex != scaleIdx) || (song.scaleEnabled != enabled);
        song.scaleRootPc = rootPc;
        song.scaleIndex = scaleIdx;
        song.scaleEnabled = enabled;
        if (changed)
            markDocumentDirty();
        if (enabled) {
            const auto& lib = getScaleLibrary();
            if (scaleIdx >= 0 && scaleIdx < static_cast<int>(lib.size())) {
                const auto& sc = lib[static_cast<size_t>(scaleIdx)];
                juce::String scName = i18n::isTurkish() ? juce::String::fromUTF8(sc.nameTr) : juce::String(sc.nameEn);
                setStatusMessage(i18n::tr("Fretboard Scale: ", "Klavye Dizisi: ")
                                 + juce::String(pitchClassNameSharp(rootPc)) + " " + scName);
            }
        } else {
            setStatusMessage(i18n::tr("Fretboard scale overlay hidden.", "Klavye dizi gösterimi kapatıldı."));
        }
        scoreComponent.grabKeyboardFocus();
    };

    // Wire Welcome Screen (Start Page)
    welcomeScreen.onNewBlankFile     = [this]() { doNewSong(); };
    welcomeScreen.onOpenFileDialog   = [this]() { doOpenProject(); };
    welcomeScreen.onOpenSpecificFile = [this](const juce::File& f) { openRecentFile(f); };
    welcomeScreen.onOpenTemplateSong = [this](const Song& tpl) { openTemplateSong(tpl); };
    welcomeScreen.onImportGuitarPro  = [this]() { doImportGuitarPro(); };
    welcomeScreen.onImportMidi       = [this]() { doImportMidi(); };
    welcomeScreen.onImportPdfImage   = [this]() { doImportPdfOrImage(); };
    welcomeScreen.onRecentFilesCleared = [this]() { menuItemsChanged(); };

    // Status bar
    statusBar.setFont(juce::Font(13.5f));
    statusBar.setColour(juce::Label::textColourId, theme::textSecondary);
    statusBar.setColour(juce::Label::backgroundColourId, theme::bgPanel.darker(0.10f));

    addAndMakeVisible(menuBar);
    addAndMakeVisible(transportBar);
    addAndMakeVisible(techniqueToolbar);
    addAndMakeVisible(scoreViewport);
    addAndMakeVisible(inspectorPanel);
    addAndMakeVisible(fretboard);
    addAndMakeVisible(statusBar);
    addAndMakeVisible(welcomeScreen);

    pushUndoSnapshot();
    markDocumentClean();
    syncAllUiFromCursor();
    discordPresence.applyConfig(AppSettings::instance().getDiscordConfig());
    discordPresence.start();
    pushDiscordPresenceUpdate(true);
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::MessageManager::callAsync([safeThis]() {
        if (safeThis) safeThis->updateWindowTitle();
    });
    startTimerHz(60);

    setSize(1340, 840);
}

MainComponent::~MainComponent() {
    stopTimer();
    discordPresence.stop();
    closeAllLaunchedDialogs();
    aiFillComp = nullptr;
    aiFillWindow = nullptr;
    aiRiffWindow = nullptr;
    aiStrumWindow = nullptr;
    audioEngine.shutdownAudio();
    setLookAndFeel(nullptr);
}

int MainComponent::findTrackIndexById(const juce::String& trackId) const {
    if (trackId.isEmpty()) return -1;
    for (size_t i = 0; i < song.tracks.size(); ++i)
        if (song.tracks[i].id == trackId)
            return static_cast<int>(i);
    return -1;
}

void MainComponent::trackLaunchedDialog(juce::DialogWindow* dw) {
    openDialogs.erase(std::remove_if(openDialogs.begin(), openDialogs.end(),
        [](const juce::Component::SafePointer<juce::DialogWindow>& p) { return p == nullptr; }),
        openDialogs.end());
    if (dw != nullptr)
        openDialogs.emplace_back(dw);
}

void MainComponent::closeAllLaunchedDialogs() {
    auto copy = std::move(openDialogs);
    openDialogs.clear();
    for (auto& dw : copy) {
        if (dw != nullptr)
            delete dw.getComponent();
    }
}

void MainComponent::resetLoopRange() {
    transportBar.setLoopState(false);
    audioEngine.setLoopEnabled(false);
    int lastM = std::max(0, song.getMeasureCount() - 1);
    audioEngine.setLoopMeasures(0, lastM);
    scoreComponent.setLoopRange(false, 0, lastM);
}

void MainComponent::pushUndoSnapshot() {
    undoStack.push_back(song.toJson());
    undoRevisions.push_back(++nextEditRevision);
    if (undoStack.size() > 60) {
        undoStack.erase(undoStack.begin());
        if (!undoRevisions.empty())
            undoRevisions.erase(undoRevisions.begin());
    }
    redoStack.clear();
    redoRevisions.clear();
    currentEditRevision = undoRevisions.back();
    updateDirtyStateFromRevisions();
}

void MainComponent::performUndo() {
    if (undoStack.size() <= 1) return;
    redoStack.push_back(song.toJson());
    if (!undoRevisions.empty()) {
        redoRevisions.push_back(undoRevisions.back());
        undoRevisions.pop_back();
    }
    undoStack.pop_back();
    Song restored;
    if (Song::fromJson(undoStack.back(), restored)) {
        song = std::move(restored);
        if (!undoRevisions.empty())
            currentEditRevision = undoRevisions.back();
        audioEngine.syncTracksWithSong(song);
        scoreComponent.setSong(&song);
        transportBar.setTempoValue(song.tempo);
        inspectorPanel.setSongAndTrack(&song, scoreComponent.getCursor().trackIndex);
        fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
        syncAllUiFromCursor();
        updateDirtyStateFromRevisions();
        if (aiFillComp) aiFillComp->refreshFromLiveSong(false);
    }
}

void MainComponent::performRedo() {
    if (redoStack.empty()) return;
    juce::var redoVar = std::move(redoStack.back());
    redoStack.pop_back();
    uint64_t redoRev = !redoRevisions.empty() ? redoRevisions.back() : ++nextEditRevision;
    if (!redoRevisions.empty())
        redoRevisions.pop_back();
    Song restored;
    if (Song::fromJson(redoVar, restored)) {
        undoStack.push_back(std::move(redoVar));
        undoRevisions.push_back(redoRev);
        if (undoStack.size() > 60) {
            undoStack.erase(undoStack.begin());
            if (!undoRevisions.empty())
                undoRevisions.erase(undoRevisions.begin());
        }
        currentEditRevision = undoRevisions.back();
        song = std::move(restored);
        audioEngine.syncTracksWithSong(song);
        scoreComponent.setSong(&song);
        transportBar.setTempoValue(song.tempo);
        inspectorPanel.setSongAndTrack(&song, scoreComponent.getCursor().trackIndex);
        fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
        syncAllUiFromCursor();
        updateDirtyStateFromRevisions();
        if (aiFillComp) aiFillComp->refreshFromLiveSong(false);
    }
}

void MainComponent::onSongEdited() {
    pushUndoSnapshot();
    audioEngine.updateTimeline(song);
    syncAllUiFromCursor();
    if (aiFillComp)
        aiFillComp->refreshFromLiveSong(false);
}

void MainComponent::syncAllUiFromCursor() {
    auto cur = scoreComponent.getCursor();
    if (cur.trackIndex < 0 || cur.trackIndex >= static_cast<int>(song.tracks.size())) return;
    const auto& tr = song.tracks[static_cast<size_t>(cur.trackIndex)];
    const Beat* beat = nullptr;
    const Note* note = nullptr;

    bool measureHasSwing = false;
    if (cur.measureIndex < static_cast<int>(tr.measures.size())) {
        const auto& m = tr.measures[static_cast<size_t>(cur.measureIndex)];
        measureHasSwing = (m.swingSubdivision > 0 && m.swingRatioPct > 50.5f);
        transportBar.setTimeSignature(m.timeSigNumerator, m.timeSigDenominator);
        if (cur.beatIndex < static_cast<int>(m.beats.size())) {
            beat = &m.beats[static_cast<size_t>(cur.beatIndex)];
            note = beat->findNoteOnString(cur.stringIndex);
        }
    }

    techniqueToolbar.syncFromBeat(beat, note, measureHasSwing);
    fretboard.setTrackAndBeat(&tr, beat, cur.stringIndex);

    if (!audioEngine.isPlaying())
        transportBar.setPositionDisplay(cur.measureIndex + 1, cur.beatIndex + 1, song.tempo);

    juce::String vsti = audioEngine.getTrackInstrumentName(cur.trackIndex);
    juce::String noteDesc;
    if (tr.isPercussion) {
        if (note) {
            int outVel = tr.articulation.computeMidiVelocity(*note, false, true);
            juce::String drumName;
            if (const auto* dp = findDrumPieceByMidi(note->fret))
                drumName = i18n::isTurkish() ? juce::String::fromUTF8(dp->nameTr) : juce::String(dp->nameEn);
            else
                drumName = i18n::tr("GM Drum #", "GM Davul #") + juce::String(note->fret);
            int outMidi = tr.articulation.resolveDrumMidiNote(note->fret);
            juce::String mapTag = (outMidi != note->fret)
                ? ("MIDI -> " + juce::String(outMidi) + " (" + midiNoteToKontaktName(outMidi) + ") | ")
                : "";
            noteDesc = juce::String(note->fret) + ": " + drumName
                + " [" + mapTag + "Ch " + juce::String(tr.midiChannel) + " | Vel " + juce::String(outVel) + "]";
        } else {
            noteDesc = i18n::tr("Drum Lane ", "Davul Satırı ") + juce::String(cur.stringIndex + 1)
                + " (" + juce::String(getDrumLaneLabel(cur.stringIndex)) + ") [" + i18n::tr("Empty", "Boş") + "]";
        }
    } else if (note) {
        int outVel = tr.articulation.computeMidiVelocity(*note, false, tr.isPercussion);
        int outCh = (!tr.isPercussion && tr.articulation.midiGuitarModePerString)
            ? std::clamp(cur.stringIndex + 1, 1, 16) : tr.midiChannel;
        juce::String artTag = note->isDead ? "Dead/Mute"
            : (note->isPalmMute ? "Palm Mute"
            : (note->harmonicType == HarmonicType::Pinch ? "Squeal/P.H."
            : (note->harmonicType == HarmonicType::Natural ? "Harmonic" : "Sustain")));
        juce::String strumTag = (beat && beat->downstroke) ? " | Downstrum"
            : ((beat && beat->upstroke) ? " | Upstrum" : "");
        noteDesc = i18n::tr("String ", "Tel ") + juce::String(cur.stringIndex + 1)
            + i18n::tr(", Fret ", ", Perde ") + juce::String(note->fret)
            + " (" + midiNoteToName(tr.getMidiNoteFor(cur.stringIndex, note->fret)) + ")"
            + " [Ch " + juce::String(outCh) + " | Vel " + juce::String(outVel) + " -> " + artTag + strumTag + "]";
    } else {
        noteDesc = i18n::tr("String ", "Tel ") + juce::String(cur.stringIndex + 1)
            + " [" + i18n::tr("Empty", "Boş") + "]";
    }
    setStatusMessage(tr.name + "  |  " + (vsti.isNotEmpty() ? ("VST: " + vsti) : i18n::tr("No VST", "VST Yok"))
        + "  |  " + noteDesc);
}

juce::String MainComponent::getDocumentDisplayName() const {
    if (currentProjectFile != juce::File())
        return currentProjectFile.getFileName();
    auto t = song.title.trim();
    return t.isNotEmpty() ? t : juce::String("Untitled Tab");
}

void MainComponent::markDocumentDirty() {
    forceDirty = true;
    if (!hasUnsavedChanges) {
        hasUnsavedChanges = true;
        updateWindowTitle();
    }
}

void MainComponent::markDocumentClean() {
    savedEditRevision = currentEditRevision;
    forceDirty = false;
    hasUnsavedChanges = false;
    updateWindowTitle();
}

void MainComponent::updateDirtyStateFromRevisions() {
    bool dirty = forceDirty || (currentEditRevision != savedEditRevision);
    if (dirty != hasUnsavedChanges) {
        hasUnsavedChanges = dirty;
        updateWindowTitle();
    }
}

void MainComponent::updateWindowTitle() {
    if (auto* dw = findParentComponentOfClass<juce::DocumentWindow>()) {
        if (welcomeMode && !hasUnsavedChanges) {
            dw->setName("tab.io");
            return;
        }
        dw->setName("tab.io - " + getDocumentDisplayName() + (hasUnsavedChanges ? "*" : ""));
    }
}

void MainComponent::requestQuitWithSavePrompt(std::function<void()> onConfirmQuit) {
    if (!hasUnsavedChanges) {
        if (onConfirmQuit) onConfirmQuit();
        return;
    }
    if (quitPromptActive)
        return;

    quitPromptActive = true;
    audioEngine.stop();
    transportBar.setPlaying(false);

    auto opts = juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle("Unsaved Changes")
        .withMessage("You have unsaved changes in \"" + getDocumentDisplayName()
                     + "\".\nDo you want to save before exiting?")
        .withButton("Save")
        .withButton("Don't Save")
        .withButton("Cancel")
        .withAssociatedComponent(this);

    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::AlertWindow::showAsync(opts, [safeThis, onConfirmQuit = std::move(onConfirmQuit)](int result) mutable {
        if (!safeThis) return;
        if (result == 1) {
            // Save first, and only exit if saving succeeds (cancel Save As -> stay in app)
            safeThis->doSaveProject(false, [safeThis, onConfirmQuit = std::move(onConfirmQuit)](bool saved) {
                if (safeThis)
                    safeThis->quitPromptActive = false;
                if (saved && onConfirmQuit)
                    onConfirmQuit();
            });
        } else if (result == 2) {
            // Don't Save -> exit immediately
            safeThis->quitPromptActive = false;
            if (onConfirmQuit) onConfirmQuit();
        } else {
            // Cancel (or Escape) -> keep editing
            safeThis->quitPromptActive = false;
        }
    });
}

void MainComponent::applyLanguage() {
    menuItemsChanged();
    transportBar.applyLanguage();
    techniqueToolbar.applyLanguage();
    inspectorPanel.applyLanguage();
    fretboard.applyLanguage();
    welcomeScreen.applyLanguage();
    scoreComponent.repaint();
    syncAllUiFromCursor();

    // If non-modal AI window is open, recreate it cleanly in the newly chosen language
    if (aiFillWindow) {
        aiFillComp = nullptr;
        aiFillWindow = nullptr;
        doOpenAiFillDialog();
    }

    setStatusMessage(i18n::tr("Language changed to English.", "Dil Türkçe olarak değiştirildi."));
}

void MainComponent::setStatusMessage(const juce::String& msg) {
    statusBar.setText("  " + msg, juce::dontSendNotification);
}

void MainComponent::timerCallback() {
    if (audioEngine.isExportSessionActive())
        return;

    transportBar.setMasterLevel(audioEngine.getMasterPeak());
    inspectorPanel.updateMeters();

    bool isPlaying = audioEngine.isPlaying();
    transportBar.setPlaying(isPlaying);

    if (isPlaying) {
        wasPlayingLastTick = true;
        auto cur = scoreComponent.getCursor();
        int mIdx = 0, bIdx = -1;
        double curQ = 0.0;
        audioEngine.getPlayheadPositionForTrack(cur.trackIndex, mIdx, bIdx, curQ);
        scoreComponent.setPlayhead(mIdx, std::max(0, bIdx), true);
        transportBar.setPositionDisplay(mIdx + 1, std::max(0, bIdx) + 1, song.getMeasureTempo(mIdx));

        // Update Fretboard live with EVERY played beat of the active track (not just Track 0!)
        if (cur.trackIndex >= 0 && cur.trackIndex < static_cast<int>(song.tracks.size())) {
            const auto& tr = song.tracks[static_cast<size_t>(cur.trackIndex)];
            const Beat* playedBeat = nullptr;
            if (mIdx >= 0 && mIdx < static_cast<int>(tr.measures.size())) {
                const auto& meas = tr.measures[static_cast<size_t>(mIdx)];
                if (bIdx >= 0 && bIdx < static_cast<int>(meas.beats.size()))
                    playedBeat = &meas.beats[static_cast<size_t>(bIdx)];
            }
            fretboard.setTrackAndBeat(&tr, playedBeat, cur.stringIndex, false);
        }

        // Smooth auto-scroll when measure moves off screen
        if (mIdx != lastAutoScrolledMeasure) {
            lastAutoScrolledMeasure = mIdx;
            auto mBounds = scoreComponent.getMeasureBounds(mIdx);
            if (!mBounds.isEmpty()) {
                int viewY = scoreViewport.getViewPositionY();
                int viewH = scoreViewport.getViewHeight();
                if (mBounds.getY() < viewY || mBounds.getBottom() > viewY + viewH)
                    scoreViewport.setViewPosition(0, std::max(0, mBounds.getY() - 40));
            }
        }
    } else {
        scoreComponent.setPlayhead(0, 0, false);
        lastAutoScrolledMeasure = -1;
        if (wasPlayingLastTick) {
            wasPlayingLastTick = false;
            syncAllUiFromCursor();
        }
    }

    pushDiscordPresenceUpdate(false);
}

void MainComponent::addTrackByTemplate(const juce::String& type) {
    int n = static_cast<int>(song.tracks.size()) + 1;
    Track t;
    if (type == "dropd") t = Track::createDropDGuitar("Guitar Drop D " + juce::String(n));
    else if (type == "guitar7") t = Track::createGuitar7String("7-String Guitar " + juce::String(n));
    else if (type == "guitar8") t = Track::createGuitar8String("8-String Guitar " + juce::String(n));
    else if (type == "bass4") t = Track::createBass4String("Bass Guitar " + juce::String(n));
    else if (type == "bass5") t = Track::createBass5String("5-String Bass " + juce::String(n));
    else if (type == "oud_tr") t = Track::createTurkishOud(i18n::tr("Turkish Oud ", "Türk Udu ") + juce::String(n));
    else if (type == "oud_ar") t = Track::createArabicOud(i18n::tr("Arabic Oud ", "Arap Udu ") + juce::String(n));
    else if (type == "drums") t = Track::createDrums("Drums " + juce::String(n));
    else t = Track::createGuitar6String("Electric Guitar " + juce::String(n));

    if (!t.isPercussion) {
        int ch = n;
        if (ch == 10) ch = 11; // Keep Ch 10 reserved for GM drums
        t.midiChannel = std::clamp(ch, 1, 16);
    }

    song.tracks.push_back(std::move(t));
    song.ensureUniformMeasureCount();
    pushUndoSnapshot();
    audioEngine.syncTracksWithSong(song);

    int newIdx = static_cast<int>(song.tracks.size()) - 1;
    auto cur = scoreComponent.getCursor();
    cur.trackIndex = newIdx;
    cur.stringIndex = 0;
    scoreComponent.setCursor(cur);
    scoreComponent.refreshLayout();
    inspectorPanel.setSongAndTrack(&song, newIdx);
    syncAllUiFromCursor();
    if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
}

void MainComponent::duplicateTrack(int trackIdx) {
    if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;

    audioEngine.panicAllNotesOff();
    Track copy = song.tracks[static_cast<size_t>(trackIdx)];
    copy.id = juce::Uuid().toString();
    copy.name = copy.name + " (Copy)";
    copy.instrumentPlugin.clear();
    for (auto& fx : copy.fxPlugins) fx.clear();

    song.tracks.insert(song.tracks.begin() + trackIdx + 1, std::move(copy));
    song.ensureUniformMeasureCount();
    pushUndoSnapshot();
    audioEngine.syncTracksWithSong(song);

    int newIdx = trackIdx + 1;
    auto cur = scoreComponent.getCursor();
    cur.trackIndex = newIdx;
    cur.stringIndex = 0;
    scoreComponent.setCursor(cur);
    scoreComponent.refreshLayout();
    inspectorPanel.setSongAndTrack(&song, newIdx);
    syncAllUiFromCursor();
    if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
    setStatusMessage(i18n::tr("Track duplicated.", "Kanal çoğaltıldı."));
}

void MainComponent::moveTrack(int fromIdx, int toIdx) {
    int n = static_cast<int>(song.tracks.size());
    if (fromIdx < 0 || fromIdx >= n || toIdx < 0 || toIdx >= n || fromIdx == toIdx) return;

    audioEngine.panicAllNotesOff();
    Track moved = std::move(song.tracks[static_cast<size_t>(fromIdx)]);
    song.tracks.erase(song.tracks.begin() + fromIdx);
    song.tracks.insert(song.tracks.begin() + toIdx, std::move(moved));
    pushUndoSnapshot();

    audioEngine.syncTracksWithSong(song);

    auto cur = scoreComponent.getCursor();
    cur.trackIndex = toIdx;
    scoreComponent.setCursor(cur);
    scoreComponent.refreshLayout();
    inspectorPanel.setSongAndTrack(&song, toIdx);
    syncAllUiFromCursor();
    if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
}

void MainComponent::deleteTrack(int trackIdx) {
    if (song.tracks.size() <= 1) {
        setStatusMessage(i18n::tr("Cannot delete the only track.", "Tek kalan kanal silinemez."));
        return;
    }
    if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;

    juce::String trackId = song.tracks[static_cast<size_t>(trackIdx)].id;
    juce::String trackName = song.tracks[static_cast<size_t>(trackIdx)].name;
    auto opts = juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon)
        .withTitle(i18n::tr("Delete Track", "Kanalı Sil"))
        .withMessage(i18n::tr("Are you sure you want to delete track \"", "Şu kanalı silmek istediğinize emin misiniz: \"")
                     + trackName + i18n::tr("\"? (You can undo with Ctrl+Z)", "\"? (Ctrl+Z ile geri alabilirsiniz)"))
        .withButton(i18n::tr("Delete", "Sil"))
        .withButton(i18n::tr("Cancel", "İptal"));

    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::AlertWindow::showAsync(opts, [safeThis, trackId, trackName](int result) {
        if (!safeThis || result != 1) return;
        int curIdx = safeThis->findTrackIndexById(trackId);
        if (safeThis->song.tracks.size() <= 1 || curIdx < 0)
            return;

        safeThis->audioEngine.stop();
        safeThis->song.tracks.erase(safeThis->song.tracks.begin() + curIdx);
        safeThis->pushUndoSnapshot();
        safeThis->audioEngine.syncTracksWithSong(safeThis->song);

        int nextIdx = std::clamp(curIdx, 0, static_cast<int>(safeThis->song.tracks.size()) - 1);
        auto cur = safeThis->scoreComponent.getCursor();
        cur.trackIndex = nextIdx;
        cur.stringIndex = 0;
        safeThis->scoreComponent.setCursor(cur);
        safeThis->scoreComponent.refreshLayout();
        safeThis->inspectorPanel.setSongAndTrack(&safeThis->song, nextIdx);
        safeThis->syncAllUiFromCursor();
        if (safeThis->aiFillComp) safeThis->aiFillComp->refreshFromLiveSong(true);
        safeThis->setStatusMessage(i18n::tr("Track deleted: ", "Kanal silindi: ") + trackName);
    });
}

void MainComponent::openTrackSettings(int trackIdx) {
    if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;
    juce::String trackId = song.tracks[static_cast<size_t>(trackIdx)].id;
    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = i18n::tr("Track Settings - ", "Kanal Ayarları - ")
                     + song.tracks[static_cast<size_t>(trackIdx)].name;
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    juce::Component::SafePointer<MainComponent> safeThis(this);
    auto* comp = new TrackPropertiesDialogComponent(song.tracks[static_cast<size_t>(trackIdx)],
        [safeThis, trackId](const Track& updated) {
            if (!safeThis) return;
            int idx = safeThis->findTrackIndexById(trackId);
            if (idx < 0) return;
            auto& dst = safeThis->song.tracks[static_cast<size_t>(idx)];
            dst.name = updated.name;
            dst.colour = updated.colour;
            dst.isPercussion = updated.isPercussion;
            dst.isOud = updated.isOud;
            dst.clef = updated.clef;
            dst.stringTuning = updated.stringTuning;
            dst.capo = updated.capo;
            dst.fretCount = updated.fretCount;
            dst.midiChannel = updated.midiChannel;
            dst.articulation = updated.articulation;

            // Clamp any notes that belonged to removed strings if string count decreased
            int maxStr = std::max(1, dst.getStringCount());
            for (auto& meas : dst.measures) {
                for (auto& beat : meas.beats) {
                    beat.notes.erase(std::remove_if(beat.notes.begin(), beat.notes.end(),
                        [maxStr](const Note& n) { return n.stringIndex >= maxStr; }), beat.notes.end());
                    if (beat.notes.empty()) beat.isRest = true;
                }
            }

            safeThis->pushUndoSnapshot();
            safeThis->audioEngine.updateTimeline(safeThis->song);
            auto cur = safeThis->scoreComponent.getCursor();
            cur.stringIndex = std::clamp(cur.stringIndex, 0, maxStr - 1);
            safeThis->scoreComponent.setCursor(cur);
            safeThis->scoreComponent.refreshLayout();
            safeThis->inspectorPanel.refreshDisplay();
            safeThis->syncAllUiFromCursor();
            if (safeThis->aiFillComp) safeThis->aiFillComp->refreshFromLiveSong(true);
            safeThis->setStatusMessage(i18n::tr("Track settings updated: ", "Kanal ayarları güncellendi: ") + dst.name);
        });

    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}

void MainComponent::doOpenChordDialog() {
    auto cur = scoreComponent.getCursor();
    if (cur.trackIndex < 0 || cur.trackIndex >= static_cast<int>(song.tracks.size()))
        return;

    const auto& tr = song.tracks[static_cast<size_t>(cur.trackIndex)];
    if (tr.isPercussion) {
        setStatusMessage(i18n::tr("Chord Diagrams are available on Guitar / Bass tracks.",
                                  "Akor diyagramları sadece Gitar / Bas kanallarında kullanılabilir."));
        return;
    }

    const Beat* curBeat = nullptr;
    if (cur.measureIndex >= 0 && cur.measureIndex < static_cast<int>(tr.measures.size())) {
        const auto& m = tr.measures[static_cast<size_t>(cur.measureIndex)];
        if (cur.beatIndex >= 0 && cur.beatIndex < static_cast<int>(m.beats.size()))
            curBeat = &m.beats[static_cast<size_t>(cur.beatIndex)];
    }

    int trackIdx = cur.trackIndex;
    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = i18n::tr("Chord Diagram & Library - ", "Akor Diyagramı ve Kütüphanesi - ") + tr.name;
    opts.dialogBackgroundColour = theme::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    auto* comp = new ChordDialogComponent(
        tr,
        curBeat,
        [this](const ChordApplyPayload& payload) {
            if (payload.clearOnly) {
                scoreComponent.clearChordAtCursor();
                setStatusMessage(i18n::tr("Chord removed.", "Akor kaldırıldı."));
            } else {
                scoreComponent.applyChordAtCursor(payload.chordName, payload.frets,
                                                  payload.writeNotes, payload.showDiagram,
                                                  payload.addDownstrum, payload.strumDuration);
                setStatusMessage(i18n::tr("Chord applied: ", "Akor uygulandı: ") + payload.chordName);
            }
            scoreComponent.grabKeyboardFocus();
        },
        [this, trackIdx](const std::vector<int>& frets, int strumDiv) {
            if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;
            const auto& tRef = song.tracks[static_cast<size_t>(trackIdx)];
            Beat preview;
            preview.duration = Duration::Half;
            preview.downstroke = true;
            preview.strumDuration = std::clamp(strumDiv, 4, 128);
            for (int s = 0; s < tRef.getStringCount() && s < static_cast<int>(frets.size()); ++s) {
                if (frets[static_cast<size_t>(s)] >= 0)
                    preview.setNote(s, std::clamp(frets[static_cast<size_t>(s)], 0, tRef.fretCount));
            }
            if (!preview.notes.empty()) {
                if (audioEngine.hasTrackInstrument(trackIdx))
                    audioEngine.auditionBeat(trackIdx, tRef, preview);
                else
                    setStatusMessage(i18n::tr("Load a VST instrument on the right panel to hear chord preview.",
                                              "Akor önizlemesini duymak için sağ panelden bir VST enstrüman yükleyin."));
            }
        });

    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}

void MainComponent::doOpenBendDialog() {
    auto cur = scoreComponent.getCursor();
    if (cur.trackIndex < 0 || cur.trackIndex >= static_cast<int>(song.tracks.size()))
        return;

    const auto& tr = song.tracks[static_cast<size_t>(cur.trackIndex)];
    if (tr.isPercussion) {
        setStatusMessage(i18n::tr("Bend Editor is available on Guitar, Bass & Oud tracks.",
                                  "Bend Düzenleyici Gitar, Bas ve Ud kanallarında kullanılabilir."));
        return;
    }

    Note sampleNote;
    int noteCount = 0;
    if (!scoreComponent.getBendTargetSummary(sampleNote, noteCount)) {
        setStatusMessage(i18n::tr("Place cursor on a note (or select notes) to open the Bend Editor.",
                                  "Bend Düzenleyiciyi açmak için imleci bir notanın üzerine getirin (veya notaları seçin)."));
        return;
    }

    int trackIdx = cur.trackIndex;
    juce::String trackId = tr.id;
    bool hasVst = audioEngine.hasTrackInstrument(trackIdx);

    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = i18n::tr("Bend & Pitch Curve Editor - ", "Bend & Perde Eğrisi Düzenleyici - ") + tr.name;
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    juce::Component::SafePointer<MainComponent> safeThis(this);
    auto* comp = new BendDialogComponent(
        tr,
        sampleNote,
        noteCount,
        hasVst,
        [safeThis, trackId, trackIdx](const BendEditResult& res) {
            if (!safeThis) return;
            int resolvedIdx = trackId.isNotEmpty() ? safeThis->findTrackIndexById(trackId) : trackIdx;
            if (res.articulationChanged && resolvedIdx >= 0 && resolvedIdx < static_cast<int>(safeThis->song.tracks.size())) {
                auto& dstArt = safeThis->song.tracks[static_cast<size_t>(resolvedIdx)].articulation;
                dstArt.mpeMode = res.mpeMode;
                dstArt.midiGuitarModePerString = res.midiGuitarModePerString;
                dstArt.pitchBendRangeSemitones = std::clamp(res.pitchBendRangeSemitones, 1, 48);
                dstArt.sendPitchBendRangeRpn = res.sendPitchBendRangeRpn;
                safeThis->markDocumentDirty();
            }

            safeThis->scoreComponent.applyBendToSelection(res.removed, res.bendType, res.bendSemitones,
                                                          res.bendPoints, res.bendCurveSmoothness, res.bendVibratoOnPeak);
            if (res.removed) {
                safeThis->setStatusMessage(i18n::tr("Bend removed.", "Bend kaldırıldı."));
            } else {
                juce::String modeTag = res.mpeMode ? "MPE" : (res.midiGuitarModePerString ? "MIDI Guitar" : "MIDI");
                safeThis->setStatusMessage(
                    i18n::tr("Bend applied: ", "Bend uygulandı: ")
                    + Note::formatBendStepsLabel(res.bendSemitones)
                    + " (+" + juce::String(res.bendSemitones, 2) + " st)  ["
                    + modeTag + " +/-" + juce::String(res.pitchBendRangeSemitones) + " st]");
            }
            safeThis->scoreComponent.grabKeyboardFocus();
        },
        [safeThis, trackId, trackIdx](const Note& previewNote, const ArticulationMap& previewArt, double durSec) {
            if (!safeThis) return;
            int resolvedIdx = trackId.isNotEmpty() ? safeThis->findTrackIndexById(trackId) : trackIdx;
            if (resolvedIdx < 0 || resolvedIdx >= static_cast<int>(safeThis->song.tracks.size()))
                return;
            if (!safeThis->audioEngine.hasTrackInstrument(resolvedIdx)) {
                safeThis->setStatusMessage(i18n::tr("Load a VST instrument on the right panel to audition bends live.",
                                                    "Bend önizlemesini duymak için sağ panelden bir VST enstrüman yükleyin."));
                return;
            }
            Track tempTrack = safeThis->song.tracks[static_cast<size_t>(resolvedIdx)];
            tempTrack.articulation = previewArt;
            safeThis->audioEngine.auditionBendNote(resolvedIdx, tempTrack, previewNote, durSec);
        });

    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}

void MainComponent::doOpenHumanizeDialog() {
    if (song.tracks.empty()) return;

    auto cur = scoreComponent.getCursor();
    int trackIdx = std::clamp(cur.trackIndex, 0, static_cast<int>(song.tracks.size()) - 1);
    const auto& tr = song.tracks[static_cast<size_t>(trackIdx)];
    int maxM = std::max(0, static_cast<int>(tr.measures.size()) - 1);

    int mStart = std::clamp(cur.measureIndex, 0, maxM);
    int mEnd = mStart;
    bool hasSel = scoreComponent.hasSelection();
    if (hasSel) {
        scoreComponent.getSelectedMeasureRange(mStart, mEnd);
        mStart = std::clamp(mStart, 0, maxM);
        mEnd = std::clamp(mEnd, mStart, maxM);
    }

    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = i18n::tr("Humanize Performance", "İnsanlaştır (Humanize)");
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    auto* comp = new HumanizeDialogComponent(
        song,
        trackIdx,
        mStart,
        mEnd,
        hasSel,
        [this](const juce::String& statusMsg) {
            onSongEdited();
            scoreComponent.repaint();
            setStatusMessage(statusMsg);
        });

    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}

void MainComponent::doOpenSwingDialog() {
    if (song.tracks.empty()) return;

    auto cur = scoreComponent.getCursor();
    int trackIdx = std::clamp(cur.trackIndex, 0, static_cast<int>(song.tracks.size()) - 1);
    const auto& tr = song.tracks[static_cast<size_t>(trackIdx)];
    int maxM = std::max(0, static_cast<int>(tr.measures.size()) - 1);

    int mStart = std::clamp(cur.measureIndex, 0, maxM);
    int bStart = std::max(0, cur.beatIndex);
    int mEnd = mStart;
    int bEnd = bStart;
    bool hasSel = scoreComponent.hasSelection();
    if (hasSel) {
        scoreComponent.getSelectedBeatRange(mStart, bStart, mEnd, bEnd);
        mStart = std::clamp(mStart, 0, maxM);
        mEnd = std::clamp(mEnd, mStart, maxM);
    }

    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = i18n::tr("Swing Feel & Groove Module", "Swing & Groove Modülü");
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    juce::Component::SafePointer<MainComponent> safeThis(this);
    auto* comp = new SwingDialogComponent(
        song,
        trackIdx,
        mStart,
        bStart,
        mEnd,
        bEnd,
        hasSel,
        [safeThis](const juce::String& statusMsg) {
            if (!safeThis) return;
            safeThis->onSongEdited();
            safeThis->scoreComponent.repaint();
            safeThis->setStatusMessage(statusMsg);
        },
        [safeThis](int startM) {
            if (!safeThis) return;
            int clampedM = std::clamp(startM, 0, std::max(0, safeThis->song.getMeasureCount() - 1));
            safeThis->audioEngine.stop();
            safeThis->audioEngine.setPlayheadPosition(clampedM, 0);
            safeThis->audioEngine.play();
            safeThis->transportBar.setPlaying(safeThis->audioEngine.isPlaying());
        },
        [safeThis]() {
            if (!safeThis) return;
            safeThis->audioEngine.stop();
            safeThis->transportBar.setPlaying(false);
            safeThis->scoreComponent.setPlayhead(0, 0, false);
        },
        [safeThis]() -> bool {
            return safeThis && safeThis->audioEngine.isPlaying();
        });

    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}

void MainComponent::doFindScale(bool forceCurrentMeasureOnly, bool forceWholeTrack) {
    auto cur = scoreComponent.getCursor();
    if (cur.trackIndex < 0 || cur.trackIndex >= static_cast<int>(song.tracks.size()))
        return;

    const auto& tr = song.tracks[static_cast<size_t>(cur.trackIndex)];
    if (tr.isPercussion) {
        setStatusMessage(i18n::tr("Find Scale is available on Guitar / Bass / Oud tracks.",
                                  "Dizi Bul (Find Scale) sadece Gitar / Bas / Ud kanallarında kullanılabilir."));
        return;
    }
    if (tr.measures.empty()) return;

    // Ensure fretboard is visible so user sees the detected scale immediately
    if (!showFretboard) {
        showFretboard = true;
        resized();
    }

    int mStart = 0;
    int mEnd = static_cast<int>(tr.measures.size()) - 1;
    juce::String scopeLabel;

    if (forceCurrentMeasureOnly) {
        mStart = std::clamp(cur.measureIndex, 0, mEnd);
        mEnd = mStart;
        scopeLabel = i18n::tr("Measure ", "Ölçü ") + juce::String(mStart + 1);
    } else if (!forceWholeTrack && scoreComponent.hasSelection()) {
        scoreComponent.getSelectedMeasureRange(mStart, mEnd);
        mStart = std::clamp(mStart, 0, static_cast<int>(tr.measures.size()) - 1);
        mEnd   = std::clamp(mEnd, mStart, static_cast<int>(tr.measures.size()) - 1);
        scopeLabel = (mStart == mEnd)
            ? (i18n::tr("Selected Bar ", "Seçili Ölçü ") + juce::String(mStart + 1))
            : (i18n::tr("Selected Bars ", "Seçili Ölçüler ") + juce::String(mStart + 1) + "-" + juce::String(mEnd + 1));
    } else {
        scopeLabel = i18n::tr("All Bars 1-", "Tüm Ölçüler 1-") + juce::String(mEnd + 1);
    }

    auto matches = findScalesInTrack(tr, mStart, mEnd, 10);
    if (matches.empty()) {
        setStatusMessage(i18n::tr("No notes found in ", "Notalar bulunamadı: ") + scopeLabel
                         + i18n::tr(" — write some notes first to detect the scale.",
                                    " — dizi tahmini için önce birkaç nota yazın."));
        return;
    }

    const auto& lib = getScaleLibrary();
    auto formatMatchText = [&](const ScaleMatch& sm) {
        const auto& sc = lib[static_cast<size_t>(sm.scaleIndex)];
        juce::String scName = i18n::isTurkish() ? juce::String::fromUTF8(sc.nameTr) : juce::String(sc.nameEn);
        return juce::String(pitchClassNameSharp(sm.rootPc)) + " " + scName
             + "  (" + juce::String(static_cast<int>(std::round(sm.matchPercent))) + "%  -  "
             + juce::String(sm.inScaleNotes) + "/" + juce::String(sm.totalNotes) + ")";
    };

    // Auto-apply top #1 match immediately onto the fretboard
    const auto& best = matches.front();
    juce::String bestSummary = i18n::tr("Detected [", "Tahmin [") + scopeLabel + "]: " + formatMatchText(best);
    song.scaleRootPc = best.rootPc;
    song.scaleIndex = best.scaleIndex;
    song.scaleEnabled = true;
    fretboard.setScaleSelection(best.rootPc, best.scaleIndex, true, bestSummary);
    setStatusMessage(bestSummary);

    // Show Guitar Pro-style ranked popup list so user can pick any top match or switch scope
    juce::PopupMenu menu;
    menu.addSectionHeader(i18n::tr("Find Scale Results — ", "Dizi Tahmin Sonuçları — ") + scopeLabel);
    for (int i = 0; i < static_cast<int>(matches.size()); ++i) {
        juce::String prefix = (i == 0) ? "1. " : (juce::String(i + 1) + ". ");
        menu.addItem(100 + i, prefix + formatMatchText(matches[static_cast<size_t>(i)]), true, i == 0);
    }

    menu.addSeparator();
    menu.addItem(201, i18n::tr("Analyze Current Measure Only (Bar ", "Sadece Mevcut Ölçüyü Analiz Et (Ölçü ")
                      + juce::String(cur.measureIndex + 1) + ")");
    menu.addItem(202, i18n::tr("Analyze Entire Track (Bars 1-", "Tüm Kanalı Analiz Et (Ölçü 1-")
                      + juce::String(static_cast<int>(tr.measures.size())) + ")");

    auto opts = juce::PopupMenu::Options();
    if (auto* btn = fretboard.getFindScaleButtonComponent())
        opts = opts.withTargetComponent(btn);

    menu.showMenuAsync(opts, [this, matches, scopeLabel](int res) {
        if (res >= 100 && res < 100 + static_cast<int>(matches.size())) {
            const auto& chosen = matches[static_cast<size_t>(res - 100)];
            const auto& libRef = getScaleLibrary();
            const auto& sc = libRef[static_cast<size_t>(chosen.scaleIndex)];
            juce::String scName = i18n::isTurkish() ? juce::String::fromUTF8(sc.nameTr) : juce::String(sc.nameEn);
            juce::String txt = i18n::tr("Scale [", "Dizi [") + scopeLabel + "]: "
                + juce::String(pitchClassNameSharp(chosen.rootPc)) + " " + scName
                + " (" + juce::String(static_cast<int>(std::round(chosen.matchPercent))) + "%)";
            song.scaleRootPc = chosen.rootPc;
            song.scaleIndex = chosen.scaleIndex;
            song.scaleEnabled = true;
            fretboard.setScaleSelection(chosen.rootPc, chosen.scaleIndex, true, txt);
            setStatusMessage(txt);
            scoreComponent.grabKeyboardFocus();
        } else if (res == 201) {
            doFindScale(true, false);
        } else if (res == 202) {
            doFindScale(false, true);
        }
    });
}

void MainComponent::openPluginBrowser(int targetTrackIdx, bool isInstrument, int fxSlot, bool pickerMode) {
    auto filter = pickerMode
        ? (isInstrument ? PluginManagerComponent::FilterMode::Instruments : PluginManagerComponent::FilterMode::Effects)
        : PluginManagerComponent::FilterMode::All;

    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = pickerMode
        ? (isInstrument
            ? i18n::tr("Load VSTi / VST3 Instrument (Real-Time)", "VSTi / VST3 Enstrüman Yükle (Gerçek Zamanlı)")
            : (i18n::tr("Load VST / VST3 FX into Slot ", "VST / VST3 Efekt Yükle — Slot ") + juce::String(fxSlot + 1)))
        : i18n::tr("VST2 & VST3 Plugin Scanner & Manager", "VST2 & VST3 Eklenti Tarayıcı ve Yönetici");
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;

    juce::String trackId = (targetTrackIdx >= 0 && targetTrackIdx < static_cast<int>(song.tracks.size()))
        ? song.tracks[static_cast<size_t>(targetTrackIdx)].id : juce::String();
    juce::Component::SafePointer<MainComponent> safeThis(this);
    auto* comp = new PluginManagerComponent(audioEngine.getVstManager(), filter, pickerMode,
        [safeThis, trackId, targetTrackIdx, isInstrument, fxSlot](const juce::PluginDescription& desc) {
            if (!safeThis) return;
            int resolvedIdx = trackId.isNotEmpty() ? safeThis->findTrackIndexById(trackId) : targetTrackIdx;
            if (resolvedIdx < 0 || resolvedIdx >= static_cast<int>(safeThis->song.tracks.size())) return;
            juce::String err;
            bool ok = false;
            if (isInstrument)
                ok = safeThis->audioEngine.loadTrackInstrument(resolvedIdx, desc, err);
            else
                ok = safeThis->audioEngine.loadTrackFx(resolvedIdx, fxSlot, desc, err);

            if (ok) {
                safeThis->markDocumentDirty();
                safeThis->inspectorPanel.refreshDisplay();
                safeThis->syncAllUiFromCursor();
                safeThis->setStatusMessage(i18n::tr("VST loaded: ", "VST yüklendi: ") + desc.name);
                // Automatically open the VST3 GUI so user can choose their guitar preset!
                if (isInstrument)
                    safeThis->audioEngine.openTrackInstrumentEditor(resolvedIdx);
                else
                    safeThis->audioEngine.openTrackFxEditor(resolvedIdx, fxSlot);
            } else {
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                    i18n::tr("VST Load Error", "VST Yükleme Hatası"), err);
            }
        });

    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}


void MainComponent::openArticulationMapper(int trackIdx) {
    if (trackIdx < 0 || trackIdx >= static_cast<int>(song.tracks.size())) return;
    const auto& tr = song.tracks[static_cast<size_t>(trackIdx)];
    juce::String trackId = tr.id;
    juce::DialogWindow::LaunchOptions opts;
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    juce::Component::SafePointer<MainComponent> safeThis(this);
    if (tr.isPercussion) {
        opts.dialogTitle = i18n::tr("Drum MIDI Register & Presets - ", "Davul MIDI Register & Ön Ayarları - ") + tr.name;
        auto* comp = new DrumMapDialogComponent(
            tr.articulation,
            [safeThis, trackId](const ArticulationMap& updated) {
                if (!safeThis) return;
                int idx = safeThis->findTrackIndexById(trackId);
                if (idx >= 0 && idx < static_cast<int>(safeThis->song.tracks.size())) {
                    safeThis->song.tracks[static_cast<size_t>(idx)].articulation = updated;
                    safeThis->pushUndoSnapshot();
                    safeThis->audioEngine.updateTimeline(safeThis->song);
                    safeThis->inspectorPanel.refreshDisplay();
                    safeThis->syncAllUiFromCursor();
                    safeThis->setStatusMessage(i18n::tr("Drum MIDI Map updated: ", "Davul MIDI Haritası güncellendi: ")
                                               + updated.drumMapPresetName);
                }
            },
            [safeThis, trackId](int outMidiNote) {
                if (!safeThis) return;
                int idx = safeThis->findTrackIndexById(trackId);
                if (idx >= 0 && idx < static_cast<int>(safeThis->song.tracks.size())) {
                    if (safeThis->audioEngine.hasTrackInstrument(idx)) {
                        int ch = safeThis->song.tracks[static_cast<size_t>(idx)].midiChannel;
                        safeThis->audioEngine.auditionRawMidiNote(idx, ch, outMidiNote, 112, 0.35);
                    } else {
                        safeThis->setStatusMessage(i18n::tr("Load a drum VST (e.g. Kontakt / GetGood Drums) to test drum notes.",
                                                            "Davul notalarını test etmek için bir davul VST'si (ör. Kontakt / GetGood Drums) yükleyin."));
                    }
                }
            });
        opts.content.setOwned(comp);
    } else {
        opts.dialogTitle = i18n::tr("Articulation & Keyswitch Mapper - ", "Artikülasyon & Keyswitch Eşleyici - ") + tr.name;
        auto* comp = new ArticulationDialogComponent(
            tr.articulation,
            [safeThis, trackId](const ArticulationMap& updated) {
                if (!safeThis) return;
                int idx = safeThis->findTrackIndexById(trackId);
                if (idx >= 0 && idx < static_cast<int>(safeThis->song.tracks.size())) {
                    safeThis->song.tracks[static_cast<size_t>(idx)].articulation = updated;
                    safeThis->pushUndoSnapshot();
                    safeThis->audioEngine.updateTimeline(safeThis->song);
                    safeThis->inspectorPanel.refreshDisplay();
                }
            },
            [safeThis, trackId](int ksMidiNote, int testVelocity, bool nonLatching) {
                if (!safeThis) return;
                int idx = safeThis->findTrackIndexById(trackId);
                if (idx >= 0 && idx < static_cast<int>(safeThis->song.tracks.size())) {
                    if (safeThis->audioEngine.hasTrackInstrument(idx)) {
                        const auto& t = safeThis->song.tracks[static_cast<size_t>(idx)];
                        int lowestStr = std::max(0, t.getStringCount() - 1);
                        int playMidi = std::clamp(t.getMidiNoteFor(lowestStr, 0) + t.articulation.midiOctaveOffset * 12, 0, 127);
                        safeThis->audioEngine.auditionKeyswitchTest(idx, t.midiChannel, ksMidiNote, playMidi, testVelocity, nonLatching);
                    } else {
                        safeThis->setStatusMessage(i18n::tr("Load a VST instrument (e.g. Kontakt / Shreddage / Ample) to test keyswitches live.",
                                                            "Keyswitchleri canlı test etmek için bir VST enstrümanı (ör. Kontakt / Shreddage / Ample) yükleyin."));
                    }
                }
            });
        opts.content.setOwned(comp);
    }
    trackLaunchedDialog(opts.launchAsync());
}


void MainComponent::openAudioSettings() {
    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = "Audio Device Settings (WASAPI / DirectSound / ASIO)";
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.content.setOwned(new AudioSettingsComponent(audioEngine.getDeviceManager()));
    trackLaunchedDialog(opts.launchAsync());
}

void MainComponent::toggleDiscordPresence() {
    auto cfg = AppSettings::instance().getDiscordConfig();
    cfg.enabled = !cfg.enabled;
    cfg.applicationId = DiscordRpcConfig::kBuiltInAppId;
    AppSettings::instance().setDiscordConfig(cfg);
    discordPresence.applyConfig(cfg);
    pushDiscordPresenceUpdate(true);
    menuItemsChanged();
    setStatusMessage(cfg.enabled
        ? i18n::tr("Discord Rich Presence enabled.", "Discord Rich Presence açıldı.")
        : i18n::tr("Discord Rich Presence disabled.", "Discord Rich Presence kapatıldı."));
}

void MainComponent::pushDiscordPresenceUpdate(bool forceImmediate) {
    DiscordActivitySnapshot snap;
    snap.onWelcomeScreen = welcomeMode;
    snap.isPlaying = (!welcomeMode && audioEngine.isPlaying());
    snap.songTitle = song.title;
    snap.tempoBpm = song.tempo;
    snap.totalBars = std::max(1, song.getMeasureCount());

    auto cur = scoreComponent.getCursor();
    if (snap.isPlaying) {
        int mIdx = 0, bIdx = 0;
        double curQ = 0.0;
        audioEngine.getPlayheadPosition(mIdx, bIdx, curQ);
        snap.currentBar = mIdx + 1;
    } else {
        snap.currentBar = cur.measureIndex + 1;
    }

    if (cur.trackIndex >= 0 && cur.trackIndex < static_cast<int>(song.tracks.size())) {
        const auto& tr = song.tracks[static_cast<size_t>(cur.trackIndex)];
        snap.trackName = tr.name;
        snap.isDrums = tr.isPercussion;
        snap.vstName = audioEngine.getTrackInstrumentName(cur.trackIndex);
    }

    discordPresence.updateActivity(snap, forceImmediate);
}

void MainComponent::showWelcomeScreen() {
    audioEngine.stop();
    transportBar.setPlaying(false);
    welcomeMode = true;
    welcomeScreen.refreshLists();
    resized();
    updateWindowTitle();
    pushDiscordPresenceUpdate(true);
}

void MainComponent::exitWelcomeMode() {
    if (!welcomeMode) return;
    welcomeMode = false;
    resized();
    updateWindowTitle();
    pushDiscordPresenceUpdate(true);
    scoreComponent.grabKeyboardFocus();
}

void MainComponent::openTemplateSong(Song templateSong) {
    audioEngine.stop();
    song = std::move(templateSong);
    currentProjectFile = juce::File();

    audioEngine.syncTracksWithSong(song);
    resetLoopRange();
    scoreComponent.setSong(&song);
    scoreComponent.setCursor({ 0, 0, 0, 0 });
    transportBar.setTempoValue(song.tempo);
    inspectorPanel.setSongAndTrack(&song, 0);
    fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
    undoStack.clear();
    undoRevisions.clear();
    redoStack.clear();
    redoRevisions.clear();
    pushUndoSnapshot();
    markDocumentClean();
    syncAllUiFromCursor();
    if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
    exitWelcomeMode();
    updateWindowTitle();
}

void MainComponent::doNewSong() {
    audioEngine.stop();
    song = Song();
    song.title = "Untitled Tab";
    song.artist = "";
    song.tempo = 120.0;
    song.tracks.push_back(Track::createGuitar6String("Electric Guitar"));
    for (int i = 0; i < 4; ++i)
        song.appendMeasure(4, 4);
    currentProjectFile = juce::File();

    audioEngine.syncTracksWithSong(song);
    resetLoopRange();
    scoreComponent.setSong(&song);
    scoreComponent.setCursor({ 0, 0, 0, 0 });
    transportBar.setTempoValue(song.tempo);
    inspectorPanel.setSongAndTrack(&song, 0);
    fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
    undoStack.clear();
    undoRevisions.clear();
    redoStack.clear();
    redoRevisions.clear();
    pushUndoSnapshot();
    markDocumentClean();
    syncAllUiFromCursor();
    if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
    exitWelcomeMode();
    updateWindowTitle();
}

void MainComponent::openProjectFile(const juce::File& f) {
    if (!f.existsAsFile()) return;
    Song loaded;
    if (Song::loadFromFile(f, loaded)) {
        audioEngine.stop();
        song = std::move(loaded);
        auto fileStem = f.getFileNameWithoutExtension().trim();
        if (fileStem.isNotEmpty())
            song.title = fileStem;
        if (song.artist == "Notate.io")
            song.artist.clear();
        currentProjectFile = f;
        AppSettings::instance().addRecentFile(f);
        menuItemsChanged();
        audioEngine.restorePluginsFromSong(song);
        resetLoopRange();
        scoreComponent.setSong(&song);
        scoreComponent.setCursor({ 0, 0, 0, 0 });
        transportBar.setTempoValue(song.tempo);
        inspectorPanel.setSongAndTrack(&song, 0);
        fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
        undoStack.clear();
        undoRevisions.clear();
        redoStack.clear();
        redoRevisions.clear();
        pushUndoSnapshot();
        markDocumentClean();
        syncAllUiFromCursor();
        exitWelcomeMode();
        updateWindowTitle();
        if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
        setStatusMessage(i18n::tr("Project loaded: ", "Proje yüklendi: ") + f.getFileName());
    } else {
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
            i18n::tr("Open Error", "Açma Hatası"),
            i18n::tr("Could not read project file.", "Dosya okunamadı."));
    }
}

void MainComponent::doOpenProject() {
    fileChooser = std::make_unique<juce::FileChooser>(
        i18n::tr("Open tab.io Project", "tab.io Projesi Aç"), juce::File(), "*.tabio;*.notate");
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile())
                openProjectFile(f);
        });
}

void MainComponent::openRecentFile(const juce::File& f) {
    if (!f.existsAsFile()) {
        AppSettings::instance().removeRecentFile(f);
        menuItemsChanged();
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
            i18n::tr("File Not Found", "Dosya Bulunamadı"),
            i18n::tr("This file no longer exists on disk and was removed from Recent Files:\n",
                     "Bu dosya artık diskte bulunamadı ve Son Açılanlar listesinden kaldırıldı:\n") + f.getFullPathName());
        return;
    }

    auto ext = f.getFileExtension().toLowerCase();
    if (ext == ".tabio" || ext == ".notate") {
        openProjectFile(f);
    } else if (ext == ".gp3" || ext == ".gp4" || ext == ".gp5" || ext == ".gp" || ext == ".gpx") {
        importGuitarProFile(f);
    } else if (ext == ".mid" || ext == ".midi") {
        importMidiFile(f);
    } else {
        openProjectFile(f);
    }
}

void MainComponent::doSaveProject(bool saveAs, std::function<void(bool)> onComplete) {
    audioEngine.capturePluginStatesIntoSong(song);
    song.scaleEnabled = fretboard.isScaleEnabled();
    song.scaleRootPc  = fretboard.getScaleRootPc();
    song.scaleIndex   = fretboard.getScaleIndex();
    if (!saveAs && currentProjectFile != juce::File()) {
        auto fileStem = currentProjectFile.getFileNameWithoutExtension().trim();
        if (fileStem.isNotEmpty())
            song.title = fileStem;
        if (song.saveToFile(currentProjectFile)) {
            markDocumentClean();
            AppSettings::instance().addRecentFile(currentProjectFile);
            menuItemsChanged();
            scoreComponent.repaint();
            setStatusMessage(i18n::tr("Saved: ", "Kaydedildi: ") + currentProjectFile.getFileName());
            if (onComplete) onComplete(true);
        } else {
            juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                "Save Error", "Could not save project file.");
            if (onComplete) onComplete(false);
        }
        return;
    }
    auto suggestedName = juce::File::createLegalFileName(
        song.title.trim().isNotEmpty() ? song.title.trim() : juce::String("Untitled Tab"));
    fileChooser = std::make_unique<juce::FileChooser>(
        i18n::tr("Save tab.io Project", "tab.io Projesini Kaydet"),
        currentProjectFile != juce::File()
            ? currentProjectFile
            : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(suggestedName + ".tabio"),
        "*.tabio;*.notate");
    juce::Component::SafePointer<MainComponent> safeThis(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [safeThis, onComplete = std::move(onComplete)](const juce::FileChooser& fc) {
            if (!safeThis) return;
            auto f = fc.getResult();
            if (f == juce::File()) {
                if (onComplete) onComplete(false);
                return;
            }
            if (!f.hasFileExtension(".tabio") && !f.hasFileExtension(".notate"))
                f = f.withFileExtension(".tabio");
            auto fileStem = f.getFileNameWithoutExtension().trim();
            if (fileStem.isNotEmpty())
                safeThis->song.title = fileStem;
            safeThis->audioEngine.capturePluginStatesIntoSong(safeThis->song);
            safeThis->song.scaleEnabled = safeThis->fretboard.isScaleEnabled();
            safeThis->song.scaleRootPc  = safeThis->fretboard.getScaleRootPc();
            safeThis->song.scaleIndex   = safeThis->fretboard.getScaleIndex();
            if (safeThis->song.saveToFile(f)) {
                safeThis->currentProjectFile = f;
                safeThis->markDocumentClean();
                AppSettings::instance().addRecentFile(f);
                safeThis->menuItemsChanged();
                safeThis->scoreComponent.repaint();
                safeThis->setStatusMessage(i18n::tr("Saved: ", "Kaydedildi: ") + f.getFileName() + " (" + safeThis->song.title + ")");
                if (onComplete) onComplete(true);
            } else {
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                    "Save Error", "Could not save project file.");
                if (onComplete) onComplete(false);
            }
        });
}

void MainComponent::importGuitarProFile(const juce::File& f) {
    if (!f.existsAsFile()) return;
    Song imported;
    juce::String err;
    if (GuitarProImporter::importFile(f, imported, err)) {
        audioEngine.stop();
        song = std::move(imported);
        if (song.title.trim().isEmpty())
            song.title = f.getFileNameWithoutExtension();
        currentProjectFile = juce::File();
        AppSettings::instance().addRecentFile(f);
        menuItemsChanged();
        audioEngine.syncTracksWithSong(song);
        scoreComponent.setSong(&song);
        scoreComponent.setCursor({ 0, 0, 0, 0 });
        transportBar.setTempoValue(song.tempo);
        inspectorPanel.setSongAndTrack(&song, 0);
        fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
        undoStack.clear();
        undoRevisions.clear();
        redoStack.clear();
        redoRevisions.clear();
        pushUndoSnapshot();
        markDocumentClean();
        syncAllUiFromCursor();
        exitWelcomeMode();
        updateWindowTitle();
        if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
        setStatusMessage(i18n::tr("Guitar Pro imported: ", "Guitar Pro dosyası içe aktarıldı: ") + f.getFileName());
    } else {
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
            i18n::tr("Guitar Pro Import Error", "Guitar Pro İçe Aktarma Hatası"), err);
    }
}

void MainComponent::doImportGuitarPro() {
    fileChooser = std::make_unique<juce::FileChooser>(
        i18n::tr("Import Guitar Pro File", "Guitar Pro Dosyası İçe Aktar"), juce::File(), "*.gp3;*.gp4;*.gp5;*.gp;*.gpx");
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile())
                importGuitarProFile(f);
        });
}

void MainComponent::importMidiFile(const juce::File& f) {
    if (!f.existsAsFile()) return;
    Song imported;
    juce::String err;
    if (MidiExporter::importMidiToSong(f, imported, err)) {
        audioEngine.stop();
        song = std::move(imported);
        if (song.title.trim().isEmpty())
            song.title = f.getFileNameWithoutExtension();
        currentProjectFile = juce::File();
        AppSettings::instance().addRecentFile(f);
        menuItemsChanged();
        audioEngine.syncTracksWithSong(song);
        scoreComponent.setSong(&song);
        scoreComponent.setCursor({ 0, 0, 0, 0 });
        transportBar.setTempoValue(song.tempo);
        inspectorPanel.setSongAndTrack(&song, 0);
        fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
        undoStack.clear();
        undoRevisions.clear();
        redoStack.clear();
        redoRevisions.clear();
        pushUndoSnapshot();
        markDocumentClean();
        syncAllUiFromCursor();
        exitWelcomeMode();
        updateWindowTitle();
        if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
        setStatusMessage(i18n::tr("MIDI imported: ", "MIDI içe aktarıldı: ") + f.getFileName());
    } else {
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
            i18n::tr("MIDI Import Error", "MIDI Hatası"), err);
    }
}

void MainComponent::doImportMidi() {
    fileChooser = std::make_unique<juce::FileChooser>(
        i18n::tr("Import MIDI File", "MIDI Dosyası İçe Aktar"), juce::File(), "*.mid;*.midi");
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile())
                importMidiFile(f);
        });
}

void MainComponent::doImportPdfOrImage() {
    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = "Import Guitar Tab from PDF or Image (Offline OTR & AI Vision)";
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;

    auto* comp = new PdfImageImportDialogComponent([this](const Song& imported, bool asNewTrack) {
        audioEngine.stop();
        if (asNewTrack && !imported.tracks.empty()) {
            Track tr = imported.tracks.front();
            tr.id = juce::Uuid().toString();
            tr.midiChannel = std::clamp(static_cast<int>(song.tracks.size()) + 1, 1, 16);
            song.tracks.push_back(std::move(tr));
            song.ensureUniformMeasureCount();
            audioEngine.syncTracksWithSong(song);
            int newIdx = static_cast<int>(song.tracks.size()) - 1;
            scoreComponent.setSong(&song);
            scoreComponent.setCursor({ newIdx, 0, 0, 0 });
            inspectorPanel.setSongAndTrack(&song, newIdx);
            pushUndoSnapshot();
            syncAllUiFromCursor();
            exitWelcomeMode();
            if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
            setStatusMessage(i18n::tr("PDF/Image added as new track (", "PDF/Görsel yeni kanal olarak eklendi (")
                + juce::String(song.getMeasureCount()) + i18n::tr(" measures).", " ölçü)."));
        } else {
            song = imported;
            currentProjectFile = juce::File();
            audioEngine.syncTracksWithSong(song);
            resetLoopRange();
            scoreComponent.setSong(&song);
            scoreComponent.setCursor({ 0, 0, 0, 0 });
            transportBar.setTempoValue(song.tempo);
            inspectorPanel.setSongAndTrack(&song, 0);
            fretboard.setScaleSelection(song.scaleRootPc, song.scaleIndex, song.scaleEnabled);
            undoStack.clear();
            undoRevisions.clear();
            redoStack.clear();
            redoRevisions.clear();
            pushUndoSnapshot();
            markDocumentClean();
            syncAllUiFromCursor();
            if (aiFillComp) aiFillComp->refreshFromLiveSong(true);
            exitWelcomeMode();
            updateWindowTitle();
            setStatusMessage(i18n::tr("PDF/Image tab imported: ", "PDF/Görsel tab içe aktarıldı: ")
                + song.title + " (" + juce::String(song.getMeasureCount()) + i18n::tr(" measures).", " ölçü)."));
        }
    });
    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}


void MainComponent::doOpenAiRiffDialog() {
    if (song.tracks.empty()) return;
    auto cur = scoreComponent.getCursor();
    int tIdx = std::clamp(cur.trackIndex, 0, static_cast<int>(song.tracks.size()) - 1);
    if (song.tracks[static_cast<size_t>(tIdx)].isPercussion) {
        setStatusMessage(i18n::tr("AI Riff Generator is available on Guitar, Bass & Oud tracks.",
                                  "AI Riff Üretici Gitar, Bas ve Ud kanallarında kullanılabilir."));
        return;
    }

    aiRiffWindow = nullptr;

    class NonModalGenWindow : public juce::DocumentWindow {
    public:
        NonModalGenWindow(const juce::String& title, std::function<void()> onCloseCb)
            : DocumentWindow(title, theme::bgDarkest, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
              onClose(std::move(onCloseCb)) {
            setUsingNativeTitleBar(true);
            setResizable(true, false);
            setResizeLimits(560, 560, 980, 900);
        }
        void closeButtonPressed() override { if (onClose) onClose(); }
    private:
        std::function<void()> onClose;
    };

    auto closeFn = [safeThis = juce::Component::SafePointer<MainComponent>(this)]() {
        juce::MessageManager::callAsync([safeThis]() { if (safeThis) safeThis->aiRiffWindow = nullptr; });
    };

    AiGenHostBridge bridge;
    bridge.getLiveSong = [this]() -> const Song& { return song; };
    bridge.getActiveTrackIndex = [this]() { return scoreComponent.getCursor().trackIndex; };
    bridge.getSelectionRange = [this](int& outS, int& outE, bool& outHasSel) {
        auto c = scoreComponent.getCursor();
        outHasSel = scoreComponent.hasSelection();
        if (outHasSel) scoreComponent.getSelectedMeasureRange(outS, outE);
        else { outS = c.measureIndex; outE = c.measureIndex; }
    };
    bridge.applyGeneratedMeasures = [this](int targetTrackIdx,
                                           int appendNewMeasuresCount,
                                           const std::vector<std::pair<int, Measure>>& filledMeasures,
                                           int rootPc,
                                           int scaleIdx,
                                           bool syncFretboardScale,
                                           const juce::String& summaryText) {
        if (targetTrackIdx < 0 || targetTrackIdx >= static_cast<int>(song.tracks.size())) return;
        for (int i = 0; i < appendNewMeasuresCount; ++i) {
            int num = 4, den = 4;
            if (!song.tracks.empty() && !song.tracks.front().measures.empty()) {
                num = song.tracks.front().measures.back().timeSigNumerator;
                den = song.tracks.front().measures.back().timeSigDenominator;
            }
            song.appendMeasure(num, den);
        }
        auto& dstTr = song.tracks[static_cast<size_t>(targetTrackIdx)];
        for (const auto& pair : filledMeasures) {
            if (pair.first >= 0 && pair.first < static_cast<int>(dstTr.measures.size()))
                dstTr.measures[static_cast<size_t>(pair.first)] = pair.second;
        }
        if (syncFretboardScale) {
            song.scaleRootPc = rootPc;
            song.scaleIndex = scaleIdx;
            song.scaleEnabled = true;
            fretboard.setScaleSelection(rootPc, scaleIdx, true);
        }
        scoreComponent.clearSelection();
        scoreComponent.setCursor(scoreComponent.getCursor());
        onSongEdited();
        scoreComponent.refreshLayout();
        setStatusMessage(summaryText);
    };
    bridge.playFromMeasure = [this](int startM) {
        int clampedM = std::clamp(startM, 0, std::max(0, song.getMeasureCount() - 1));
        audioEngine.stop();
        audioEngine.setPlayheadPosition(clampedM, 0);
        audioEngine.play();
        transportBar.setPlaying(audioEngine.isPlaying());
    };
    bridge.stopPlayback = [this]() {
        audioEngine.stop();
        transportBar.setPlaying(false);
        scoreComponent.setPlayhead(0, 0, false);
    };
    bridge.isPlaying = [this]() { return audioEngine.isPlaying(); };
    bridge.undoLastEdit = [this]() { performUndo(); };
    bridge.closeWindow = closeFn;

    auto* comp = new AiRiffDialogComponent(std::move(bridge));
    aiRiffWindow = std::make_unique<NonModalGenWindow>(
        i18n::tr("AI Riff Generator (Guitar / Bass / Oud)", "AI Riff Üretici (Gitar / Bas / Ud)"), closeFn);
    aiRiffWindow->setContentOwned(comp, true);
    aiRiffWindow->centreAroundComponent(this, comp->getWidth(), comp->getHeight());
    aiRiffWindow->setVisible(true);
    aiRiffWindow->toFront(true);
}

void MainComponent::doOpenAiStrumDialog() {
    if (song.tracks.empty()) return;
    auto cur = scoreComponent.getCursor();
    int tIdx = std::clamp(cur.trackIndex, 0, static_cast<int>(song.tracks.size()) - 1);
    if (song.tracks[static_cast<size_t>(tIdx)].isPercussion) {
        setStatusMessage(i18n::tr("AI Strum Generator is available on Guitar, Bass & Oud tracks.",
                                  "AI Strum Üretici Gitar, Bas ve Ud kanallarında kullanılabilir."));
        return;
    }

    aiStrumWindow = nullptr;

    class NonModalStrumWindow : public juce::DocumentWindow {
    public:
        NonModalStrumWindow(const juce::String& title, std::function<void()> onCloseCb)
            : DocumentWindow(title, theme::bgDarkest, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
              onClose(std::move(onCloseCb)) {
            setUsingNativeTitleBar(true);
            setResizable(true, false);
            setResizeLimits(580, 640, 980, 940);
        }
        void closeButtonPressed() override { if (onClose) onClose(); }
    private:
        std::function<void()> onClose;
    };

    auto closeFn = [safeThis = juce::Component::SafePointer<MainComponent>(this)]() {
        juce::MessageManager::callAsync([safeThis]() { if (safeThis) safeThis->aiStrumWindow = nullptr; });
    };

    AiGenHostBridge bridge;
    bridge.getLiveSong = [this]() -> const Song& { return song; };
    bridge.getActiveTrackIndex = [this]() { return scoreComponent.getCursor().trackIndex; };
    bridge.getSelectionRange = [this](int& outS, int& outE, bool& outHasSel) {
        auto c = scoreComponent.getCursor();
        outHasSel = scoreComponent.hasSelection();
        if (outHasSel) scoreComponent.getSelectedMeasureRange(outS, outE);
        else { outS = c.measureIndex; outE = c.measureIndex; }
    };
    bridge.applyGeneratedMeasures = [this](int targetTrackIdx,
                                           int appendNewMeasuresCount,
                                           const std::vector<std::pair<int, Measure>>& filledMeasures,
                                           int rootPc,
                                           int scaleIdx,
                                           bool syncFretboardScale,
                                           const juce::String& summaryText) {
        if (targetTrackIdx < 0 || targetTrackIdx >= static_cast<int>(song.tracks.size())) return;
        for (int i = 0; i < appendNewMeasuresCount; ++i) {
            int num = 4, den = 4;
            if (!song.tracks.empty() && !song.tracks.front().measures.empty()) {
                num = song.tracks.front().measures.back().timeSigNumerator;
                den = song.tracks.front().measures.back().timeSigDenominator;
            }
            song.appendMeasure(num, den);
        }
        auto& dstTr = song.tracks[static_cast<size_t>(targetTrackIdx)];
        for (const auto& pair : filledMeasures) {
            if (pair.first >= 0 && pair.first < static_cast<int>(dstTr.measures.size()))
                dstTr.measures[static_cast<size_t>(pair.first)] = pair.second;
        }
        if (syncFretboardScale) {
            song.scaleRootPc = rootPc;
            song.scaleIndex = scaleIdx;
            song.scaleEnabled = true;
            fretboard.setScaleSelection(rootPc, scaleIdx, true);
        }
        scoreComponent.clearSelection();
        scoreComponent.setCursor(scoreComponent.getCursor());
        onSongEdited();
        scoreComponent.refreshLayout();
        setStatusMessage(summaryText);
    };
    bridge.playFromMeasure = [this](int startM) {
        int clampedM = std::clamp(startM, 0, std::max(0, song.getMeasureCount() - 1));
        audioEngine.stop();
        audioEngine.setPlayheadPosition(clampedM, 0);
        audioEngine.play();
        transportBar.setPlaying(audioEngine.isPlaying());
    };
    bridge.stopPlayback = [this]() {
        audioEngine.stop();
        transportBar.setPlaying(false);
        scoreComponent.setPlayhead(0, 0, false);
    };
    bridge.isPlaying = [this]() { return audioEngine.isPlaying(); };
    bridge.undoLastEdit = [this]() { performUndo(); };
    bridge.closeWindow = closeFn;

    auto* comp = new AiStrumDialogComponent(std::move(bridge));
    aiStrumWindow = std::make_unique<NonModalStrumWindow>(
        i18n::tr("AI Strum & Chord Progression Generator", "AI Strum & Akor Yürüyüşü Üretici"), closeFn);
    aiStrumWindow->setContentOwned(comp, true);
    aiStrumWindow->centreAroundComponent(this, comp->getWidth(), comp->getHeight());
    aiStrumWindow->setVisible(true);
    aiStrumWindow->toFront(true);
}

void MainComponent::doOpenAiFillDialog() {
    if (song.tracks.empty()) return;

    // If the non-modal AI window is already open, refresh its context & bring to front!
    if (aiFillWindow && aiFillComp) {
        aiFillComp->refreshFromLiveSong(true);
        aiFillWindow->setVisible(true);
        aiFillWindow->toFront(true);
        return;
    }

    class NonModalAiWindow : public juce::DocumentWindow {
    public:
        NonModalAiWindow(const juce::String& title, std::function<void()> onCloseCb)
            : DocumentWindow(title, theme::bgDarkest, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
              onClose(std::move(onCloseCb)) {
            setUsingNativeTitleBar(true);
            setResizable(true, false);
            setResizeLimits(560, 520, 1100, 960);
        }
        void closeButtonPressed() override {
            if (onClose) onClose();
        }
    private:
        std::function<void()> onClose;
    };

    auto closeFn = [safeThis = juce::Component::SafePointer<MainComponent>(this)]() {
        juce::MessageManager::callAsync([safeThis]() {
            if (!safeThis) return;
            safeThis->aiFillComp = nullptr;
            safeThis->aiFillWindow = nullptr;
        });
    };

    AiFillDialogComponent::HostBridge bridge;
    bridge.getLiveSong = [this]() -> const Song& { return song; };
    bridge.getActiveTrackIndex = [this]() { return scoreComponent.getCursor().trackIndex; };
    bridge.getSelectionRange = [this](int& outS, int& outE, bool& outHasSel) {
        auto cur = scoreComponent.getCursor();
        outHasSel = scoreComponent.hasSelection();
        if (outHasSel) {
            scoreComponent.getSelectedMeasureRange(outS, outE);
        } else {
            outS = cur.measureIndex;
            outE = cur.measureIndex;
        }
    };
    bridge.captureScoreSnapshot = [this]() {
        if (scoreComponent.getWidth() > 0 && scoreComponent.getHeight() > 0) {
            auto snapBounds = scoreComponent.getLocalBounds().withHeight(std::min(scoreComponent.getHeight(), 1600));
            return scoreComponent.createComponentSnapshot(snapBounds, false, 1.0f);
        }
        return juce::Image();
    };
    bridge.applyMeasures = [this](int targetTrackIdx,
                                  int appendNewMeasuresCount,
                                  const std::vector<std::pair<int, Measure>>& filledMeasures,
                                  const juce::String& summaryText) {
        audioEngine.stop();
        transportBar.setPlaying(false);
        scoreComponent.setPlayhead(0, 0, false);

        if (targetTrackIdx < 0 || targetTrackIdx >= static_cast<int>(song.tracks.size()))
            return;

        if (appendNewMeasuresCount > 0) {
            int num = 4, den = 4;
            if (!song.tracks[static_cast<size_t>(targetTrackIdx)].measures.empty()) {
                num = song.tracks[static_cast<size_t>(targetTrackIdx)].measures.back().timeSigNumerator;
                den = song.tracks[static_cast<size_t>(targetTrackIdx)].measures.back().timeSigDenominator;
            }
            for (int i = 0; i < appendNewMeasuresCount; ++i)
                song.appendMeasure(num, den);
        }

        auto& tr = song.tracks[static_cast<size_t>(targetTrackIdx)];
        for (const auto& [mIdx, meas] : filledMeasures) {
            if (mIdx >= 0 && mIdx < static_cast<int>(tr.measures.size()))
                tr.measures[static_cast<size_t>(mIdx)] = meas;
        }

        scoreComponent.clearSelection();
        scoreComponent.setCursor(scoreComponent.getCursor());
        onSongEdited();
        scoreComponent.refreshLayout();
        setStatusMessage(summaryText + i18n::tr(" (Press Space to play, Ctrl+Z to undo)",
                                                " (Dinlemek için Space, geri almak için Ctrl+Z)"));
    };
    bridge.playFromMeasure = [this](int startMeasure) {
        int clampedM = std::clamp(startMeasure, 0, std::max(0, song.getMeasureCount() - 1));
        audioEngine.stop();
        audioEngine.setPlayheadPosition(clampedM, 0);
        audioEngine.play();
        transportBar.setPlaying(audioEngine.isPlaying());
    };
    bridge.stopPlayback = [this]() {
        audioEngine.stop();
        transportBar.setPlaying(false);
        scoreComponent.setPlayhead(0, 0, false);
    };
    bridge.isPlaying = [this]() { return audioEngine.isPlaying(); };
    bridge.undoLastEdit = [this]() { performUndo(); };
    bridge.closeWindow = closeFn;

    auto win = std::make_unique<NonModalAiWindow>(
        i18n::tr("Fill with AI - Smart Note Composer", "AI ile Doldur - Akıllı Nota Tamamlayıcı"), closeFn);
    auto* comp = new AiFillDialogComponent(std::move(bridge));
    aiFillComp = comp;
    win->setContentOwned(comp, true);
    win->centreWithSize(win->getWidth(), win->getHeight());
    win->setVisible(true);
    win->toFront(true);
    aiFillWindow = std::move(win);
}

void MainComponent::doExportWav() {
    audioEngine.stop();
    transportBar.setPlaying(false);
    scoreComponent.setPlayhead(0, 0, false);

    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = i18n::tr("Export Audio (WAV) - VST Render", "Ses Dışa Aktar (WAV) - VST Render");
    opts.dialogBackgroundColour = theme::bgDarkest;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    auto* comp = new WavExportDialogComponent(
        audioEngine,
        song,
        [this](const juce::File& file, const WavExportResult& res) {
            setStatusMessage(i18n::tr("WAV exported: ", "WAV dışa aktarıldı: ") + file.getFileName() +
                             " (" + juce::String(res.renderedSeconds, 1) + i18n::tr(" sec)", " sn)"));
        });
    opts.content.setOwned(comp);
    trackLaunchedDialog(opts.launchAsync());
}


void MainComponent::doExportMidi() {
    auto safeTitle = juce::File::createLegalFileName(song.title.trim());
    if (safeTitle.isEmpty()) safeTitle = "Untitled Tab";
    fileChooser = std::make_unique<juce::FileChooser>(
        i18n::tr("Export Standard MIDI File", "Standart MIDI Dosyası Dışa Aktar"),
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(safeTitle + ".mid"), "*.mid");
    fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [safeThis = juce::Component::SafePointer<MainComponent>(this)](const juce::FileChooser& fc) {
            if (!safeThis) return;
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (!f.hasFileExtension(".mid")) f = f.withFileExtension(".mid");
            if (MidiExporter::exportSongToMidi(safeThis->song, f))
                safeThis->setStatusMessage(i18n::tr("MIDI exported: ", "MIDI dışa aktarıldı: ") + f.getFileName());
        });
}

juce::StringArray MainComponent::getMenuBarNames() {
    return {
        i18n::tr("File", "Dosya"),
        i18n::tr("Edit", "Düzenle"),
        i18n::tr("Track", "Kanal"),
        i18n::tr("View", "Görünüm"),
        i18n::tr("Settings", "Ayarlar")
    };
}

juce::PopupMenu MainComponent::getMenuForIndex(int idx, const juce::String&) {
    juce::PopupMenu m;
    if (idx == 0) {
        m.addItem(CmdShowWelcome, i18n::tr("Welcome Screen (Home)", "Giriş Ekranı (Ana Sayfa)"), true, welcomeMode);
        m.addSeparator();
        m.addItem(CmdNew, i18n::tr("New Tab\tCtrl+N", "Yeni Tab\tCtrl+N"));
        m.addItem(CmdOpen, i18n::tr("Open Project (.tabio)...\tCtrl+O", "Proje Aç (.tabio)...\tCtrl+O"));

        // Open Recent submenu
        juce::PopupMenu recentMenu;
        const auto& recents = AppSettings::instance().getRecentFiles();
        if (recents.isEmpty()) {
            recentMenu.addItem(CmdClearRecent, i18n::tr("(No recent files)", "(Son açılan dosya yok)"), false);
        } else {
            for (int i = 0; i < recents.size() && i < 12; ++i) {
                juce::File f(recents[i]);
                juce::String label = juce::String(i + 1) + ". " + f.getFileName()
                    + "   [" + f.getParentDirectory().getFileName() + "]";
                recentMenu.addItem(CmdOpenRecentBase + i, label);
            }
            recentMenu.addSeparator();
            recentMenu.addItem(CmdClearRecent, i18n::tr("Clear Recent Files", "Son Açılanları Temizle"));
        }
        m.addSubMenu(i18n::tr("Open Recent", "Son Açılanlar"), recentMenu);

        m.addItem(CmdSave, i18n::tr("Save\tCtrl+S", "Kaydet\tCtrl+S"));
        m.addItem(CmdSaveAs, i18n::tr("Save As...\tCtrl+Shift+S", "Farklı Kaydet...\tCtrl+Shift+S"));
        m.addSeparator();
        m.addItem(CmdImportGp, i18n::tr("Import Guitar Pro (.gp3/.gp4/.gp5/.gp)...", "Guitar Pro İçe Aktar (.gp3/.gp4/.gp5/.gp)..."));
        m.addItem(CmdImportMidi, i18n::tr("Import MIDI (.mid)...", "MIDI İçe Aktar (.mid)..."));
        m.addItem(CmdImportPdfImg, i18n::tr("Import PDF / Image Tab (.pdf/.png/.jpg)...", "PDF / Görsel Tab İçe Aktar (.pdf/.png/.jpg)..."));
        m.addSeparator();
        m.addItem(CmdExportWav, i18n::tr("Export Audio (WAV from VST)...\tCtrl+E", "Ses Dışa Aktar (VST -> WAV)...\tCtrl+E"));
        m.addItem(CmdExportMidi, i18n::tr("Export MIDI (.mid)...", "MIDI Dışa Aktar (.mid)..."));
        m.addSeparator();
        m.addItem(CmdQuit, i18n::tr("Quit", "Çıkış"));
    } else if (idx == 1) {
        m.addItem(CmdUndo, i18n::tr("Undo\tCtrl+Z", "Geri Al\tCtrl+Z"));
        m.addItem(CmdRedo, i18n::tr("Redo\tCtrl+Y", "Yinele\tCtrl+Y"));
        m.addSeparator();
        m.addItem(CmdCut, i18n::tr("Cut\tCtrl+X", "Kes\tCtrl+X"));
        m.addItem(CmdCopy, i18n::tr("Copy\tCtrl+C", "Kopyala\tCtrl+C"));
        m.addItem(CmdCopyAllTracks, i18n::tr("Copy All Tracks\tCtrl+Shift+C", "Tüm Kanalları Kopyala\tCtrl+Shift+C"));
        m.addItem(CmdPaste, i18n::tr("Paste\tCtrl+V", "Yapıştır\tCtrl+V"), scoreComponent.hasClipboard());
        m.addItem(CmdSelectAll, i18n::tr("Select All\tCtrl+A", "Tümünü Seç\tCtrl+A"));
        m.addItem(CmdRepeatBeat, i18n::tr("Repeat Beat (Copy to Next)\tC", "Vuruşu Tekrarla (Sonrakine Kopyala)\tC"));
        m.addItem(CmdChordDialog, i18n::tr("Insert / Edit Chord Diagram...\tA", "Akor Ekle / Düzenle...\tA"));
        m.addItem(CmdBendDialog, i18n::tr("Bend & Pitch Curve Editor...\tB", "Bend & Perde Eğrisi Düzenleyici...\tB"));
        m.addItem(CmdHumanize, i18n::tr("Humanize Selection / Measures...\tCtrl+Shift+H", "Seçili Ölçüleri İnsanlaştır (Humanize)...\tCtrl+Shift+H"));
        m.addItem(CmdSwing, i18n::tr("Swing Feel / Groove (Notes / Measures)...\tCtrl+Shift+W", "Swing / Groove Uygula (Nota / Ölçü)...\tCtrl+Shift+W"));
        m.addSeparator();
        m.addItem(CmdAiRiff, i18n::tr("AI Riff Generator (Guitar / Bass / Oud)...\tCtrl+Shift+R", "AI Riff Üretici (Gitar / Bas / Ud)...\tCtrl+Shift+R"));
        m.addItem(CmdAiStrum, i18n::tr("AI Strum & Chord Progression...\tCtrl+Shift+T", "AI Strum & Akor Yürüyüşü...\tCtrl+Shift+T"));
        m.addItem(CmdAiFill, i18n::tr("Fill with AI...\tCtrl+Shift+G", "AI ile Doldur...\tCtrl+Shift+G"));
        m.addSeparator();
        m.addItem(CmdShiftStringUp, i18n::tr("Move Note to Higher String (Same Pitch)\tAlt+Up", "Notayı Üst Tele Taşı (Aynı Ses)\tAlt+Yukarı"));
        m.addItem(CmdShiftStringDown, i18n::tr("Move Note to Lower String (Same Pitch)\tAlt+Down", "Notayı Alt Tele Taşı (Aynı Ses)\tAlt+Aşağı"));
        m.addItem(CmdTransposeUp, i18n::tr("Transpose +1 Semitone\tShift+Up", "Transpoze +1 Yarım Ton\tShift+Yukarı"));
        m.addItem(CmdTransposeDown, i18n::tr("Transpose -1 Semitone\tShift+Down", "Transpoze -1 Yarım Ton\tShift+Aşağı"));
        m.addItem(CmdTransposeOctaveUp, i18n::tr("Transpose +1 Octave\tAlt+Shift+Up", "1 Oktav Yukarı Taşı\tAlt+Shift+Yukarı"));
        m.addItem(CmdTransposeOctaveDown, i18n::tr("Transpose -1 Octave\tAlt+Shift+Down", "1 Oktav Aşağı Taşı\tAlt+Shift+Aşağı"));
        m.addSeparator();
        m.addItem(CmdInsertBeat, i18n::tr("Insert Beat\tInsert", "Vuruş Ekle\tInsert"));
        m.addItem(CmdDeleteBeat, i18n::tr("Delete Beat / Rests\tDel", "Vuruşu / Esleri Tamamen Sil\tDel"));
        m.addItem(CmdInsertMeasure, i18n::tr("Insert Measure Before Cursor\tCtrl+Insert", "İmlecin Önüne Ölçü Ekle\tCtrl+Insert"));
        m.addItem(CmdAppendMeasure, i18n::tr("Append Measure at End", "Sona Ölçü Ekle"));
        m.addItem(CmdDeleteMeasure, i18n::tr("Delete Current Measure\tCtrl+Shift+X", "Mevcut Ölçüyü Tamamen Sil\tCtrl+Shift+X"));
    } else if (idx == 2) {
        m.addItem(CmdAddGuitar6, i18n::tr("Add 6-String Guitar (Standard E)", "6 Telli Gitar Ekle (Standard E)"));
        m.addItem(CmdAddDropD, i18n::tr("Add 6-String Guitar (Drop D)", "6 Telli Gitar Ekle (Drop D)"));
        m.addItem(CmdAddGuitar7, i18n::tr("Add 7-String Guitar (Standard B)", "7 Telli Gitar Ekle (Standard B)"));
        m.addItem(CmdAddGuitar8, i18n::tr("Add 8-String Guitar (Standard F#)", "8 Telli Gitar Ekle (Standard F#)"));
        m.addSeparator();
        m.addItem(CmdAddBass4, i18n::tr("Add 4-String Bass", "4 Telli Bas Gitar Ekle"));
        m.addItem(CmdAddBass5, i18n::tr("Add 5-String Bass", "5 Telli Bas Gitar Ekle"));
        m.addSeparator();
        m.addItem(CmdAddTurkishOud, i18n::tr("Add Turkish Oud (6-Course D A E B F# C#)", "Türk Udu Ekle (6 Sıra Tel: Re La Mi Si Fa# Do#)"));
        m.addItem(CmdAddArabicOud, i18n::tr("Add Arabic Oud (6-Course C G D A F C)", "Arap Udu Ekle (6 Sıra Tel: Do Sol Re La Fa Do)"));
        m.addSeparator();
        m.addItem(CmdAddDrums, i18n::tr("Add Drums / Percussion (GM Ch 10)", "Davul / Perküsyon Ekle (GM Ch 10)"));
        m.addSeparator();
        m.addItem(CmdTrackSettings, i18n::tr("Track Settings (Tuning, Capo, Strings, Type)...", "Kanal Ayarları (Akort, Kapo, Tel, Tür)..."));
        m.addItem(CmdDuplicateTrack, i18n::tr("Duplicate Active Track", "Aktif Kanalı Çoğalt"));
        m.addItem(CmdDeleteTrack, i18n::tr("Delete Active Track...", "Aktif Kanalı Sil..."), song.tracks.size() > 1);
        m.addSeparator();
        {
            juce::PopupMenu scaleMenu;
            scaleMenu.addItem(CmdToggleScaleOverlay,
                              i18n::tr("Show Scale Overlay on Fretboard", "Klavyede Dizi Gösterimini Aç/Kapat"),
                              true, fretboard.isScaleEnabled());
            scaleMenu.addSeparator();

            juce::PopupMenu keySub;
            for (int pc = 0; pc < 12; ++pc)
                keySub.addItem(CmdScaleKeyBase + pc, pitchClassKeyDisplay(pc), true,
                               fretboard.isScaleEnabled() && fretboard.getScaleRootPc() == pc);
            scaleMenu.addSubMenu(i18n::tr("Key (Root Note)", "Kök Ton (Key)"), keySub);

            juce::PopupMenu typeSub;
            const auto& lib = getScaleLibrary();
            bool curTrackIsOud = false;
            {
                auto cur = scoreComponent.getCursor();
                if (cur.trackIndex >= 0 && cur.trackIndex < static_cast<int>(song.tracks.size()))
                    curTrackIsOud = song.tracks[static_cast<size_t>(cur.trackIndex)].isOud;
            }
            auto addMakamItems = [&]() {
                typeSub.addSectionHeader(i18n::tr("Turkish Makams / Oud", "Türk Makamları / Ud"));
                for (int i = 0; i < static_cast<int>(lib.size()); ++i) {
                    if (!lib[static_cast<size_t>(i)].isMakam) continue;
                    juce::String lbl = i18n::isTurkish()
                        ? juce::String::fromUTF8(lib[static_cast<size_t>(i)].nameTr)
                        : juce::String(lib[static_cast<size_t>(i)].nameEn);
                    typeSub.addItem(CmdScaleTypeBase + i, lbl, true,
                                    fretboard.isScaleEnabled() && fretboard.getScaleIndex() == i);
                }
            };
            if (curTrackIsOud) {
                addMakamItems();
                typeSub.addSeparator();
            }
            for (int i = 0; i < static_cast<int>(lib.size()); ++i) {
                if (lib[static_cast<size_t>(i)].isMakam) continue;
                if (i == 6 || i == 11 || i == 21)
                    typeSub.addSeparator();
                juce::String lbl = i18n::isTurkish()
                    ? juce::String::fromUTF8(lib[static_cast<size_t>(i)].nameTr)
                    : juce::String(lib[static_cast<size_t>(i)].nameEn);
                typeSub.addItem(CmdScaleTypeBase + i, lbl, true,
                                fretboard.isScaleEnabled() && fretboard.getScaleIndex() == i);
            }
            if (!curTrackIsOud) {
                typeSub.addSeparator();
                addMakamItems();
            }
            scaleMenu.addSubMenu(i18n::tr("Scale Type", "Dizi (Scale) / Makam Türü"), typeSub);

            scaleMenu.addSeparator();
            scaleMenu.addItem(CmdFindScale, i18n::tr("Find Scale from Notes...\tCtrl+Shift+K", "Notalardan Dizi Tahmin Et (Find Scale)...\tCtrl+Shift+K"));
            m.addSubMenu(i18n::tr("Scale on Fretboard", "Klavyede Dizi (Scale)"), scaleMenu);
        }
        m.addItem(CmdFindScale, i18n::tr("Find Scale on Fretboard...\tCtrl+Shift+K", "Klavyede Dizi Tahmin Et (Find Scale)...\tCtrl+Shift+K"));
        bool curTrackIsDrums = false;
        {
            auto cur = scoreComponent.getCursor();
            if (cur.trackIndex >= 0 && cur.trackIndex < static_cast<int>(song.tracks.size()))
                curTrackIsDrums = song.tracks[static_cast<size_t>(cur.trackIndex)].isPercussion;
        }
        m.addItem(CmdArticulation, curTrackIsDrums
            ? i18n::tr("Drum MIDI Register & Presets (GM / GGD / Custom)...", "Davul MIDI Register & Ön Ayarları (GM / GGD / Özel)...")
            : i18n::tr("Track Articulation & Keyswitches...", "Kanal Artikülasyon & Keyswitch..."));
    } else if (idx == 3) {
        m.addItem(CmdToggleNotation, i18n::tr("Show Standard Notation + Tab", "Standart Porte + Tab Göster"), true, scoreComponent.getShowStandardNotation());
        m.addItem(CmdToggleVelocityLane, i18n::tr("Show Velocity Lane below Staff\tCtrl+Shift+L", "Porte Altında Velocity Şeridini Göster\tCtrl+Shift+L"), true, scoreComponent.getShowVelocityLane());
        m.addItem(CmdToggleFretboard, i18n::tr("Show Interactive Fretboard", "Gitar Klavyesini (Fretboard) Göster"), true, showFretboard);
        m.addItem(CmdToggleInspector, i18n::tr("Show Track Mixer & VST Rack", "Kanal Mikseri & VST Panelini Göster"), true, showInspector);
    } else if (idx == 4) {
        juce::PopupMenu langMenu;
        langMenu.addItem(CmdLangEnglish, "English (Default)", true, !i18n::isTurkish());
        langMenu.addItem(CmdLangTurkish, juce::String::fromUTF8("Türkçe"), true, i18n::isTurkish());
        m.addSubMenu(i18n::tr("Language", "Dil (Language)"), langMenu);
        m.addSeparator();
        m.addItem(CmdToggleDiscordRpc, i18n::tr("Discord Rich Presence", "Discord Rich Presence"),
                  true, AppSettings::instance().getDiscordConfig().enabled);
        m.addSeparator();
        m.addItem(CmdPluginManager, i18n::tr("VST / VST3 Plugin Scanner & Manager...", "VST / VST3 Eklenti Tarayıcı ve Yöneticisi..."));
        m.addItem(CmdAudioSettings, i18n::tr("Audio Device Settings (WASAPI / ASIO)...", "Ses Aygıtı Ayarları (WASAPI / ASIO)..."));
        m.addSeparator();
        m.addItem(CmdPanic, i18n::tr("MIDI Panic (All Notes Off)\tEsc", "MIDI Panic (Tüm Notaları Sustur)\tEsc"));
    }
    return m;
}

void MainComponent::menuItemSelected(int id, int) {
    if (id >= CmdOpenRecentBase && id < CmdOpenRecentBase + 20) {
        int idx = id - CmdOpenRecentBase;
        const auto& recents = AppSettings::instance().getRecentFiles();
        if (idx >= 0 && idx < recents.size())
            openRecentFile(juce::File(recents[idx]));
        return;
    }
    if (id == CmdClearRecent) {
        AppSettings::instance().clearRecentFiles();
        menuItemsChanged();
        setStatusMessage(i18n::tr("Recent files list cleared.", "Son açılan dosyalar listesi temizlendi."));
        return;
    }
    if (id >= CmdScaleKeyBase && id < CmdScaleKeyBase + 12) {
        int pc = id - CmdScaleKeyBase;
        if (!showFretboard) { showFretboard = true; resized(); }
        fretboard.setScaleSelection(pc, fretboard.getScaleIndex(), true);
        if (fretboard.onScaleChanged)
            fretboard.onScaleChanged(pc, fretboard.getScaleIndex(), true);
        return;
    }
    if (id >= CmdScaleTypeBase && id < CmdScaleTypeBase + static_cast<int>(getScaleLibrary().size())) {
        int scIdx = id - CmdScaleTypeBase;
        if (!showFretboard) { showFretboard = true; resized(); }
        fretboard.setScaleSelection(fretboard.getScaleRootPc(), scIdx, true);
        if (fretboard.onScaleChanged)
            fretboard.onScaleChanged(fretboard.getScaleRootPc(), scIdx, true);
        return;
    }

    switch (id) {
        case CmdShowWelcome: showWelcomeScreen(); break;
        case CmdNew: doNewSong(); break;
        case CmdOpen: doOpenProject(); break;
        case CmdSave: doSaveProject(false); break;
        case CmdSaveAs: doSaveProject(true); break;
        case CmdImportGp: doImportGuitarPro(); break;
        case CmdImportMidi: doImportMidi(); break;
        case CmdImportPdfImg: doImportPdfOrImage(); break;
        case CmdExportWav: doExportWav(); break;
        case CmdExportMidi: doExportMidi(); break;
        case CmdQuit: juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
        case CmdUndo: performUndo(); break;
        case CmdRedo: performRedo(); break;
        case CmdCut: scoreComponent.cutSelection(); break;
        case CmdCopy: scoreComponent.copySelection(); break;
        case CmdCopyAllTracks: scoreComponent.copySelectionAllTracks(); break;
        case CmdPaste: scoreComponent.pasteAtCursor(); break;
        case CmdSelectAll: scoreComponent.selectAll(); break;
        case CmdRepeatBeat: scoreComponent.duplicateCurrentBeat(); break;
        case CmdChordDialog: doOpenChordDialog(); break;
        case CmdBendDialog: doOpenBendDialog(); break;
        case CmdHumanize: doOpenHumanizeDialog(); break;
        case CmdSwing: doOpenSwingDialog(); break;
        case CmdAiRiff: doOpenAiRiffDialog(); break;
        case CmdAiStrum: doOpenAiStrumDialog(); break;
        case CmdAiFill: doOpenAiFillDialog(); break;
        case CmdShiftStringUp: scoreComponent.shiftNoteString(-1); break;
        case CmdShiftStringDown: scoreComponent.shiftNoteString(+1); break;
        case CmdTransposeUp: scoreComponent.transposeSelection(+1); break;
        case CmdTransposeDown: scoreComponent.transposeSelection(-1); break;
        case CmdTransposeOctaveUp: scoreComponent.transposeSelection(+12); break;
        case CmdTransposeOctaveDown: scoreComponent.transposeSelection(-12); break;
        case CmdInsertBeat: scoreComponent.insertBeatAfterCursor(); break;
        case CmdDeleteBeat: scoreComponent.deleteBeatAtCursor(); break;
        case CmdInsertMeasure:
            scoreComponent.insertMeasureBeforeCursor();
            break;
        case CmdAppendMeasure: {
            int num = 4, den = 4;
            if (!song.tracks.empty() && !song.tracks.front().measures.empty()) {
                num = song.tracks.front().measures.back().timeSigNumerator;
                den = song.tracks.front().measures.back().timeSigDenominator;
            }
            song.appendMeasure(num, den);
            onSongEdited();
            scoreComponent.refreshLayout();
            break;
        }
        case CmdDeleteMeasure:
            scoreComponent.deleteCurrentMeasure();
            break;
        case CmdAddGuitar6: addTrackByTemplate("guitar6"); break;
        case CmdAddDropD: addTrackByTemplate("dropd"); break;
        case CmdAddGuitar7: addTrackByTemplate("guitar7"); break;
        case CmdAddGuitar8: addTrackByTemplate("guitar8"); break;
        case CmdAddBass4: addTrackByTemplate("bass4"); break;
        case CmdAddBass5: addTrackByTemplate("bass5"); break;
        case CmdAddTurkishOud: addTrackByTemplate("oud_tr"); break;
        case CmdAddArabicOud: addTrackByTemplate("oud_ar"); break;
        case CmdAddDrums: addTrackByTemplate("drums"); break;
        case CmdTrackSettings: openTrackSettings(scoreComponent.getCursor().trackIndex); break;
        case CmdDuplicateTrack: duplicateTrack(scoreComponent.getCursor().trackIndex); break;
        case CmdDeleteTrack: deleteTrack(scoreComponent.getCursor().trackIndex); break;
        case CmdFindScale: doFindScale(false, false); break;
        case CmdToggleScaleOverlay: {
            bool nextOn = !fretboard.isScaleEnabled();
            if (nextOn && !showFretboard) { showFretboard = true; resized(); }
            fretboard.setScaleSelection(fretboard.getScaleRootPc(), fretboard.getScaleIndex(), nextOn);
            if (fretboard.onScaleChanged)
                fretboard.onScaleChanged(fretboard.getScaleRootPc(), fretboard.getScaleIndex(), nextOn);
            break;
        }
        case CmdArticulation: openArticulationMapper(scoreComponent.getCursor().trackIndex); break;
        case CmdToggleNotation: {
            bool nextShow = !scoreComponent.getShowStandardNotation();
            scoreComponent.setShowStandardNotation(nextShow);
            transportBar.setShowNotation(nextShow);
            break;
        }
        case CmdToggleVelocityLane: {
            scoreComponent.setShowVelocityLane(!scoreComponent.getShowVelocityLane());
            break;
        }
        case CmdToggleFretboard: showFretboard = !showFretboard; resized(); break;
        case CmdToggleInspector: showInspector = !showInspector; resized(); break;
        case CmdLangEnglish:
            i18n::setLanguage(AppLanguage::English);
            applyLanguage();
            break;
        case CmdLangTurkish:
            i18n::setLanguage(AppLanguage::Turkish);
            applyLanguage();
            break;
        case CmdAudioSettings: openAudioSettings(); break;
        case CmdToggleDiscordRpc: toggleDiscordPresence(); break;
        case CmdPluginManager: openPluginBrowser(scoreComponent.getCursor().trackIndex, true, -1, false); break;
        case CmdPanic: audioEngine.panicAllNotesOff(); break;
        default: break;
    }
}

bool MainComponent::keyPressed(const juce::KeyPress& key) {
    if (welcomeMode) {
        if (key.getModifiers().isCommandDown() && !key.getModifiers().isAltDown()) {
            int code = key.getKeyCode();
            if (code == 'N' || code == 'n') { doNewSong(); return true; }
            if (code == 'O' || code == 'o') { doOpenProject(); return true; }
        }
        return false;
    }

    if (key.getKeyCode() == juce::KeyPress::escapeKey) {
        if (scoreComponent.hasSelection()) {
            scoreComponent.clearSelection();
            return true;
        }
        audioEngine.panicAllNotesOff();
        return true;
    }
    if (key.getModifiers().isCommandDown() && !key.getModifiers().isAltDown()) {
        int code = key.getKeyCode();
        bool shift = key.getModifiers().isShiftDown();
        if (code == 'Z' || code == 'z') { if (shift) performRedo(); else performUndo(); return true; }
        if (code == 'Y' || code == 'y') { performRedo(); return true; }
        if (code == 'S' || code == 's') { doSaveProject(shift); return true; }
        if (code == 'E' || code == 'e') { doExportWav(); return true; }
        if (shift && (code == 'G' || code == 'g')) { doOpenAiFillDialog(); return true; }
        if (shift && (code == 'R' || code == 'r')) { doOpenAiRiffDialog(); return true; }
        if (shift && (code == 'T' || code == 't')) { doOpenAiStrumDialog(); return true; }
        if (shift && (code == 'H' || code == 'h')) { doOpenHumanizeDialog(); return true; }
        if (shift && (code == 'W' || code == 'w')) { doOpenSwingDialog(); return true; }
        if (shift && (code == 'L' || code == 'l')) {
            scoreComponent.setShowVelocityLane(!scoreComponent.getShowVelocityLane());
            return true;
        }
        if (shift && (code == 'K' || code == 'k')) { doFindScale(false, false); return true; }
        if (code == 'O' || code == 'o') { doOpenProject(); return true; }
        if (code == 'N' || code == 'n') { doNewSong(); return true; }
        if (code == 'A' || code == 'a') { scoreComponent.selectAll(); return true; }
        if (code == 'C' || code == 'c') {
            if (shift) scoreComponent.copySelectionAllTracks();
            else scoreComponent.copySelection();
            return true;
        }
        if (code == 'X' || code == 'x') {
            if (shift) scoreComponent.deleteCurrentMeasure();
            else scoreComponent.cutSelection();
            return true;
        }
        if (code == 'V' || code == 'v') { scoreComponent.pasteAtCursor(); return true; }
    }
    return scoreComponent.keyPressed(key);
}

void MainComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
}

void MainComponent::resized() {
    auto r = getLocalBounds();
    menuBar.setBounds(r.removeFromTop(28));

    if (welcomeMode) {
        transportBar.setVisible(false);
        techniqueToolbar.setVisible(false);
        scoreViewport.setVisible(false);
        inspectorPanel.setVisible(false);
        fretboard.setVisible(false);
        statusBar.setVisible(false);
        welcomeScreen.setVisible(true);
        welcomeScreen.setBounds(r);
        return;
    }

    welcomeScreen.setVisible(false);
    transportBar.setVisible(true);
    techniqueToolbar.setVisible(true);
    scoreViewport.setVisible(true);
    statusBar.setVisible(true);

    transportBar.setBounds(r.removeFromTop(48));
    techniqueToolbar.setBounds(r.removeFromTop(42));
    statusBar.setBounds(r.removeFromBottom(26));

    if (showFretboard) {
        fretboard.setVisible(true);
        fretboard.setBounds(r.removeFromBottom(198));
    } else {
        fretboard.setVisible(false);
    }

    if (showInspector) {
        inspectorPanel.setVisible(true);
        inspectorPanel.setBounds(r.removeFromRight(322));
    } else {
        inspectorPanel.setVisible(false);
    }

    scoreViewport.setBounds(r);
    scoreComponent.refreshLayout();
}

} // namespace notate
