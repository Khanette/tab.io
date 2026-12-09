#pragma once

#include "../model/TabModel.h"
#include "../model/DrumMap.h"
#include "../model/ChordLibrary.h"
#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace notate {

class TabScoreComponent : public juce::Component {
public:
    TabScoreComponent();
    ~TabScoreComponent() override = default;

    void setSong(Song* songPtr);
    void setCursor(const CursorPos& pos);
    CursorPos getCursor() const { return cursor; }

    void setShowStandardNotation(bool show);
    bool getShowStandardNotation() const { return showStandardNotation; }

    void setZoom(float z);
    float getZoom() const { return zoom; }

    void setPlayhead(int measureIdx, int beatIdx, bool isPlaying);
    void setLoopRange(bool enabled, int startMeasure, int endMeasure);

    // Trigger recalculation of page layout & repaint
    void refreshLayout();
    juce::Rectangle<int> getMeasureBounds(int measureIdx) const;

    // Selection & Clipboard (Guitar Pro style)
    bool hasSelection() const { return selectionActive; }
    bool hasClipboard() const { return !clipboardSlices.empty() || (clipboardAllTracks && !allTracksClipboard.empty()); }
    int getSelectedBeatCount() const;
    void getSelectedMeasureRange(int& outStartMeasure, int& outEndMeasure) const;
    void selectAll();
    void selectCurrentMeasure();
    void clearSelection();
    void copySelection();
    void copySelectionAllTracks();
    void cutSelection();
    void pasteAtCursor();
    void deleteSelectionOrNote();
    void duplicateCurrentBeat();
    void shiftNoteString(int deltaString);
    void transposeSelection(int semitones);

    // Editing helpers invoked from keyboard, toolbar, fretboard, or drum map
    void setFretAtCursor(int fret, bool advanceAfter = false);
    void toggleDrumHitAtCursor(int preferredLane, int gmMidiNote);
    void clearNoteAtCursor();
    void toggleRestAtCursor();
    void setDurationAtCursor(Duration d);
    void stepDurationAtCursor(int delta);
    void toggleDottedAtCursor();
    void toggleTripletAtCursor();
    void toggleTechniqueAtCursor(const juce::String& techniqueId);
    void toggleDownstrumAtCursor();
    void toggleUpstrumAtCursor();
    void setStrumDurationAtCursor(int divisor);
    void setDynamicAtCursor(Dynamic dyn);
    void applyChordAtCursor(const juce::String& chordName, const std::vector<int>& frets,
                            bool writeNotes, bool showDiagram, bool addDownstrum, int strumDurationDiv = 32);
    void clearChordAtCursor();
    void insertBeatAfterCursor();
    void deleteBeatAtCursor();
    void deleteCurrentMeasure();

    // Callbacks
    std::function<void()> onSongModified;
    std::function<void(const CursorPos&)> onCursorMoved;
    std::function<void(int trackIndex, const Note& note)> onAuditionNote;
    std::function<void(int trackIndex, const Beat& beat)> onAuditionBeat;
    std::function<void()> onTogglePlay;
    std::function<void()> onStopPlay;
    std::function<void(const juce::String&)> onStatusHint;
    std::function<void()> onRequestAiFill;
    std::function<void()> onRequestChordDialog;
    std::function<void()> onRequestHumanizeDialog;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    struct BeatAddress {
        int measureIndex = 0;
        int beatIndex = 0;

        bool operator==(const BeatAddress& o) const {
            return measureIndex == o.measureIndex && beatIndex == o.beatIndex;
        }
        bool operator!=(const BeatAddress& o) const { return !(*this == o); }
        bool operator<(const BeatAddress& o) const {
            return (measureIndex != o.measureIndex) ? (measureIndex < o.measureIndex) : (beatIndex < o.beatIndex);
        }
        bool operator<=(const BeatAddress& o) const { return (*this < o) || (*this == o); }
    };

    struct BeatRect {
        int measureIndex = 0;
        int beatIndex = 0;
        float x = 0.0f;
        float width = 36.0f;
    };

    struct MeasureLayout {
        int measureIndex = 0;
        int systemIndex = 0;
        juce::Rectangle<float> bounds;
        juce::Rectangle<float> timeSigBadgeRect;
        float notationTopY = 0.0f;
        float tabTopY = 0.0f;
        std::vector<BeatRect> beats;
    };

    struct SystemRow {
        int startMeasure = 0;
        int endMeasure = 0; // exclusive
        float y = 0.0f;
        float height = 180.0f;
        float notationTopY = 0.0f;
        float tabTopY = 0.0f;
    };

    Track* getActiveTrack();
    const Track* getActiveTrack() const;
    Beat* getCursorBeat();
    bool hitTestPoint(float mx, float my, int& outMeasure, int& outBeat, int& outString) const;
    void getNormalizedSelection(BeatAddress& outStart, BeatAddress& outEnd) const;
    bool isBeatSelected(int measureIdx, int beatIdx) const;
    void forEachSelectedBeat(const std::function<void(Measure&, Beat&, int, int)>& fn);
    bool trySetBeatTiming(Measure& meas, int beatIdx, Duration newDur, bool newDotted,
                          int newTupNum, int newTupDen, juce::String& rejectReason);
    void showTimeSignatureMenu(int measureIdx, juce::Point<int> screenPos);
    void showContextMenu(juce::Point<int> screenPos);
    void clampCursor();
    void rebuildLayout();
    void drawHeader(juce::Graphics& g, float pageX, float pageW);
    void drawSystem(juce::Graphics& g, const SystemRow& sys, const Track& track, float pageX, float pageW);
    void drawStandardNotationNote(juce::Graphics& g, const Track& track, const Beat& beat,
                                  int measureIdx, int beatIdx,
                                  float centerX, float notationTopY, float lineSpacing);
    void drawTabBeat(juce::Graphics& g, const Track& track, const Measure& meas, int beatIdx,
                     const BeatRect& bRect, const BeatRect* nextRect,
                     float tabTopY, float stringSpacing, float tabHeight);
    void drawRhythmStemsAndBeams(juce::Graphics& g, const Measure& meas, const MeasureLayout& ml,
                                 float tabBottomY);

    Song* song = nullptr;
    CursorPos cursor;
    bool showStandardNotation = true;
    float zoom = 1.0f;

    int playheadMeasure = 0;
    int playheadBeat = 0;
    bool playheadActive = false;

    bool loopEnabled = false;
    int loopStartM = 0;
    int loopEndM = 0;

    struct ClipboardSlice {
        std::vector<Beat> beats;
        bool isFullMeasure = false;
        int sourceTimeSigNum = 4;
        int sourceTimeSigDen = 4;
    };

    struct TrackClipboardBundle {
        juce::String sourceTrackId;
        int sourceTrackIndex = 0;
        std::vector<ClipboardSlice> slices;
    };

    // Selection & Clipboard state
    bool selectionActive = false;
    bool isMouseDraggingSelection = false;
    BeatAddress selectionAnchor;
    BeatAddress selectionEnd;
    std::vector<ClipboardSlice> clipboardSlices;
    bool clipboardAllTracks = false;
    std::vector<TrackClipboardBundle> allTracksClipboard;

    // Multi-digit fret entry buffer
    int lastDigitEntered = -1;
    juce::int64 lastDigitTimeMs = 0;

    std::vector<SystemRow> systems;
    std::vector<MeasureLayout> measureLayouts;
    float pageLeft = 24.0f;
    float pageWidth = 980.0f;
    float totalContentHeight = 600.0f;
};

} // namespace notate
