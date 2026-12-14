#pragma once

#include "../model/TabModel.h"
#include "../model/MidiExporter.h"
#include "../model/GuitarProImporter.h"
#include "../audio/AudioEngine.h"
#include "Theme.h"
#include "Localization.h"
#include "TransportBar.h"
#include "TechniqueToolbar.h"
#include "TabScoreComponent.h"
#include "TrackInspectorPanel.h"
#include "FretboardComponent.h"
#include "PluginManagerDialog.h"
#include "ArticulationDialog.h"
#include "TrackPropertiesDialog.h"
#include "ChordDialog.h"
#include "BendDialog.h"
#include "HumanizeDialog.h"
#include "SwingDialog.h"
#include "AudioSettingsDialog.h"
#include "PdfImageImportDialog.h"
#include "WavExportDialog.h"
#include "AiFillDialog.h"
#include "AiGeneratorDialogs.h"
#include "WelcomeScreenComponent.h"
#include "../util/DiscordPresence.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace notate {

class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      private juce::Timer {
public:
    MainComponent();
    ~MainComponent() override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex(int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected(int menuItemID, int topLevelMenuIndex) override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void requestQuitWithSavePrompt(std::function<void()> onConfirmQuit);

private:
    enum MenuCmd {
        CmdShowWelcome = 99,
        CmdNew = 100, CmdOpen, CmdSave, CmdSaveAs, CmdImportGp, CmdImportMidi, CmdImportPdfImg, CmdExportWav, CmdExportMidi, CmdQuit,
        CmdUndo = 200, CmdRedo, CmdCut, CmdCopy, CmdCopyAllTracks, CmdPaste, CmdSelectAll, CmdRepeatBeat, CmdChordDialog, CmdBendDialog, CmdHumanize, CmdSwing, CmdAiRiff, CmdAiStrum, CmdAiFill,
        CmdShiftStringUp, CmdShiftStringDown, CmdTransposeUp, CmdTransposeDown, CmdTransposeOctaveUp, CmdTransposeOctaveDown,
        CmdInsertBeat, CmdDeleteBeat, CmdInsertMeasure, CmdAppendMeasure, CmdDeleteMeasure,
        CmdAddGuitar6 = 300, CmdAddDropD, CmdAddGuitar7, CmdAddGuitar8, CmdAddBass4, CmdAddBass5, CmdAddTurkishOud, CmdAddArabicOud, CmdAddDrums,
        CmdTrackSettings, CmdDuplicateTrack, CmdDeleteTrack, CmdFindScale, CmdToggleScaleOverlay, CmdArticulation,
        CmdToggleNotation = 400, CmdToggleVelocityLane, CmdToggleFretboard, CmdToggleInspector,
        CmdAudioSettings = 500, CmdPluginManager, CmdToggleDiscordRpc, CmdPanic, CmdLangEnglish, CmdLangTurkish,
        CmdOpenRecentBase = 1000,
        CmdClearRecent = 1099,
        CmdScaleKeyBase = 1200,
        CmdScaleTypeBase = 1300
    };

    void timerCallback() override;
    void pushUndoSnapshot();
    void performUndo();
    void performRedo();
    void onSongEdited();
    void syncAllUiFromCursor();
    juce::String getDocumentDisplayName() const;
    void markDocumentDirty();
    void markDocumentClean();
    void updateDirtyStateFromRevisions();
    void updateWindowTitle();
    void applyLanguage();
    void setStatusMessage(const juce::String& msg);

    void doNewSong();
    void openTemplateSong(Song templateSong);
    void showWelcomeScreen();
    void exitWelcomeMode();
    void doOpenProject();
    void openProjectFile(const juce::File& file);
    void openRecentFile(const juce::File& file);
    void doSaveProject(bool saveAs, std::function<void(bool)> onComplete = {});
    void doImportGuitarPro();
    void importGuitarProFile(const juce::File& file);
    void doImportMidi();
    void importMidiFile(const juce::File& file);
    void doImportPdfOrImage();
    void doOpenAiFillDialog();
    void doOpenAiRiffDialog();
    void doOpenAiStrumDialog();
    void doExportWav();
    void doExportMidi();

    void openPluginBrowser(int targetTrackIdx, bool isInstrument, int fxSlot, bool pickerMode);
    void openArticulationMapper(int trackIdx);
    void openTrackSettings(int trackIdx);
    void doOpenChordDialog();
    void doOpenBendDialog();
    void doOpenHumanizeDialog();
    void doOpenSwingDialog();
    void doFindScale(bool forceCurrentMeasureOnly = false, bool forceWholeTrack = false);
    void openAudioSettings();
    void toggleDiscordPresence();
    void pushDiscordPresenceUpdate(bool forceImmediate = false);
    void addTrackByTemplate(const juce::String& type);
    void duplicateTrack(int trackIdx);
    void moveTrack(int fromIdx, int toIdx);
    void deleteTrack(int trackIdx);
    int findTrackIndexById(const juce::String& trackId) const;
    void trackLaunchedDialog(juce::DialogWindow* dw);
    void closeAllLaunchedDialogs();
    void resetLoopRange();

    NotateLookAndFeel lnf;
    Song song;
    juce::File currentProjectFile;
    std::vector<juce::var> undoStack;
    std::vector<juce::var> redoStack;
    std::vector<uint64_t> undoRevisions;
    std::vector<uint64_t> redoRevisions;
    uint64_t nextEditRevision = 0;
    uint64_t currentEditRevision = 0;
    uint64_t savedEditRevision = 0;
    bool forceDirty = false;
    bool hasUnsavedChanges = false;
    bool quitPromptActive = false;

    AudioEngine audioEngine;
    DiscordPresenceManager discordPresence;

    juce::MenuBarComponent menuBar;
    TransportBar transportBar;
    TechniqueToolbar techniqueToolbar;
    juce::Viewport scoreViewport;
    TabScoreComponent scoreComponent;
    TrackInspectorPanel inspectorPanel;
    FretboardComponent fretboard;
    WelcomeScreenComponent welcomeScreen;
    juce::Label statusBar;
    juce::TooltipWindow tooltipWindow { this, 450 };

    bool welcomeMode = true;
    bool showFretboard = true;
    bool showInspector = true;
    int lastAutoScrolledMeasure = -1;
    bool wasPlayingLastTick = false;

    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<juce::DocumentWindow> aiFillWindow;
    AiFillDialogComponent* aiFillComp = nullptr;
    std::unique_ptr<juce::DocumentWindow> aiRiffWindow;
    std::unique_ptr<juce::DocumentWindow> aiStrumWindow;
    std::vector<juce::Component::SafePointer<juce::DialogWindow>> openDialogs;
};

} // namespace notate
