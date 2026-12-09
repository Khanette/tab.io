#include "TabScoreComponent.h"
#include <cmath>

namespace notate {

namespace {

// Maps MIDI pitch to diatonic staff step (C4 = 0, D4 = 1, E4 = 2, F4 = 3, G4 = 4, A4 = 5, B4 = 6, C5 = 7...)
void midiToDiatonicStep(int midiNote, int& outStep, bool& outSharp) {
    static const int stepInOctave[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    static const bool isSharpTable[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
    int octave = (midiNote / 12) - 5; // C4 = MIDI 60 -> octave 0
    int pc = ((midiNote % 12) + 12) % 12;
    outStep = octave * 7 + stepInOctave[pc];
    outSharp = isSharpTable[pc];
}

juce::String bendLabel(float semitones) {
    if (semitones <= 0.6f) return "1/4";
    if (semitones <= 1.25f) return "1/2";
    if (semitones <= 2.25f) return "full";
    if (semitones <= 3.25f) return "1 1/2";
    return "2";
}

} // namespace

TabScoreComponent::TabScoreComponent() {
    setWantsKeyboardFocus(true);
    setOpaque(true);
}

void TabScoreComponent::setSong(Song* songPtr) {
    song = songPtr;
    clampCursor();
    refreshLayout();
}

void TabScoreComponent::setCursor(const CursorPos& pos) {
    cursor = pos;
    clampCursor();
    lastDigitEntered = -1;
    repaint();
    if (onCursorMoved)
        onCursorMoved(cursor);
}

void TabScoreComponent::setShowStandardNotation(bool show) {
    showStandardNotation = show;
    refreshLayout();
}

void TabScoreComponent::setZoom(float z) {
    zoom = std::clamp(z, 0.7f, 1.8f);
    refreshLayout();
}

void TabScoreComponent::setPlayhead(int measureIdx, int beatIdx, bool isPlaying) {
    if (playheadMeasure != measureIdx || playheadBeat != beatIdx || playheadActive != isPlaying) {
        playheadMeasure = measureIdx;
        playheadBeat = beatIdx;
        playheadActive = isPlaying;
        repaint();
    }
}

void TabScoreComponent::setLoopRange(bool enabled, int startMeasure, int endMeasure) {
    loopEnabled = enabled;
    loopStartM = startMeasure;
    loopEndM = endMeasure;
    repaint();
}

Track* TabScoreComponent::getActiveTrack() {
    if (!song || song->tracks.empty()) return nullptr;
    int idx = std::clamp(cursor.trackIndex, 0, static_cast<int>(song->tracks.size()) - 1);
    return &song->tracks[static_cast<size_t>(idx)];
}

const Track* TabScoreComponent::getActiveTrack() const {
    if (!song || song->tracks.empty()) return nullptr;
    int idx = std::clamp(cursor.trackIndex, 0, static_cast<int>(song->tracks.size()) - 1);
    return &song->tracks[static_cast<size_t>(idx)];
}

Beat* TabScoreComponent::getCursorBeat() {
    auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return nullptr;
    int m = std::clamp(cursor.measureIndex, 0, static_cast<int>(tr->measures.size()) - 1);
    auto& meas = tr->measures[static_cast<size_t>(m)];
    if (meas.beats.empty()) {
        Beat b; b.isRest = true;
        meas.beats.push_back(b);
    }
    int bIdx = std::clamp(cursor.beatIndex, 0, static_cast<int>(meas.beats.size()) - 1);
    return &meas.beats[static_cast<size_t>(bIdx)];
}

void TabScoreComponent::clampCursor() {
    if (!song || song->tracks.empty()) return;
    cursor.trackIndex = std::clamp(cursor.trackIndex, 0, static_cast<int>(song->tracks.size()) - 1);
    const auto& tr = song->tracks[static_cast<size_t>(cursor.trackIndex)];
    if (tr.measures.empty()) return;
    cursor.measureIndex = std::clamp(cursor.measureIndex, 0, static_cast<int>(tr.measures.size()) - 1);
    const auto& m = tr.measures[static_cast<size_t>(cursor.measureIndex)];
    cursor.beatIndex = std::clamp(cursor.beatIndex, 0, std::max(0, static_cast<int>(m.beats.size()) - 1));
    cursor.stringIndex = std::clamp(cursor.stringIndex, 0, std::max(0, tr.getStringCount() - 1));
}

void TabScoreComponent::refreshLayout() {
    rebuildLayout();
    int minH = static_cast<int>(std::ceil(totalContentHeight)) + 40;
    int targetW = getParentWidth() > 100 ? getParentWidth() : std::max(900, getWidth());
    if (getHeight() != minH || getWidth() != targetW)
        setSize(targetW, std::max(minH, getParentHeight()));
    repaint();
}

void TabScoreComponent::resized() {
    rebuildLayout();
}

void TabScoreComponent::rebuildLayout() {
    systems.clear();
    measureLayouts.clear();

    const auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) {
        totalContentHeight = 400.0f;
        return;
    }

    float availW = static_cast<float>(std::max(720, getWidth()));
    float marginX = 24.0f;
    pageLeft = marginX;
    pageWidth = std::max(660.0f, availW - marginX * 2.0f);

    float innerLeft = pageLeft + 26.0f;
    float innerRight = pageLeft + pageWidth - 26.0f;
    float clefMargin = 48.0f * zoom;
    float rowUsableW = std::max(300.0f, (innerRight - innerLeft) - clefMargin);

    float stringSp = 15.5f * zoom;
    float tabH = stringSp * static_cast<float>(std::max(1, tr->getStringCount() - 1));
    float notationSp = 9.0f * zoom;
    float notationH = showStandardNotation ? (notationSp * 4.0f) : 0.0f;
    float topPad = 34.0f * zoom;     // Room for markers, chords, PM, bends
    float gapBetween = showStandardNotation ? (30.0f * zoom) : 0.0f;
    float bottomPad = 42.0f * zoom;  // Room for stems, beams, dynamics

    // Estimate ideal width of each measure based on beat count
    int numMeasures = static_cast<int>(tr->measures.size());
    std::vector<float> minWidths(static_cast<size_t>(numMeasures), 180.0f);
    for (int m = 0; m < numMeasures; ++m) {
        int bCount = std::max(1, static_cast<int>(tr->measures[static_cast<size_t>(m)].beats.size()));
        float extraSig = (m == 0) ? (30.0f * zoom) : 0.0f;
        minWidths[static_cast<size_t>(m)] = extraSig + std::max(150.0f * zoom, static_cast<float>(bCount) * 34.0f * zoom + 28.0f * zoom);
    }

    // Wrap measures into systems
    float curY = 104.0f * zoom; // After title header
    int mStart = 0;
    while (mStart < numMeasures) {
        float accW = 0.0f;
        int mEnd = mStart;
        while (mEnd < numMeasures) {
            float mw = minWidths[static_cast<size_t>(mEnd)];
            if (mEnd > mStart && accW + mw > rowUsableW)
                break;
            accW += mw;
            ++mEnd;
        }
        if (mEnd == mStart) ++mEnd;

        // Reserve extra vertical headroom ONLY on systems that contain Guitar Pro chord diagrams
        bool rowHasChordDiagram = false;
        for (int m = mStart; m < mEnd && !rowHasChordDiagram; ++m) {
            for (const auto& b : tr->measures[static_cast<size_t>(m)].beats) {
                if (!b.chordDiagramFrets.empty()) {
                    rowHasChordDiagram = true;
                    break;
                }
            }
        }
        float rowTopPad = topPad + (rowHasChordDiagram ? (58.0f * zoom) : 0.0f);
        float rowHeight = rowTopPad + notationH + gapBetween + tabH + bottomPad;

        SystemRow row;
        row.startMeasure = mStart;
        row.endMeasure = mEnd;
        row.y = curY;
        row.height = rowHeight;
        row.notationTopY = curY + rowTopPad;
        row.tabTopY = row.notationTopY + notationH + gapBetween;

        // Justify measure widths across full row (except short final row)
        float scale = (mEnd < numMeasures || accW > rowUsableW * 0.65f)
            ? (rowUsableW / std::max(1.0f, accW))
            : 1.0f;

        float x = innerLeft + clefMargin;
        int sysIdx = static_cast<int>(systems.size());

        for (int m = mStart; m < mEnd; ++m) {
            float mw = minWidths[static_cast<size_t>(m)] * scale;
            MeasureLayout ml;
            ml.measureIndex = m;
            ml.systemIndex = sysIdx;
            ml.bounds = juce::Rectangle<float>(x, curY, mw, rowHeight);
            ml.notationTopY = row.notationTopY;
            ml.tabTopY = row.tabTopY;

            const auto& meas = tr->measures[static_cast<size_t>(m)];
            bool showBigTimeSig = (m == 0) ||
                (meas.timeSigNumerator != tr->measures[static_cast<size_t>(m - 1)].timeSigNumerator ||
                 meas.timeSigDenominator != tr->measures[static_cast<size_t>(m - 1)].timeSigDenominator);
            float leftInset = (showBigTimeSig || m == mStart) ? (28.0f * zoom) : (16.0f * zoom);
            float rightInset = 12.0f * zoom;
            float beatAreaW = std::max(40.0f, mw - leftInset - rightInset);
            float braceTop = showStandardNotation ? row.notationTopY : row.tabTopY;
            ml.timeSigBadgeRect = juce::Rectangle<float>(x + 20.0f * zoom, braceTop - 18.0f * zoom, 32.0f * zoom, 15.0f * zoom);

            // Proportional spacing weighted softly by beat duration
            std::vector<float> weights;
            float totalWeight = 0.0f;
            for (const auto& b : meas.beats) {
                float w = static_cast<float>(std::pow(std::max(0.125, b.getQuarterLength()), 0.45));
                weights.push_back(w);
                totalWeight += w;
            }
            if (totalWeight <= 0.0f) totalWeight = 1.0f;

            float bx = x + leftInset;
            for (size_t bi = 0; bi < meas.beats.size(); ++bi) {
                float bw = beatAreaW * (weights[bi] / totalWeight);
                BeatRect br;
                br.measureIndex = m;
                br.beatIndex = static_cast<int>(bi);
                br.x = bx;
                br.width = bw;
                ml.beats.push_back(br);
                bx += bw;
            }

            measureLayouts.push_back(std::move(ml));
            x += mw;
        }

        systems.push_back(row);
        curY += rowHeight + 18.0f * zoom;
        mStart = mEnd;
    }

    totalContentHeight = curY + 40.0f;
}

juce::Rectangle<int> TabScoreComponent::getMeasureBounds(int measureIdx) const {
    if (measureIdx >= 0 && measureIdx < static_cast<int>(measureLayouts.size()))
        return measureLayouts[static_cast<size_t>(measureIdx)].bounds.toNearestInt();
    return {};
}

void TabScoreComponent::drawHeader(juce::Graphics& g, float px, float pw) {
    if (!song) return;
    const auto* tr = getActiveTrack();

    g.setColour(theme::sheetInk);
    g.setFont(juce::Font(24.0f * zoom, juce::Font::bold));
    g.drawText(song->title.isNotEmpty() ? song->title : "Untitled Tab",
               static_cast<int>(px + 24), static_cast<int>(18 * zoom),
               static_cast<int>(pw - 48), static_cast<int>(30 * zoom),
               juce::Justification::centred);

    g.setColour(theme::sheetInk.withAlpha(0.68f));
    g.setFont(juce::Font(13.5f * zoom, juce::Font::italic));
    g.drawText(song->artist,
               static_cast<int>(px + 24), static_cast<int>(47 * zoom),
               static_cast<int>(pw - 48), static_cast<int>(20 * zoom),
               juce::Justification::centred);

    // Tempo & Track info line
    g.setColour(theme::sheetInk);
    g.setFont(juce::Font(12.5f * zoom, juce::Font::bold));
    juce::String tempoText = "Tempo: " + juce::String(static_cast<int>(std::round(song->tempo))) + " BPM";
    g.drawText(tempoText, static_cast<int>(px + 28), static_cast<int>(70 * zoom),
               static_cast<int>(200 * zoom), static_cast<int>(20 * zoom), juce::Justification::left);

    if (tr) {
        juce::String tuningStr;
        for (int i = tr->getStringCount() - 1; i >= 0; --i) {
            tuningStr += midiNoteToName(tr->stringTuning[static_cast<size_t>(i)]);
            if (i > 0) tuningStr += " ";
        }
        juce::String info = tr->name + (tr->isPercussion ? " (Drums)" : ("  |  Tuning: " + tuningStr));
        g.setColour(tr->colour.darker(0.35f));
        g.drawText(info, static_cast<int>(px + 220 * zoom), static_cast<int>(70 * zoom),
                   static_cast<int>(pw - 248 * zoom), static_cast<int>(20 * zoom), juce::Justification::right);
    }
}

void TabScoreComponent::drawStandardNotationNote(juce::Graphics& g, const Track& track, const Beat& beat,
                                                 int measureIdx, int beatIdx,
                                                 float centerX, float notationTopY, float lineSpacing) {
    float staffBottomY = notationTopY + 4.0f * lineSpacing;

    if (beat.isRest || beat.notes.empty()) {
        g.setColour(theme::sheetInk.withAlpha(0.75f));
        g.setFont(juce::Font(13.0f * zoom, juce::Font::bold));
        juce::String sym = (beat.duration == Duration::Whole || beat.duration == Duration::Half) ? "-" : "z";
        g.drawText(sym, static_cast<int>(centerX - 8), static_cast<int>(notationTopY + lineSpacing),
                   16, static_cast<int>(lineSpacing * 2.2f), juce::Justification::centred);
        return;
    }

    // Reference diatonic step of bottom staff line:
    // Treble Guitar (8vb): written E4 (sounding E3 = MIDI 52 -> +12 = E4 step 2)
    // Bass (8vb): written G2 (sounding G1 = MIDI 31 -> +12 = G2 step -10)
    int bottomLineStep = (track.clef == ClefType::Bass) ? -10 : 2;
    int pitchShift = (track.clef == ClefType::Percussion) ? 0 : 12;

    float minNoteY = 1e9f;
    float maxNoteY = -1e9f;
    float headRx = 4.6f * zoom;
    float headRy = 3.4f * zoom;

    for (const auto& note : beat.notes) {
        float noteY = staffBottomY;
        bool isSharp = false;
        DrumNoteHead drumHead = DrumNoteHead::Normal;

        if (track.isPercussion) {
            int relStep = 5;
            if (const auto* dp = findDrumPieceByMidi(note.fret)) {
                relStep = dp->staffRelStep;
                drumHead = dp->noteHead;
            } else {
                // Fallback staff mapping for uncommon GM drum numbers
                relStep = std::clamp(9 - note.stringIndex * 2, 0, 10);
            }
            noteY = staffBottomY - static_cast<float>(relStep) * (lineSpacing * 0.5f);
            noteY = std::clamp(noteY, notationTopY - lineSpacing * 2.5f, staffBottomY + lineSpacing * 2.0f);
        } else {
            int midi = track.getMidiNoteFor(note.stringIndex, note.fret) + pitchShift;
            int step = 0;
            midiToDiatonicStep(midi, step, isSharp);

            int relStep = step - bottomLineStep;
            noteY = staffBottomY - static_cast<float>(relStep) * (lineSpacing * 0.5f);
            noteY = std::clamp(noteY, notationTopY - lineSpacing * 3.0f, staffBottomY + lineSpacing * 3.0f);
        }

        minNoteY = std::min(minNoteY, noteY);
        maxNoteY = std::max(maxNoteY, noteY);

        // Ledger lines
        g.setColour(theme::sheetInk.withAlpha(0.7f));
        if (noteY < notationTopY - lineSpacing * 0.4f) {
            for (float ly = notationTopY - lineSpacing; ly >= noteY - 1.0f; ly -= lineSpacing)
                g.drawLine(centerX - headRx * 1.6f, ly, centerX + headRx * 1.6f, ly, 1.0f);
        } else if (noteY > staffBottomY + lineSpacing * 0.4f) {
            for (float ly = staffBottomY + lineSpacing; ly <= noteY + 1.0f; ly += lineSpacing)
                g.drawLine(centerX - headRx * 1.6f, ly, centerX + headRx * 1.6f, ly, 1.0f);
        }

        // Sharp accidental
        if (isSharp && !track.isPercussion) {
            g.setColour(theme::sheetInk);
            g.setFont(juce::Font(11.0f * zoom, juce::Font::bold));
            g.drawText("#", static_cast<int>(centerX - headRx * 2.8f), static_cast<int>(noteY - 7 * zoom),
                       static_cast<int>(10 * zoom), static_cast<int>(14 * zoom), juce::Justification::centred);
        }

        // Notehead
        g.setColour(note.isGhost ? theme::sheetInk.withAlpha(0.45f) : theme::sheetInk);
        if (note.isDead || (track.isPercussion && (drumHead == DrumNoteHead::Cross || drumHead == DrumNoteHead::CircledCross))) {
            float xr = 3.8f * zoom;
            g.drawLine(centerX - xr, noteY - xr, centerX + xr, noteY + xr, 1.6f);
            g.drawLine(centerX - xr, noteY + xr, centerX + xr, noteY - xr, 1.6f);
            if (track.isPercussion && drumHead == DrumNoteHead::CircledCross) {
                // Open Hi-Hat indicator circle
                g.drawEllipse(centerX - xr * 1.25f, noteY - xr * 1.25f, xr * 2.5f, xr * 2.5f, 1.2f);
            }
        } else if (track.isPercussion && drumHead == DrumNoteHead::Diamond) {
            float dr = 4.2f * zoom;
            juce::Path diam;
            diam.startNewSubPath(centerX, noteY - dr);
            diam.lineTo(centerX + dr, noteY);
            diam.lineTo(centerX, noteY + dr);
            diam.lineTo(centerX - dr, noteY);
            diam.closeSubPath();
            g.strokePath(diam, juce::PathStrokeType(1.5f));
        } else if (beat.duration == Duration::Whole || beat.duration == Duration::Half) {
            g.drawEllipse(centerX - headRx, noteY - headRy, headRx * 2.0f, headRy * 2.0f, 1.6f);
        } else {
            g.fillEllipse(centerX - headRx, noteY - headRy, headRx * 2.0f, headRy * 2.0f);
        }

        if (beat.isDotted)
            g.fillEllipse(centerX + headRx + 2.5f * zoom, noteY - 1.5f * zoom, 3.0f * zoom, 3.0f * zoom);

        // Standard notation Tie arc (same measure, across barlines, and across system line breaks)
        if (!note.isDead && measureIdx >= 0 && measureIdx < static_cast<int>(measureLayouts.size())) {
            const auto& curMl = measureLayouts[static_cast<size_t>(measureIdx)];

            // Find logical next beat across measure boundaries
            int nm = measureIdx;
            int nb = beatIdx + 1;
            while (nm < static_cast<int>(track.measures.size()) && nb >= static_cast<int>(track.measures[static_cast<size_t>(nm)].beats.size())) {
                ++nm;
                nb = 0;
            }
            const Note* nextTied = nullptr;
            if (nm < static_cast<int>(track.measures.size())) {
                const auto& nBeat = track.measures[static_cast<size_t>(nm)].beats[static_cast<size_t>(nb)];
                if (!nBeat.isRest) {
                    if (const auto* cand = nBeat.findNoteOnString(note.stringIndex))
                        if (cand->isTied) nextTied = cand;
                }
            }

            if (nextTied && nm < static_cast<int>(measureLayouts.size())) {
                const auto& nextMl = measureLayouts[static_cast<size_t>(nm)];
                g.setColour(theme::sheetInk.withAlpha(0.82f));
                float arcY = noteY + headRy + 1.5f * zoom;
                if (nextMl.systemIndex == curMl.systemIndex && nb < static_cast<int>(nextMl.beats.size())) {
                    float x1 = centerX + headRx * 0.65f;
                    float x2 = nextMl.beats[static_cast<size_t>(nb)].x + nextMl.beats[static_cast<size_t>(nb)].width * 0.5f - headRx * 0.65f;
                    if (x2 > x1 + 3.0f) {
                        float midX = (x1 + x2) * 0.5f;
                        juce::Path tieArc;
                        tieArc.startNewSubPath(x1, arcY);
                        tieArc.quadraticTo(midX, arcY + 6.5f * zoom, x2, arcY);
                        g.strokePath(tieArc, juce::PathStrokeType(1.25f));
                    }
                } else {
                    // Outgoing tie stub at system line break
                    float x1 = centerX + headRx * 0.65f;
                    float x2 = curMl.bounds.getRight() + 4.0f * zoom;
                    juce::Path tieArc;
                    tieArc.startNewSubPath(x1, arcY);
                    tieArc.quadraticTo((x1 + x2) * 0.5f, arcY + 5.5f * zoom, x2, arcY + 2.0f * zoom);
                    g.strokePath(tieArc, juce::PathStrokeType(1.25f));
                }
            }

            // Incoming tie stub on Beat 0 of a new system row
            if (note.isTied && beatIdx == 0 && measureIdx > 0
                && measureLayouts[static_cast<size_t>(measureIdx - 1)].systemIndex != curMl.systemIndex
                && beatIdx < static_cast<int>(curMl.beats.size())) {
                g.setColour(theme::sheetInk.withAlpha(0.82f));
                float arcY = noteY + headRy + 1.5f * zoom;
                float x2 = centerX - headRx * 0.65f;
                float x1 = curMl.beats[0].x - 9.0f * zoom;
                juce::Path tieArc;
                tieArc.startNewSubPath(x1, arcY + 2.0f * zoom);
                tieArc.quadraticTo((x1 + x2) * 0.5f, arcY + 5.5f * zoom, x2, arcY);
                g.strokePath(tieArc, juce::PathStrokeType(1.25f));
            }
        }
    }

    // Stem for standard notation (Half and shorter)
    if (beat.duration != Duration::Whole && minNoteY < 1e8f) {
        g.setColour(theme::sheetInk);
        float stemX = centerX + headRx - 0.5f;
        float stemTop = minNoteY - 22.0f * zoom;
        g.drawLine(stemX, maxNoteY, stemX, stemTop, 1.25f);

        // Quick flags for 8th/16th/32nd
        int flagCount = 0;
        if (beat.duration == Duration::Eighth) flagCount = 1;
        else if (beat.duration == Duration::Sixteenth) flagCount = 2;
        else if (beat.duration == Duration::ThirtySecond) flagCount = 3;

        for (int f = 0; f < flagCount; ++f) {
            float fy = stemTop + f * 4.5f * zoom;
            juce::Path p;
            p.startNewSubPath(stemX, fy);
            p.quadraticTo(stemX + 8.0f * zoom, fy + 3.0f * zoom, stemX + 5.0f * zoom, fy + 9.0f * zoom);
            g.strokePath(p, juce::PathStrokeType(1.4f));
        }
    }
}

void TabScoreComponent::drawTabBeat(juce::Graphics& g, const Track& track, const Measure& meas, int beatIdx,
                                    const BeatRect& bRect, const BeatRect* nextRect,
                                    float tabTopY, float stringSpacing, float tabHeight) {
    const auto& beat = meas.beats[static_cast<size_t>(beatIdx)];
    float centerX = bRect.x + bRect.width * 0.5f;

    // Chord name & Guitar Pro-style mini chord diagram above notation/tab
    if (beat.chordName.isNotEmpty() || !beat.chordDiagramFrets.empty()) {
        float anchorTopY = showStandardNotation ? (tabTopY - (4.0f * 9.0f * zoom + 30.0f * zoom)) : tabTopY;

        if (!beat.chordDiagramFrets.empty() && !track.isPercussion) {
            int nStr = std::clamp(static_cast<int>(beat.chordDiagramFrets.size()), 4, 8);
            float strStep = 5.4f * zoom;
            float fretStep = 6.2f * zoom;
            float gridW = strStep * static_cast<float>(nStr - 1);
            float gridH = fretStep * 4.0f;
            float gx = centerX - gridW * 0.5f;
            float gy = anchorTopY - 22.0f * zoom - gridH;

            // Chord name centered right above the diagram
            if (beat.chordName.isNotEmpty()) {
                g.setColour(theme::sheetInk);
                g.setFont(juce::Font(11.0f * zoom, juce::Font::bold));
                g.drawText(beat.chordName, static_cast<int>(centerX - 30 * zoom), static_cast<int>(gy - 22.0f * zoom),
                           static_cast<int>(60 * zoom), static_cast<int>(13 * zoom), juce::Justification::centred);
            }

            int baseFret = computeDiagramBaseFret(beat.chordDiagramFrets);
            int barreF = detectBarreFret(beat.chordDiagramFrets);

            // Nut bar (at baseFret == 1) or base fret number on left
            g.setColour(theme::sheetInk);
            if (baseFret <= 1) {
                g.fillRect(gx - 0.5f, gy - 1.6f * zoom, gridW + 1.0f, 2.2f * zoom);
            } else {
                g.setFont(juce::Font(8.2f * zoom, juce::Font::bold));
                g.drawText(juce::String(baseFret), static_cast<int>(gx - 15.0f * zoom), static_cast<int>(gy),
                           static_cast<int>(13.0f * zoom), static_cast<int>(fretStep + 2.0f), juce::Justification::centredRight);
            }

            // Grid lines (left = lowest string N-1 .. right = highest string 0, standard GP orientation!)
            g.setColour(theme::sheetInk.withAlpha(0.75f));
            for (int f = 0; f <= 4; ++f)
                g.drawLine(gx, gy + f * fretStep, gx + gridW, gy + f * fretStep, 0.8f);
            for (int c = 0; c < nStr; ++c)
                g.drawLine(gx + c * strStep, gy, gx + c * strStep, gy + gridH, 0.8f);

            // Optional barre bar
            if (barreF >= baseFret && barreF < baseFret + 4) {
                int firstCol = nStr, lastCol = -1;
                for (int s = 0; s < nStr; ++s) {
                    if (beat.chordDiagramFrets[static_cast<size_t>(s)] == barreF) {
                        int col = (nStr - 1) - s;
                        firstCol = std::min(firstCol, col);
                        lastCol = std::max(lastCol, col);
                    }
                }
                if (lastCol > firstCol) {
                    float by = gy + (static_cast<float>(barreF - baseFret) + 0.5f) * fretStep;
                    g.setColour(theme::sheetInk);
                    g.fillRoundedRectangle(gx + firstCol * strStep - 2.0f * zoom, by - 1.9f * zoom,
                                           static_cast<float>(lastCol - firstCol) * strStep + 4.0f * zoom,
                                           3.8f * zoom, 1.8f * zoom);
                }
            }

            // Dots & O / X top markers
            float dotR = 2.1f * zoom;
            for (int s = 0; s < nStr; ++s) {
                int col = (nStr - 1) - s; // col 0 = low E, col nStr-1 = high e
                float sx = gx + col * strStep;
                int f = beat.chordDiagramFrets[static_cast<size_t>(s)];
                if (f < 0) {
                    g.setColour(theme::sheetInk.withAlpha(0.75f));
                    float xr = 1.8f * zoom;
                    float my = gy - 5.2f * zoom;
                    g.drawLine(sx - xr, my - xr, sx + xr, my + xr, 1.0f);
                    g.drawLine(sx - xr, my + xr, sx + xr, my - xr, 1.0f);
                } else if (f == 0) {
                    g.setColour(theme::sheetInk);
                    float mr = 1.9f * zoom;
                    g.drawEllipse(sx - mr, gy - 5.2f * zoom - mr, mr * 2.0f, mr * 2.0f, 1.0f);
                } else {
                    int rel = f - baseFret;
                    if (rel >= 0 && rel < 4) {
                        float dy = gy + (static_cast<float>(rel) + 0.5f) * fretStep;
                        g.setColour(theme::sheetInk);
                        g.fillEllipse(sx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);
                    }
                }
            }
        } else if (beat.chordName.isNotEmpty()) {
            g.setColour(juce::Colour(0xff1d4ed8));
            g.setFont(juce::Font(11.5f * zoom, juce::Font::bold));
            g.drawText(beat.chordName, static_cast<int>(centerX - 28 * zoom), static_cast<int>(tabTopY - 26 * zoom),
                       static_cast<int>(56 * zoom), static_cast<int>(14 * zoom), juce::Justification::centred);
        }
    }

    bool anyPalmMute = false;
    bool anyVibrato = false;
    bool anyLetRing = false;

    for (const auto& note : beat.notes) {
        if (note.stringIndex < 0 || note.stringIndex >= track.getStringCount())
            continue;
        float ny = tabTopY + static_cast<float>(note.stringIndex) * stringSpacing;

        if (note.isPalmMute) anyPalmMute = true;
        if (note.isVibrato) anyVibrato = true;
        if (note.isLetRing) anyLetRing = true;

        juce::String label;
        if (note.isDead) label = "X";
        else if (note.isTied) label = "(" + juce::String(note.fret) + ")";
        else if (note.harmonicType == HarmonicType::Pinch) label = "P" + juce::String(note.fret);
        else if (note.harmonicType != HarmonicType::None) label = "<" + juce::String(note.fret) + ">";
        else if (note.isGhost) label = "(" + juce::String(note.fret) + ")";
        else label = juce::String(note.fret);

        // Paper knockout box behind fret number (keep warm GP8 cursor fill visible on active cursor cell)
        float boxW = std::max(14.0f * zoom, label.length() * 7.2f * zoom + 4.0f);
        float boxH = 13.0f * zoom;
        bool isCursorCell = (bRect.measureIndex == cursor.measureIndex
                             && bRect.beatIndex == cursor.beatIndex
                             && note.stringIndex == cursor.stringIndex);
        if (!isCursorCell) {
            g.setColour(theme::sheetPaper);
            g.fillRect(centerX - boxW * 0.5f, ny - boxH * 0.5f, boxW, boxH);
        }

        g.setColour(note.isTied ? theme::sheetInk.withAlpha(0.45f) : theme::sheetInk);
        g.setFont(juce::Font(12.0f * zoom, juce::Font::bold));
        g.drawText(label, static_cast<int>(centerX - boxW * 0.5f), static_cast<int>(ny - boxH * 0.5f),
                   static_cast<int>(boxW), static_cast<int>(boxH), juce::Justification::centred);

        // Bend curved arrow
        if (note.bendType != BendType::None && note.bendSemitones > 0.05f) {
            g.setColour(juce::Colour(0xffdc2626));
            float startX = centerX + boxW * 0.45f;
            float tipX = centerX + std::min(bRect.width * 0.45f, 18.0f * zoom);
            float tipY = tabTopY - 12.0f * zoom;

            juce::Path bendPath;
            bendPath.startNewSubPath(startX, ny - 2.0f);
            bendPath.quadraticTo(tipX, ny - 2.0f, tipX, tipY);
            g.strokePath(bendPath, juce::PathStrokeType(1.4f));

            // Arrowhead
            juce::Path arrow;
            arrow.addTriangle(tipX, tipY - 3.0f, tipX - 3.2f, tipY + 3.0f, tipX + 3.2f, tipY + 3.0f);
            g.fillPath(arrow);

            g.setFont(juce::Font(9.5f * zoom, juce::Font::bold));
            g.drawText(bendLabel(note.bendSemitones), static_cast<int>(tipX - 14), static_cast<int>(tipY - 14 * zoom),
                       28, static_cast<int>(12 * zoom), juce::Justification::centred);

            if (note.bendType == BendType::BendRelease || note.bendType == BendType::PreBendRelease) {
                juce::Path relPath;
                relPath.startNewSubPath(tipX + 2.0f, tipY);
                relPath.quadraticTo(tipX + 9.0f * zoom, tipY + 2.0f, tipX + 9.0f * zoom, ny - 2.0f);
                g.strokePath(relPath, juce::PathStrokeType(1.2f));
            }
        }

        // Resolve logical next & previous beats across measure boundaries (and system breaks!)
        const int curM = bRect.measureIndex;
        const MeasureLayout* curMl = (curM >= 0 && curM < static_cast<int>(measureLayouts.size()))
            ? &measureLayouts[static_cast<size_t>(curM)] : nullptr;

        int nextM = curM;
        int nextB = beatIdx + 1;
        while (nextM < static_cast<int>(track.measures.size())
               && nextB >= static_cast<int>(track.measures[static_cast<size_t>(nextM)].beats.size())) {
            ++nextM;
            nextB = 0;
        }
        const Note* nextNoteOnStr = nullptr;
        const BeatRect* resolvedNextRect = nextRect;
        bool nextOnSameSystem = false;
        if (nextM < static_cast<int>(track.measures.size())) {
            const auto& nBeat = track.measures[static_cast<size_t>(nextM)].beats[static_cast<size_t>(nextB)];
            if (!nBeat.isRest)
                nextNoteOnStr = nBeat.findNoteOnString(note.stringIndex);
            if (curMl && nextM < static_cast<int>(measureLayouts.size())) {
                const auto& nMl = measureLayouts[static_cast<size_t>(nextM)];
                if (nMl.systemIndex == curMl->systemIndex && nextB < static_cast<int>(nMl.beats.size())) {
                    resolvedNextRect = &nMl.beats[static_cast<size_t>(nextB)];
                    nextOnSameSystem = true;
                } else {
                    resolvedNextRect = nullptr;
                    nextOnSameSystem = false;
                }
            }
        }

        // Check if this beat is the first beat on a new system row (for incoming cross-system Tie / Slide / H-P stubs)
        const bool isSystemStartBeat = (curMl != nullptr && beatIdx == 0 && curM > 0
                                        && measureLayouts[static_cast<size_t>(curM - 1)].systemIndex != curMl->systemIndex);
        const Note* prevSystemNoteOnStr = nullptr;
        if (isSystemStartBeat) {
            int pm = curM - 1;
            while (pm >= 0 && track.measures[static_cast<size_t>(pm)].beats.empty())
                --pm;
            if (pm >= 0) {
                const auto& pBeat = track.measures[static_cast<size_t>(pm)].beats.back();
                if (!pBeat.isRest)
                    prevSystemNoteOnStr = pBeat.findNoteOnString(note.stringIndex);
            }
        }

        // Tie slur arc to next beat (same measure, across barlines, and across system line breaks)
        if (!note.isDead && nextNoteOnStr && nextNoteOnStr->isTied) {
            g.setColour(theme::sheetInk.withAlpha(0.82f));
            float arcY = ny + 6.5f * zoom;
            if (nextOnSameSystem && resolvedNextRect) {
                float tx1 = centerX + boxW * 0.25f;
                float tx2 = resolvedNextRect->x + resolvedNextRect->width * 0.5f - 6.5f * zoom;
                if (tx2 > tx1 + 3.0f) {
                    float midX = (tx1 + tx2) * 0.5f;
                    juce::Path tieArc;
                    tieArc.startNewSubPath(tx1, arcY);
                    tieArc.quadraticTo(midX, arcY + 7.0f * zoom, tx2, arcY);
                    g.strokePath(tieArc, juce::PathStrokeType(1.3f));
                }
            } else if (curMl) {
                float tx1 = centerX + boxW * 0.25f;
                float tx2 = curMl->bounds.getRight() + 4.5f * zoom;
                juce::Path tieArc;
                tieArc.startNewSubPath(tx1, arcY);
                tieArc.quadraticTo((tx1 + tx2) * 0.5f, arcY + 6.0f * zoom, tx2, arcY + 2.5f * zoom);
                g.strokePath(tieArc, juce::PathStrokeType(1.3f));
            }
        }
        if (isSystemStartBeat && note.isTied && !note.isDead) {
            g.setColour(theme::sheetInk.withAlpha(0.82f));
            float arcY = ny + 6.5f * zoom;
            float tx1 = bRect.x - 10.0f * zoom;
            float tx2 = centerX - boxW * 0.25f;
            juce::Path tieArc;
            tieArc.startNewSubPath(tx1, arcY + 2.5f * zoom);
            tieArc.quadraticTo((tx1 + tx2) * 0.5f, arcY + 6.0f * zoom, tx2, arcY);
            g.strokePath(tieArc, juce::PathStrokeType(1.3f));
        }

        // Slide line to next beat (works seamlessly across barlines & system line breaks!)
        if (note.slideType != SlideType::None) {
            g.setColour(juce::Colour(0xff2563eb));
            float sx1 = centerX + boxW * 0.5f + 1.0f;
            bool isOutOnly = (note.slideType == SlideType::SlideOutDown || note.slideType == SlideType::SlideOutUp);
            bool down = (note.slideType == SlideType::SlideOutDown);
            if (!isOutOnly && nextNoteOnStr)
                down = (nextNoteOnStr->fret < note.fret);

            float sx2 = centerX + 16.0f * zoom;
            if (!isOutOnly) {
                if (nextOnSameSystem && resolvedNextRect)
                    sx2 = resolvedNextRect->x + resolvedNextRect->width * 0.5f - 8.5f * zoom;
                else if (curMl && nextNoteOnStr)
                    sx2 = curMl->bounds.getRight() + 4.0f * zoom;
            }
            if (sx2 > sx1 + 2.0f)
                g.drawLine(sx1, down ? (ny - 3.5f) : (ny + 3.5f), sx2, down ? (ny + 3.5f) : (ny - 3.5f), 1.6f);
        }
        if (isSystemStartBeat && prevSystemNoteOnStr
            && (prevSystemNoteOnStr->slideType == SlideType::LegatoSlide || prevSystemNoteOnStr->slideType == SlideType::ShiftSlide)) {
            g.setColour(juce::Colour(0xff2563eb));
            bool down = (note.fret < prevSystemNoteOnStr->fret);
            float sx1 = bRect.x - 10.0f * zoom;
            float sx2 = centerX - boxW * 0.5f - 1.0f;
            if (sx2 > sx1 + 2.0f)
                g.drawLine(sx1, down ? (ny - 3.5f) : (ny + 3.5f), sx2, down ? (ny + 3.5f) : (ny - 3.5f), 1.6f);
        }

        // Hammer-on / Pull-off slur arc to next beat (works seamlessly across barlines & system line breaks!)
        if (note.isHammerOnPullOff && nextNoteOnStr && !nextNoteOnStr->isTied) {
            g.setColour(juce::Colour(0xff059669));
            if (nextOnSameSystem && resolvedNextRect) {
                float nx2 = resolvedNextRect->x + resolvedNextRect->width * 0.5f;
                float midX = (centerX + nx2) * 0.5f;
                juce::Path arc;
                arc.startNewSubPath(centerX, ny - 7.0f * zoom);
                arc.quadraticTo(midX, ny - 16.0f * zoom, nx2, ny - 7.0f * zoom);
                g.strokePath(arc, juce::PathStrokeType(1.3f));

                g.setFont(juce::Font(9.5f * zoom, juce::Font::bold));
                g.drawText(nextNoteOnStr->fret >= note.fret ? "H" : "P",
                           static_cast<int>(midX - 6), static_cast<int>(ny - 22 * zoom),
                           12, static_cast<int>(11 * zoom), juce::Justification::centred);
            } else if (curMl) {
                float nx2 = curMl->bounds.getRight() + 4.0f * zoom;
                float midX = (centerX + nx2) * 0.5f;
                juce::Path arc;
                arc.startNewSubPath(centerX, ny - 7.0f * zoom);
                arc.quadraticTo(midX, ny - 15.0f * zoom, nx2, ny - 10.5f * zoom);
                g.strokePath(arc, juce::PathStrokeType(1.3f));

                g.setFont(juce::Font(9.5f * zoom, juce::Font::bold));
                g.drawText(nextNoteOnStr->fret >= note.fret ? "H" : "P",
                           static_cast<int>(midX - 6), static_cast<int>(ny - 22 * zoom),
                           12, static_cast<int>(11 * zoom), juce::Justification::centred);
            }
        }
        if (isSystemStartBeat && prevSystemNoteOnStr && prevSystemNoteOnStr->isHammerOnPullOff && !note.isTied) {
            g.setColour(juce::Colour(0xff059669));
            float nx1 = bRect.x - 10.0f * zoom;
            float midX = (nx1 + centerX) * 0.5f;
            juce::Path arc;
            arc.startNewSubPath(nx1, ny - 10.5f * zoom);
            arc.quadraticTo(midX, ny - 15.0f * zoom, centerX, ny - 7.0f * zoom);
            g.strokePath(arc, juce::PathStrokeType(1.3f));
        }
    }

    // Beat-level Strum Arrows (Guitar Pro style: vertical brush arrow + Π / V pick symbol)
    if (!beat.isRest && !beat.notes.empty() && (beat.downstroke || beat.upstroke)) {
        int minStr = track.getStringCount() - 1;
        int maxStr = 0;
        for (const auto& n : beat.notes) {
            minStr = std::min(minStr, n.stringIndex);
            maxStr = std::max(maxStr, n.stringIndex);
        }
        float topY = tabTopY + static_cast<float>(minStr) * stringSpacing - 4.0f * zoom;
        float botY = tabTopY + static_cast<float>(maxStr) * stringSpacing + 4.0f * zoom;
        if (botY - topY < 14.0f * zoom) {
            topY -= 6.0f * zoom;
            botY += 6.0f * zoom;
        }

        float arrowX = centerX - 12.5f * zoom;
        auto col = beat.downstroke ? juce::Colour(0xff0d9488) : juce::Colour(0xffea580c);
        g.setColour(col);

        // Vertical wavy/straight strum shaft
        g.drawLine(arrowX, topY, arrowX, botY, 1.5f * zoom);

        // Arrowhead: Downstrum sweeps Low E (bottom) -> High e (top), Upstrum sweeps High e (top) -> Low E (bottom)
        juce::Path head;
        if (beat.downstroke) {
            head.addTriangle(arrowX, topY - 3.5f * zoom,
                             arrowX - 3.2f * zoom, topY + 2.5f * zoom,
                             arrowX + 3.2f * zoom, topY + 2.5f * zoom);
        } else {
            head.addTriangle(arrowX, botY + 3.5f * zoom,
                             arrowX - 3.2f * zoom, botY - 2.5f * zoom,
                             arrowX + 3.2f * zoom, botY - 2.5f * zoom);
        }
        g.fillPath(head);

        // Classic guitar pick symbol above the beat: Π (downstroke) / V (upstroke)
        float symY = tabTopY - 13.5f * zoom;
        if (beat.downstroke) {
            float sx = centerX - 4.0f * zoom;
            g.fillRect(sx, symY, 8.0f * zoom, 2.2f * zoom);
            g.drawLine(sx + 0.8f * zoom, symY, sx + 0.8f * zoom, symY + 6.5f * zoom, 1.4f * zoom);
            g.drawLine(sx + 7.2f * zoom, symY, sx + 7.2f * zoom, symY + 6.5f * zoom, 1.4f * zoom);
        } else {
            juce::Path vPath;
            vPath.startNewSubPath(centerX - 3.8f * zoom, symY);
            vPath.lineTo(centerX, symY + 6.5f * zoom);
            vPath.lineTo(centerX + 3.8f * zoom, symY);
            g.strokePath(vPath, juce::PathStrokeType(1.5f * zoom));
        }

        // Subtle note-value brush duration badge when custom (!= 1/32 default)
        if (beat.strumDuration != 32) {
            g.setColour(col.withAlpha(0.88f));
            g.setFont(juce::Font(8.0f * zoom, juce::Font::bold));
            g.drawText("1/" + juce::String(beat.strumDuration),
                       static_cast<int>(arrowX - 18.0f * zoom), static_cast<int>(symY - 1.0f * zoom),
                       static_cast<int>(22.0f * zoom), static_cast<int>(10.0f * zoom),
                       juce::Justification::centredRight);
        }
    }

    // Beat-level annotations above tab
    if (anyPalmMute) {
        g.setColour(juce::Colour(0xff7c3aed));
        g.setFont(juce::Font(9.5f * zoom, juce::Font::bold));
        g.drawText("P.M.", static_cast<int>(centerX - 14), static_cast<int>(tabTopY - 15 * zoom),
                   28, static_cast<int>(12 * zoom), juce::Justification::centred);
    }
    if (anyVibrato) {
        g.setColour(juce::Colour(0xffd97706));
        juce::Path vib;
        float vy = tabTopY - 6.0f * zoom;
        float vx = centerX - 10.0f * zoom;
        vib.startNewSubPath(vx, vy);
        for (int k = 0; k < 5; ++k) {
            vib.lineTo(vx + (k * 4.0f + 2.0f) * zoom, vy - 2.5f * zoom);
            vib.lineTo(vx + (k * 4.0f + 4.0f) * zoom, vy + 1.5f * zoom);
        }
        g.strokePath(vib, juce::PathStrokeType(1.3f));
    }
    if (anyLetRing) {
        g.setColour(juce::Colour(0xff0284c7));
        g.setFont(juce::Font(9.0f * zoom, juce::Font::italic));
        g.drawText("let ring", static_cast<int>(centerX - 18), static_cast<int>(tabTopY + tabHeight + 25 * zoom),
                   36, static_cast<int>(11 * zoom), juce::Justification::centred);
    }
}

void TabScoreComponent::drawRhythmStemsAndBeams(juce::Graphics& g, const Measure& meas, const MeasureLayout& ml,
                                                float tabBottomY) {
    float stemTop = tabBottomY + 6.0f * zoom;
    float stemBottom = tabBottomY + 24.0f * zoom;

    g.setColour(theme::sheetInk.withAlpha(0.85f));
    for (size_t i = 0; i < meas.beats.size() && i < ml.beats.size(); ++i) {
        const auto& beat = meas.beats[i];
        float cx = ml.beats[i].x + ml.beats[i].width * 0.5f;

        if (beat.isRest) {
            // Draw small rest indicator on stem area
            g.setFont(juce::Font(11.0f * zoom, juce::Font::bold));
            g.drawText("r", static_cast<int>(cx - 6), static_cast<int>(stemTop + 2), 12, static_cast<int>(14 * zoom), juce::Justification::centred);
            continue;
        }

        if (beat.duration == Duration::Whole)
            continue;

        float topY = (beat.duration == Duration::Half) ? (stemTop + 7.0f * zoom) : stemTop;
        g.drawLine(cx, topY, cx, stemBottom, 1.3f);

        if (beat.isDotted)
            g.fillEllipse(cx + 3.5f * zoom, stemBottom - 4.0f * zoom, 3.0f * zoom, 3.0f * zoom);

        if (beat.tupletNumerator > 1) {
            g.setFont(juce::Font(9.5f * zoom, juce::Font::bold));
            g.drawText(juce::String(beat.tupletNumerator), static_cast<int>(cx - 6), static_cast<int>(stemBottom + 1),
                       12, static_cast<int>(11 * zoom), juce::Justification::centred);
        }

        // Beam consecutive 8th/16th/32nd beats
        int beamCount = 0;
        if (beat.duration == Duration::Eighth) beamCount = 1;
        else if (beat.duration == Duration::Sixteenth) beamCount = 2;
        else if (beat.duration == Duration::ThirtySecond) beamCount = 3;

        if (beamCount > 0) {
            bool hasNextBeam = (i + 1 < meas.beats.size() && !meas.beats[i + 1].isRest
                && static_cast<int>(meas.beats[i + 1].duration) >= 8);
            bool hasPrevBeam = (i > 0 && !meas.beats[i - 1].isRest
                && static_cast<int>(meas.beats[i - 1].duration) >= 8);

            if (hasNextBeam) {
                float nextCx = ml.beats[i + 1].x + ml.beats[i + 1].width * 0.5f;
                int nextCount = (meas.beats[i + 1].duration == Duration::Eighth) ? 1
                    : (meas.beats[i + 1].duration == Duration::Sixteenth ? 2 : 3);
                int shared = std::min(beamCount, nextCount);
                for (int b = 0; b < shared; ++b) {
                    float by = stemBottom - b * 3.8f * zoom;
                    g.drawLine(cx, by, nextCx, by, 2.3f * zoom);
                }
                for (int b = shared; b < beamCount; ++b) {
                    float by = stemBottom - b * 3.8f * zoom;
                    g.drawLine(cx, by, cx + 8.0f * zoom, by, 2.2f * zoom);
                }
            } else if (!hasPrevBeam) {
                // Single flag
                for (int b = 0; b < beamCount; ++b) {
                    float by = stemBottom - b * 3.8f * zoom;
                    g.drawLine(cx, by, cx + 8.0f * zoom, by - 2.5f * zoom, 1.8f * zoom);
                }
            } else {
                // Secondary beam stub if shorter than previous
                int prevCount = (meas.beats[i - 1].duration == Duration::Eighth) ? 1
                    : (meas.beats[i - 1].duration == Duration::Sixteenth ? 2 : 3);
                for (int b = prevCount; b < beamCount; ++b) {
                    float by = stemBottom - b * 3.8f * zoom;
                    g.drawLine(cx - 8.0f * zoom, by, cx, by, 2.2f * zoom);
                }
            }
        }
    }
}

void TabScoreComponent::drawSystem(juce::Graphics& g, const SystemRow& sys, const Track& track, float px, float pw) {
    float innerLeft = px + 26.0f;
    float stringSp = 15.5f * zoom;
    int numStrings = std::max(1, track.getStringCount());
    float tabH = stringSp * static_cast<float>(numStrings - 1);
    float notationSp = 9.0f * zoom;
    float notationH = notationSp * 4.0f;

    // System end X from last measure in this system
    float sysEndX = innerLeft + 100.0f;
    if (sys.endMeasure - 1 < static_cast<int>(measureLayouts.size()))
        sysEndX = measureLayouts[static_cast<size_t>(sys.endMeasure - 1)].bounds.getRight();

    // Left system brace connecting Notation & Tab
    g.setColour(theme::sheetInk);
    float braceTop = showStandardNotation ? sys.notationTopY : sys.tabTopY;
    float braceBottom = sys.tabTopY + tabH;
    g.drawLine(innerLeft, braceTop, innerLeft, braceBottom, 2.2f);

    // Draw 5 Standard Notation staff lines
    if (showStandardNotation) {
        g.setColour(theme::sheetStaffLine);
        for (int l = 0; l < 5; ++l) {
            float ly = sys.notationTopY + l * notationSp;
            g.drawLine(innerLeft, ly, sysEndX, ly, 1.0f);
        }

        // Clef badge
        g.setColour(theme::sheetInk);
        g.setFont(juce::Font(16.0f * zoom, juce::Font::bold));
        juce::String clefTxt = (track.clef == ClefType::Bass) ? "F:" : (track.clef == ClefType::Percussion ? "||" : "G");
        g.drawText(clefTxt, static_cast<int>(innerLeft + 5), static_cast<int>(sys.notationTopY + 2),
                   static_cast<int>(24 * zoom), static_cast<int>(notationH), juce::Justification::centred);
        if (track.clef == ClefType::TrebleGuitar) {
            g.setFont(juce::Font(8.5f * zoom, juce::Font::bold));
            g.drawText("8", static_cast<int>(innerLeft + 11), static_cast<int>(sys.notationTopY + notationH - 1),
                       12, 10, juce::Justification::centred);
        }
    }

    // Draw Tablature string lines
    g.setColour(theme::sheetStaffLine);
    for (int s = 0; s < numStrings; ++s) {
        float sy = sys.tabTopY + s * stringSp;
        g.drawLine(innerLeft, sy, sysEndX, sy, 1.0f);
    }

    // Vertical "T A B" clef (or compact drum lane labels when percussion)
    if (track.isPercussion) {
        g.setFont(juce::Font(8.5f * zoom, juce::Font::bold));
        for (int s = 0; s < numStrings; ++s) {
            float sy = sys.tabTopY + s * stringSp;
            g.setColour(theme::sheetInk.withAlpha(0.72f));
            g.drawText(getDrumLaneLabel(s), static_cast<int>(innerLeft + 3), static_cast<int>(sy - 6.0f * zoom),
                       static_cast<int>(26 * zoom), static_cast<int>(12 * zoom), juce::Justification::centred);
        }
    } else if (track.isOud) {
        g.setColour(juce::Colour(0xff92400e));
        g.setFont(juce::Font(12.0f * zoom, juce::Font::bold));
        const char* oudLetters[3] = { "O", "U", "D" };
        for (int i = 0; i < 3; ++i) {
            float ly = sys.tabTopY + (tabH * (0.15f + 0.35f * i)) - 7.0f * zoom;
            g.drawText(oudLetters[i], static_cast<int>(innerLeft + 7), static_cast<int>(ly),
                       static_cast<int>(18 * zoom), static_cast<int>(15 * zoom), juce::Justification::centred);
        }
    } else {
        g.setColour(theme::sheetInk);
        g.setFont(juce::Font(13.0f * zoom, juce::Font::bold));
        const char* tabLetters[3] = { "T", "A", "B" };
        for (int i = 0; i < 3; ++i) {
            float ly = sys.tabTopY + (tabH * (0.15f + 0.35f * i)) - 7.0f * zoom;
            g.drawText(tabLetters[i], static_cast<int>(innerLeft + 7), static_cast<int>(ly),
                       static_cast<int>(18 * zoom), static_cast<int>(15 * zoom), juce::Justification::centred);
        }
    }

    // Draw each measure in system
    for (int m = sys.startMeasure; m < sys.endMeasure && m < static_cast<int>(measureLayouts.size()); ++m) {
        const auto& ml = measureLayouts[static_cast<size_t>(m)];
        const auto& meas = track.measures[static_cast<size_t>(m)];

        // Loop range highlight
        if (loopEnabled && m >= loopStartM && m <= loopEndM) {
            g.setColour(theme::accentBlue.withAlpha(0.08f));
            g.fillRect(ml.bounds.getX(), braceTop - 8.0f, ml.bounds.getWidth(), (braceBottom - braceTop) + 16.0f);
            g.setColour(theme::accentBlue.withAlpha(0.7f));
            g.fillRect(ml.bounds.getX(), braceTop - 8.0f, ml.bounds.getWidth(), 3.0f);
        }

        // Measure number
        g.setColour(juce::Colour(0xffdc2626));
        g.setFont(juce::Font(10.0f * zoom, juce::Font::bold));
        g.drawText(juce::String(m + 1), static_cast<int>(ml.bounds.getX() + 3),
                   static_cast<int>(braceTop - 16 * zoom), static_cast<int>(18 * zoom), static_cast<int>(13 * zoom), juce::Justification::left);

        // Clickable Time Signature selector badge at the start of EVERY measure
        bool timeSigChanged = (m == 0) ||
            (meas.timeSigNumerator != track.measures[static_cast<size_t>(m - 1)].timeSigNumerator ||
             meas.timeSigDenominator != track.measures[static_cast<size_t>(m - 1)].timeSigDenominator);
        {
            auto badge = ml.timeSigBadgeRect;
            g.setColour(timeSigChanged ? theme::accentBlue.withAlpha(0.16f) : theme::sheetStaffLine.withAlpha(0.14f));
            g.fillRoundedRectangle(badge, 3.0f);
            g.setColour(timeSigChanged ? theme::accentBlue.withAlpha(0.75f) : theme::sheetStaffLine.withAlpha(0.45f));
            g.drawRoundedRectangle(badge, 3.0f, 0.9f);
            g.setColour(timeSigChanged ? juce::Colour(0xff1d4ed8) : theme::sheetInk.withAlpha(0.68f));
            g.setFont(juce::Font(9.2f * zoom, juce::Font::bold));
            g.drawText(juce::String(meas.timeSigNumerator) + "/" + juce::String(meas.timeSigDenominator),
                       badge.toNearestInt(), juce::Justification::centred);
        }

        // Measure completeness indicator (if measure differs from exact time-sig capacity)
        double usedQ = meas.getUsedQuarters();
        double capQ = meas.getCapacityInQuarters();
        if (std::abs(usedQ - capQ) > 0.02) {
            g.setColour(usedQ > capQ ? theme::accentRed : theme::accentAmber.darker(0.25f));
            g.setFont(juce::Font(8.8f * zoom, juce::Font::bold));
            g.drawText(juce::String(usedQ, 2) + "/" + juce::String(capQ, 2),
                       static_cast<int>(ml.timeSigBadgeRect.getRight() + 4.0f),
                       static_cast<int>(braceTop - 17.0f * zoom), static_cast<int>(54 * zoom), static_cast<int>(13 * zoom),
                       juce::Justification::left);
        }

        // Section marker
        if (meas.markerText.isNotEmpty()) {
            g.setColour(juce::Colour(0xff0f766e));
            g.setFont(juce::Font(10.5f * zoom, juce::Font::bold));
            g.drawText(meas.markerText, static_cast<int>(ml.timeSigBadgeRect.getRight() + 8.0f * zoom),
                       static_cast<int>(braceTop - 18 * zoom), 140, static_cast<int>(14 * zoom), juce::Justification::left);
        }

        // Large printed time signature on first measure or change
        if (timeSigChanged) {
            g.setColour(theme::sheetInk);
            g.setFont(juce::Font(15.0f * zoom, juce::Font::bold));
            float tsX = ml.bounds.getX() + 4.0f;
            if (showStandardNotation) {
                g.drawText(juce::String(meas.timeSigNumerator), static_cast<int>(tsX), static_cast<int>(sys.notationTopY),
                           18, static_cast<int>(notationH * 0.5f), juce::Justification::centred);
                g.drawText(juce::String(meas.timeSigDenominator), static_cast<int>(tsX), static_cast<int>(sys.notationTopY + notationH * 0.5f),
                           18, static_cast<int>(notationH * 0.5f), juce::Justification::centred);
            }
            g.drawText(juce::String(meas.timeSigNumerator), static_cast<int>(tsX), static_cast<int>(sys.tabTopY + tabH * 0.1f),
                       18, static_cast<int>(tabH * 0.4f), juce::Justification::centred);
            g.drawText(juce::String(meas.timeSigDenominator), static_cast<int>(tsX), static_cast<int>(sys.tabTopY + tabH * 0.5f),
                       18, static_cast<int>(tabH * 0.4f), juce::Justification::centred);
        }

        // Right barline
        g.setColour(theme::sheetInk);
        float rx = ml.bounds.getRight();
        bool isLast = (m == static_cast<int>(track.measures.size()) - 1);
        g.drawLine(rx, braceTop, rx, braceBottom, isLast ? 3.0f : 1.3f);
        if (isLast)
            g.drawLine(rx - 5.0f, braceTop, rx - 5.0f, braceBottom, 1.2f);

        // Draw beats
        for (size_t bi = 0; bi < meas.beats.size() && bi < ml.beats.size(); ++bi) {
            const auto& br = ml.beats[bi];
            const BeatRect* nextBr = (bi + 1 < ml.beats.size()) ? &ml.beats[bi + 1] : nullptr;
            float cx = br.x + br.width * 0.5f;

            // Selection highlight (Guitar Pro blue wash across notation + tab)
            if (isBeatSelected(m, static_cast<int>(bi))) {
                g.setColour(theme::accentBlue.withAlpha(0.22f));
                g.fillRect(br.x, braceTop - 3.0f, br.width, (braceBottom - braceTop) + 6.0f);
                g.setColour(theme::accentBlue.withAlpha(0.55f));
                g.drawLine(br.x, braceTop - 3.0f, br.x + br.width, braceTop - 3.0f, 1.5f);
            }

            // Active Playhead highlight
            if (playheadActive && m == playheadMeasure && static_cast<int>(bi) == playheadBeat) {
                g.setColour(theme::accentRed.withAlpha(0.14f));
                g.fillRoundedRectangle(br.x + 1.0f, braceTop - 4.0f, br.width - 2.0f, (braceBottom - braceTop) + 8.0f, 3.0f);
                g.setColour(theme::accentRed);
                g.drawLine(cx, braceTop - 6.0f, cx, braceBottom + 20.0f * zoom, 2.0f);
            }

            // Active Edit Cursor (Guitar Pro 8 warm cream-amber box)
            if (m == cursor.measureIndex && static_cast<int>(bi) == cursor.beatIndex) {
                g.setColour(theme::accentBlue.withAlpha(0.08f));
                g.fillRect(br.x + 1.0f, sys.tabTopY - 6.0f, br.width - 2.0f, tabH + 12.0f);

                float cy = sys.tabTopY + static_cast<float>(cursor.stringIndex) * stringSp;
                auto curBox = juce::Rectangle<float>(cx - 10.5f * zoom, cy - 7.5f * zoom, 21.0f * zoom, 15.0f * zoom);
                g.setColour(theme::cursorFill.withAlpha(0.88f));
                g.fillRoundedRectangle(curBox, 3.0f);
                g.setColour(theme::cursorBorder);
                g.drawRoundedRectangle(curBox, 3.0f, 1.6f);
            }

            if (showStandardNotation)
                drawStandardNotationNote(g, track, meas.beats[bi], m, static_cast<int>(bi), cx, sys.notationTopY, notationSp);

            drawTabBeat(g, track, meas, static_cast<int>(bi), br, nextBr, sys.tabTopY, stringSp, tabH);
        }

        drawRhythmStemsAndBeams(g, meas, ml, sys.tabTopY + tabH);
    }

    (void)pw;
}

void TabScoreComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::canvasBackdrop);

    // Paper sheet with soft studio drop shadow
    auto pageRect = juce::Rectangle<float>(pageLeft, 12.0f, pageWidth, std::max(totalContentHeight, static_cast<float>(getHeight()) - 24.0f));
    g.setColour(juce::Colours::black.withAlpha(0.28f));
    g.fillRoundedRectangle(pageRect.translated(2.0f, 3.0f), 4.0f);
    g.setColour(theme::sheetPaper);
    g.fillRoundedRectangle(pageRect, 4.0f);

    drawHeader(g, pageLeft, pageWidth);

    const auto* tr = getActiveTrack();
    if (!tr) return;

    for (const auto& sys : systems)
        drawSystem(g, sys, *tr, pageLeft, pageWidth);
}

bool TabScoreComponent::hitTestPoint(float mx, float my, int& outMeasure, int& outBeat, int& outString) const {
    const auto* tr = getActiveTrack();
    if (!tr) return false;
    float stringSp = 15.5f * zoom;

    for (const auto& ml : measureLayouts) {
        if (ml.bounds.contains(mx, my)) {
            outMeasure = ml.measureIndex;
            int bestBeat = 0;
            float bestDist = 1e9f;
            for (const auto& br : ml.beats) {
                float cx = br.x + br.width * 0.5f;
                float d = std::abs(mx - cx);
                if (d < bestDist) {
                    bestDist = d;
                    bestBeat = br.beatIndex;
                }
            }
            outBeat = bestBeat;
            int sIdx = static_cast<int>(std::round((my - ml.tabTopY) / stringSp));
            outString = std::clamp(sIdx, 0, tr->getStringCount() - 1);
            return true;
        }
    }
    return false;
}

void TabScoreComponent::getNormalizedSelection(BeatAddress& outStart, BeatAddress& outEnd) const {
    if (!selectionActive) {
        outStart = { cursor.measureIndex, cursor.beatIndex };
        outEnd = outStart;
        return;
    }
    if (selectionAnchor <= selectionEnd) {
        outStart = selectionAnchor;
        outEnd = selectionEnd;
    } else {
        outStart = selectionEnd;
        outEnd = selectionAnchor;
    }
}

bool TabScoreComponent::isBeatSelected(int measureIdx, int beatIdx) const {
    if (!selectionActive) return false;
    BeatAddress s, e;
    getNormalizedSelection(s, e);
    BeatAddress cur { measureIdx, beatIdx };
    return (s <= cur) && (cur <= e);
}

int TabScoreComponent::getSelectedBeatCount() const {
    const auto* tr = getActiveTrack();
    if (!tr || !selectionActive) return 0;
    BeatAddress s, e;
    getNormalizedSelection(s, e);
    int count = 0;
    for (int m = s.measureIndex; m <= e.measureIndex && m < static_cast<int>(tr->measures.size()); ++m) {
        const auto& meas = tr->measures[static_cast<size_t>(m)];
        int b0 = (m == s.measureIndex) ? s.beatIndex : 0;
        int b1 = (m == e.measureIndex) ? e.beatIndex : static_cast<int>(meas.beats.size()) - 1;
        count += std::max(0, b1 - b0 + 1);
    }
    return count;
}

void TabScoreComponent::getSelectedMeasureRange(int& outStartMeasure, int& outEndMeasure) const {
    BeatAddress s, e;
    getNormalizedSelection(s, e);
    outStartMeasure = s.measureIndex;
    outEndMeasure = e.measureIndex;
}

void TabScoreComponent::forEachSelectedBeat(const std::function<void(Measure&, Beat&, int, int)>& fn) {
    auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;
    BeatAddress s, e;
    getNormalizedSelection(s, e);
    for (int m = s.measureIndex; m <= e.measureIndex && m < static_cast<int>(tr->measures.size()); ++m) {
        auto& meas = tr->measures[static_cast<size_t>(m)];
        int b0 = (m == s.measureIndex) ? s.beatIndex : 0;
        int b1 = (m == e.measureIndex) ? e.beatIndex : static_cast<int>(meas.beats.size()) - 1;
        b0 = std::clamp(b0, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
        b1 = std::clamp(b1, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
        for (int b = b0; b <= b1; ++b)
            fn(meas, meas.beats[static_cast<size_t>(b)], m, b);
    }
}

void TabScoreComponent::selectAll() {
    const auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;
    int lastM = static_cast<int>(tr->measures.size()) - 1;
    int lastB = std::max(0, static_cast<int>(tr->measures[static_cast<size_t>(lastM)].beats.size()) - 1);
    selectionActive = true;
    selectionAnchor = { 0, 0 };
    selectionEnd = { lastM, lastB };
    repaint();
    if (onStatusHint)
        onStatusHint(i18n::tr("Selected all (", "Tümü seçildi (") + juce::String(getSelectedBeatCount())
            + i18n::tr(" beats) - Ctrl+C Copy, Ctrl+X Cut, Del Clear", " vuruş) - Ctrl+C Kopyala, Ctrl+X Kes, Del Sil"));
}

void TabScoreComponent::selectCurrentMeasure() {
    const auto* tr = getActiveTrack();
    if (!tr || cursor.measureIndex < 0 || cursor.measureIndex >= static_cast<int>(tr->measures.size()))
        return;
    const auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];
    int lastB = std::max(0, static_cast<int>(meas.beats.size()) - 1);
    selectionActive = true;
    selectionAnchor = { cursor.measureIndex, 0 };
    selectionEnd = { cursor.measureIndex, lastB };
    cursor.beatIndex = 0;
    repaint();
    if (onCursorMoved) onCursorMoved(cursor);
    if (onStatusHint)
        onStatusHint(i18n::tr("Measure ", "Ölçü ") + juce::String(cursor.measureIndex + 1)
            + i18n::tr(" selected - Ctrl+C Copy, Ctrl+X Cut, Ctrl+Shift+X Delete Measure",
                       " seçildi - Ctrl+C Kopyala, Ctrl+X Kes, Ctrl+Shift+X Ölçüyü Sil"));
}

void TabScoreComponent::clearSelection() {
    if (selectionActive) {
        selectionActive = false;
        repaint();
    }
}

void TabScoreComponent::copySelection() {
    const auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;

    clipboardAllTracks = false;
    allTracksClipboard.clear();
    clipboardSlices.clear();
    BeatAddress s, e;
    getNormalizedSelection(s, e);

    int totalBeats = 0;
    int fullMeasureCount = 0;
    for (int m = s.measureIndex; m <= e.measureIndex && m < static_cast<int>(tr->measures.size()); ++m) {
        const auto& meas = tr->measures[static_cast<size_t>(m)];
        if (meas.beats.empty()) continue;

        int lastIdx = static_cast<int>(meas.beats.size()) - 1;
        int b0 = (m == s.measureIndex) ? std::clamp(s.beatIndex, 0, lastIdx) : 0;
        int b1 = (m == e.measureIndex) ? std::clamp(e.beatIndex, 0, lastIdx) : lastIdx;

        ClipboardSlice slice;
        slice.sourceTimeSigNum = meas.timeSigNumerator;
        slice.sourceTimeSigDen = meas.timeSigDenominator;
        // Treat as full measure if all beats of the measure are selected (and selection was active or measure has 1 beat)
        slice.isFullMeasure = (b0 == 0 && b1 == lastIdx) && (selectionActive || meas.beats.size() == 1);
        for (int b = b0; b <= b1; ++b) {
            slice.beats.push_back(meas.beats[static_cast<size_t>(b)]);
            totalBeats++;
        }
        if (slice.isFullMeasure) fullMeasureCount++;
        clipboardSlices.push_back(std::move(slice));
    }

    if (onStatusHint) {
        if (fullMeasureCount > 0 && fullMeasureCount == static_cast<int>(clipboardSlices.size()))
            onStatusHint(i18n::tr("Copied: ", "Kopyalandı: ") + juce::String(fullMeasureCount)
                + i18n::tr(" full measure(s) (", " tam ölçü (") + juce::String(totalBeats)
                + i18n::tr(" beats) - Ctrl+V to paste", " vuruş) - Yapıştırmak için Ctrl+V"));
        else
            onStatusHint(i18n::tr("Copied: ", "Kopyalandı: ") + juce::String(totalBeats)
                + i18n::tr(" beat(s) - Ctrl+V to paste", " vuruş - Yapıştırmak için Ctrl+V"));
    }
}

void TabScoreComponent::copySelectionAllTracks() {
    if (!song || song->tracks.empty()) return;

    clipboardSlices.clear();
    allTracksClipboard.clear();
    clipboardAllTracks = false;

    BeatAddress s, e;
    getNormalizedSelection(s, e);
    int maxM = std::max(0, song->getMeasureCount() - 1);
    int mStart = std::clamp(s.measureIndex, 0, maxM);
    int mEnd   = std::clamp(e.measureIndex, mStart, maxM);
    int measureCount = mEnd - mStart + 1;

    for (size_t tIdx = 0; tIdx < song->tracks.size(); ++tIdx) {
        const auto& tr = song->tracks[tIdx];
        TrackClipboardBundle bundle;
        bundle.sourceTrackId = tr.id;
        bundle.sourceTrackIndex = static_cast<int>(tIdx);

        for (int m = mStart; m <= mEnd; ++m) {
            ClipboardSlice slice;
            slice.isFullMeasure = true;
            if (m < static_cast<int>(tr.measures.size())) {
                const auto& meas = tr.measures[static_cast<size_t>(m)];
                slice.sourceTimeSigNum = meas.timeSigNumerator;
                slice.sourceTimeSigDen = meas.timeSigDenominator;
                slice.beats = meas.beats;
            }
            if (slice.beats.empty()) {
                Beat rest;
                rest.duration = Duration::Quarter;
                rest.isRest = true;
                for (int k = 0; k < slice.sourceTimeSigNum; ++k)
                    slice.beats.push_back(rest);
            }
            bundle.slices.push_back(std::move(slice));
        }
        allTracksClipboard.push_back(std::move(bundle));
    }

    clipboardAllTracks = !allTracksClipboard.empty();

    if (onStatusHint && clipboardAllTracks) {
        onStatusHint(i18n::tr("Copied ALL tracks: ", "TÜM kanallar kopyalandı: ")
            + juce::String(static_cast<int>(song->tracks.size())) + i18n::tr(" track(s), ", " kanal, ")
            + juce::String(measureCount) + i18n::tr(" measure(s) - Ctrl+V to paste to all tracks",
                                                    " ölçü - Tüm kanallara yapıştırmak için Ctrl+V"));
    }
}

void TabScoreComponent::cutSelection() {
    auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;

    copySelection();
    if (clipboardSlices.empty()) return;

    BeatAddress s, e;
    getNormalizedSelection(s, e);

    int totalCutBeats = 0;
    for (int m = s.measureIndex; m <= e.measureIndex && m < static_cast<int>(tr->measures.size()); ++m) {
        auto& meas = tr->measures[static_cast<size_t>(m)];
        if (meas.beats.empty()) continue;
        int lastIdx = static_cast<int>(meas.beats.size()) - 1;
        int b0 = (m == s.measureIndex) ? std::clamp(s.beatIndex, 0, lastIdx) : 0;
        int b1 = (m == e.measureIndex) ? std::clamp(e.beatIndex, 0, lastIdx) : lastIdx;
        totalCutBeats += (b1 - b0 + 1);

        if (b0 == 0 && b1 == lastIdx && (selectionActive || meas.beats.size() == 1)) {
            // Full measure cut -> collapse cleanly to standard empty measure rests
            meas.beats.clear();
            meas.normalizeToCapacity();
        } else {
            for (int b = b0; b <= b1; ++b) {
                auto& beat = meas.beats[static_cast<size_t>(b)];
                beat.notes.clear();
                beat.isRest = true;
                beat.downstroke = false;
                beat.upstroke = false;
                beat.chordName.clear();
                beat.chordDiagramFrets.clear();
            }
        }
    }

    selectionActive = false;
    clampCursor();
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (onStatusHint)
        onStatusHint(i18n::tr("Cut: ", "Kesildi: ") + juce::String(totalCutBeats)
            + i18n::tr(" beat(s) - Ctrl+V to paste", " vuruş - Yapıştırmak için Ctrl+V"));
    refreshLayout();
}

namespace {

constexpr double kCapEps = 1e-4;

bool isPureRestBeat(const Beat& b) {
    return b.isRest && b.notes.empty();
}

std::vector<Beat> makeRestsForQuarters(double quarters, bool preferTripletIfExact = false) {
    std::vector<Beat> out;
    if (quarters <= kCapEps) return out;

    struct Cand { Duration dur; int tNum; int tDen; double len; };
    static const Cand kStd[] = {
        { Duration::Whole,        1, 1, 4.0   },
        { Duration::Half,         1, 1, 2.0   },
        { Duration::Quarter,      1, 1, 1.0   },
        { Duration::Eighth,       1, 1, 0.5   },
        { Duration::Sixteenth,    1, 1, 0.25  },
        { Duration::ThirtySecond, 1, 1, 0.125 }
    };
    static const Cand kTrip[] = {
        { Duration::Whole,        3, 2, 8.0 / 3.0  },
        { Duration::Half,         3, 2, 4.0 / 3.0  },
        { Duration::Quarter,      3, 2, 2.0 / 3.0  },
        { Duration::Eighth,       3, 2, 1.0 / 3.0  },
        { Duration::Sixteenth,    3, 2, 1.0 / 6.0  },
        { Duration::ThirtySecond, 3, 2, 1.0 / 12.0 }
    };

    auto isMultipleOf32nd = [](double q) {
        double m = std::round(q / 0.125) * 0.125;
        return std::abs(q - m) < 1e-3;
    };

    double rem = quarters;
    int guard = 0;
    bool useTriplet = preferTripletIfExact || !isMultipleOf32nd(rem);

    while (rem >= (1.0 / 12.0) - kCapEps && guard++ < 64) {
        bool matched = false;
        if (useTriplet) {
            // Try exact triplet single-beat match first
            for (const auto& c : kTrip) {
                if (std::abs(rem - c.len) < 1e-3) {
                    Beat r;
                    r.duration = c.dur;
                    r.tupletNumerator = c.tNum;
                    r.tupletDenominator = c.tDen;
                    r.isRest = true;
                    out.push_back(r);
                    rem = 0.0;
                    matched = true;
                    break;
                }
            }
            if (matched) break;
        }

        // Standard durations first when remaining is standard-aligned or larger than triplet unit
        for (const auto& c : kStd) {
            if (c.len <= rem + kCapEps) {
                if (!useTriplet || isMultipleOf32nd(rem - c.len) || (rem - c.len) >= (1.0 / 12.0) - kCapEps) {
                    Beat r;
                    r.duration = c.dur;
                    r.isRest = true;
                    out.push_back(r);
                    rem -= c.len;
                    matched = true;
                    break;
                }
            }
        }
        if (matched) continue;

        if (useTriplet) {
            for (const auto& c : kTrip) {
                if (c.len <= rem + kCapEps) {
                    Beat r;
                    r.duration = c.dur;
                    r.tupletNumerator = c.tNum;
                    r.tupletDenominator = c.tDen;
                    r.isRest = true;
                    out.push_back(r);
                    rem -= c.len;
                    matched = true;
                    break;
                }
            }
        }
        if (!matched) break;
    }
    return out;
}

Duration largestStandardDurationFitting(double maxQuarters) {
    static const Duration order[] = {
        Duration::Whole, Duration::Half, Duration::Quarter,
        Duration::Eighth, Duration::Sixteenth, Duration::ThirtySecond
    };
    for (auto d : order) {
        if (4.0 / static_cast<double>(d) <= maxQuarters + kCapEps)
            return d;
    }
    return Duration::ThirtySecond;
}

// Atomically replaces meas.beats[beatIdx] with replacementBeat while strictly enforcing
// meas.getUsedQuarters() <= meas.getCapacityInQuarters() (never overflowing).
bool tryReplaceBeatInMeasure(Measure& meas, int beatIdx, const Beat& replacement, juce::String& rejectReason) {
    if (beatIdx < 0 || beatIdx >= static_cast<int>(meas.beats.size()))
        return false;

    const double cap = meas.getCapacityInQuarters();
    const double oldLen = meas.beats[static_cast<size_t>(beatIdx)].getQuarterLength();
    const double newLen = replacement.getQuarterLength();

    if (newLen > cap + kCapEps) {
        rejectReason = i18n::tr("Measure limit (", "Ölçü sınırı (") + juce::String(meas.timeSigNumerator) + "/" +
                       juce::String(meas.timeSigDenominator) + i18n::tr("): This note duration exceeds the measure.", "): Bu nota süresi tek başına ölçüyü aşıyor.");
        return false;
    }

    std::vector<Beat> trial = meas.beats;
    double usedBefore = 0.0;
    for (const auto& b : trial) usedBefore += b.getQuarterLength();

    const double delta = newLen - oldLen;
    trial[static_cast<size_t>(beatIdx)] = replacement;

    if (delta <= kCapEps) {
        // Shortened or same duration:
        // Never insert an unwanted rest between two notes! Keep subsequent notes adjacent
        // and consolidate all freed time cleanly into the trailing rests at the end of the measure.
        while (static_cast<int>(trial.size()) - 1 > beatIdx && isPureRestBeat(trial.back()))
            trial.pop_back();

        double usedNonTail = 0.0;
        for (const auto& b : trial)
            usedNonTail += b.getQuarterLength();

        double totalTailQ = cap - usedNonTail;
        if (totalTailQ >= (1.0 / 12.0) - kCapEps) {
            auto rests = makeRestsForQuarters(totalTailQ, replacement.tupletNumerator == 3);
            // Put smaller completing rest first (e.g. 1/8 before 1/4, 1/2) so beats complete naturally
            std::reverse(rests.begin(), rests.end());
            trial.insert(trial.end(), rests.begin(), rests.end());
        }
        meas.beats = std::move(trial);
        return true;
    }

    // Lengthened: check if it already fits in remaining capacity
    double overflow = (usedBefore + delta) - cap;
    if (overflow <= kCapEps) {
        meas.beats = std::move(trial);
        return true;
    }

    // Need to reclaim `overflow` quarters from pure rests:
    // 1) First consume consecutive pure rests immediately following beatIdx (preserves later note positions)
    double reclaimed = 0.0;
    int consumeEnd = beatIdx + 1;
    while (consumeEnd < static_cast<int>(trial.size()) &&
           reclaimed < overflow - kCapEps &&
           isPureRestBeat(trial[static_cast<size_t>(consumeEnd)])) {
        reclaimed += trial[static_cast<size_t>(consumeEnd)].getQuarterLength();
        consumeEnd++;
    }

    if (consumeEnd > beatIdx + 1) {
        trial.erase(trial.begin() + beatIdx + 1, trial.begin() + consumeEnd);
        if (reclaimed >= overflow - kCapEps) {
            double leftover = reclaimed - overflow;
            if (leftover >= (1.0 / 12.0) - kCapEps) {
                auto rests = makeRestsForQuarters(leftover, replacement.tupletNumerator == 3);
                trial.insert(trial.begin() + beatIdx + 1, rests.begin(), rests.end());
            }
            meas.beats = std::move(trial);
            return true;
        }
    }

    // 2) If still short, reclaim from trailing pure rests at the end of the measure (index > beatIdx)
    double stillNeeded = overflow - reclaimed;
    double tailReclaimed = 0.0;
    while (static_cast<int>(trial.size()) - 1 > beatIdx &&
           tailReclaimed < stillNeeded - kCapEps &&
           isPureRestBeat(trial.back())) {
        tailReclaimed += trial.back().getQuarterLength();
        trial.pop_back();
    }

    if (tailReclaimed >= stillNeeded - kCapEps) {
        double leftover = tailReclaimed - stillNeeded;
        if (leftover >= (1.0 / 12.0) - kCapEps) {
            auto rests = makeRestsForQuarters(leftover, replacement.tupletNumerator == 3);
            trial.insert(trial.end(), rests.begin(), rests.end());
        }
        meas.beats = std::move(trial);
        return true;
    }

    rejectReason = i18n::tr("Measure full (", "Ölçü dolu (") + juce::String(meas.timeSigNumerator) + "/" +
                   juce::String(meas.timeSigDenominator) + i18n::tr("): Longer note does not fit in this measure.", "): Daha uzun nota bu ölçüye sığmıyor.");
    return false;
}

// Overwrites beats starting at `startBeatIdx` inside `meas` with `incomingBeats`,
// strictly bounded to `meas.getCapacityInQuarters()`. NEVER spills over into another measure!
int overwriteSpanInMeasure(Measure& meas, int startBeatIdx, const std::vector<Beat>& incomingBeats,
                           int& outLastPlacedBeatIdx, bool& outClippedByBoundary) {
    outClippedByBoundary = false;
    if (meas.beats.empty())
        meas.normalizeToCapacity();

    startBeatIdx = std::clamp(startBeatIdx, 0, static_cast<int>(meas.beats.size()) - 1);
    const double cap = meas.getCapacityInQuarters();

    double prefixQ = 0.0;
    for (int i = 0; i < startBeatIdx; ++i)
        prefixQ += meas.beats[static_cast<size_t>(i)].getQuarterLength();

    const double availableQ = std::max(0.0, cap - prefixQ);

    std::vector<Beat> accepted;
    double pastedQ = 0.0;
    for (const auto& b : incomingBeats) {
        double bl = b.getQuarterLength();
        if (pastedQ + bl <= availableQ + kCapEps) {
            accepted.push_back(b);
            pastedQ += bl;
        } else {
            outClippedByBoundary = true;
            break;
        }
    }

    if (accepted.empty()) {
        if (startBeatIdx == 0 && !incomingBeats.empty() && availableQ >= 0.125 - kCapEps) {
            Beat clamped = incomingBeats.front();
            clamped.isDotted = false;
            clamped.tupletNumerator = 1;
            clamped.tupletDenominator = 1;
            clamped.duration = largestStandardDurationFitting(availableQ);
            accepted.push_back(clamped);
            pastedQ = clamped.getQuarterLength();
            outClippedByBoundary = true;
        } else {
            outLastPlacedBeatIdx = startBeatIdx;
            return 0;
        }
    }

    // Consume existing beats (both notes AND rests!) covering the exact pasted duration
    double coveredQ = 0.0;
    int consumeEnd = startBeatIdx;
    while (consumeEnd < static_cast<int>(meas.beats.size()) && coveredQ < pastedQ - kCapEps) {
        coveredQ += meas.beats[static_cast<size_t>(consumeEnd)].getQuarterLength();
        consumeEnd++;
    }

    std::vector<Beat> result;
    result.reserve(meas.beats.size() + accepted.size() + 4);
    for (int i = 0; i < startBeatIdx; ++i)
        result.push_back(meas.beats[static_cast<size_t>(i)]);

    for (const auto& b : accepted)
        result.push_back(b);

    outLastPlacedBeatIdx = startBeatIdx + static_cast<int>(accepted.size()) - 1;

    double gapQ = coveredQ - pastedQ;
    if (gapQ >= (1.0 / 12.0) - kCapEps) {
        auto rests = makeRestsForQuarters(gapQ, accepted.back().tupletNumerator == 3);
        for (const auto& r : rests)
            result.push_back(r);
    }

    for (int i = consumeEnd; i < static_cast<int>(meas.beats.size()); ++i)
        result.push_back(meas.beats[static_cast<size_t>(i)]);

    meas.beats = std::move(result);
    meas.normalizeToCapacity();
    outLastPlacedBeatIdx = std::clamp(outLastPlacedBeatIdx, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
    return static_cast<int>(accepted.size());
}

} // namespace

bool TabScoreComponent::trySetBeatTiming(Measure& meas, int beatIdx, Duration newDur, bool newDotted,
                                         int newTupNum, int newTupDen, juce::String& rejectReason) {
    if (beatIdx < 0 || beatIdx >= static_cast<int>(meas.beats.size()))
        return false;
    Beat updated = meas.beats[static_cast<size_t>(beatIdx)];
    updated.duration = newDur;
    updated.isDotted = newDotted;
    updated.tupletNumerator = newTupNum;
    updated.tupletDenominator = newTupDen;
    return tryReplaceBeatInMeasure(meas, beatIdx, updated, rejectReason);
}

void TabScoreComponent::pasteAtCursor() {
    auto* tr = getActiveTrack();
    if (!tr || !song || !hasClipboard()) {
        if (onStatusHint) onStatusHint(i18n::tr("Clipboard is empty - copy beats or measures with Ctrl+C (or Ctrl+Shift+C for all tracks) first.",
                                                "Pano boş - önce Ctrl+C (veya tüm kanallar için Ctrl+Shift+C) ile kopyalayın."));
        return;
    }

    // Resolve paste anchor from the START of the active selection (never the trailing drag cursor!)
    BeatAddress selStart { cursor.measureIndex, cursor.beatIndex };
    BeatAddress selEnd = selStart;
    bool hasRangeSelection = false;
    int selMeasureSpan = 1;
    if (selectionActive) {
        getNormalizedSelection(selStart, selEnd);
        hasRangeSelection = (selStart != selEnd);
        selMeasureSpan = std::max(1, selEnd.measureIndex - selStart.measureIndex + 1);
    }

    // Multi-track paste (when copied with Ctrl+Shift+C)
    if (clipboardAllTracks && !allTracksClipboard.empty()) {
        int baseMeasure = std::clamp(selStart.measureIndex, 0, std::max(0, song->getMeasureCount() - 1));
        int numSlices = static_cast<int>(allTracksClipboard.front().slices.size());
        if (numSlices <= 0) return;

        // If the user explicitly selected a multi-measure range smaller than the clipboard,
        // keep paste strictly inside the selected measures without appending extra measures.
        int slicesToPaste = numSlices;
        if (hasRangeSelection && selMeasureSpan >= 2 && selMeasureSpan < slicesToPaste)
            slicesToPaste = selMeasureSpan;

        // Only append measures if pasting past the end of the song (never append when selected measures already exist!)
        while (baseMeasure + slicesToPaste > song->getMeasureCount()) {
            int refIdx = std::min(slicesToPaste - 1, std::max(0, song->getMeasureCount() - baseMeasure));
            const auto& refSlice = allTracksClipboard.front().slices[static_cast<size_t>(refIdx)];
            song->appendMeasure(std::max(1, refSlice.sourceTimeSigNum), std::max(1, refSlice.sourceTimeSigDen));
        }

        int tracksPasted = 0;
        for (const auto& bundle : allTracksClipboard) {
            // Find matching destination track by ID first, otherwise by index
            int dstIdx = -1;
            if (bundle.sourceTrackId.isNotEmpty()) {
                for (size_t i = 0; i < song->tracks.size(); ++i) {
                    if (song->tracks[i].id == bundle.sourceTrackId) {
                        dstIdx = static_cast<int>(i);
                        break;
                    }
                }
            }
            if (dstIdx < 0 && bundle.sourceTrackIndex >= 0 && bundle.sourceTrackIndex < static_cast<int>(song->tracks.size()))
                dstIdx = bundle.sourceTrackIndex;
            if (dstIdx < 0) continue;

            auto& dstTr = song->tracks[static_cast<size_t>(dstIdx)];
            const int maxFret = dstTr.isPercussion ? 127 : dstTr.fretCount;
            const int numStr = std::max(1, dstTr.getStringCount());

            int bundleCount = std::min(slicesToPaste, static_cast<int>(bundle.slices.size()));
            for (int si = 0; si < bundleCount; ++si) {
                int targetM = baseMeasure + si;
                if (targetM >= static_cast<int>(dstTr.measures.size())) break;

                auto& meas = dstTr.measures[static_cast<size_t>(targetM)];
                if (meas.beats.empty()) meas.normalizeToCapacity();

                std::vector<Beat> sanitized;
                sanitized.reserve(bundle.slices[static_cast<size_t>(si)].beats.size());
                for (Beat pasted : bundle.slices[static_cast<size_t>(si)].beats) {
                    pasted.notes.erase(std::remove_if(pasted.notes.begin(), pasted.notes.end(),
                        [numStr](const Note& n) { return n.stringIndex < 0 || n.stringIndex >= numStr; }),
                        pasted.notes.end());
                    for (auto& n : pasted.notes)
                        n.fret = std::clamp(n.fret, 0, maxFret);
                    if (pasted.notes.empty())
                        pasted.isRest = true;
                    sanitized.push_back(std::move(pasted));
                }

                int lastPlacedB = 0;
                bool clipped = false;
                overwriteSpanInMeasure(meas, 0, sanitized, lastPlacedB, clipped);
            }
            tracksPasted++;
        }

        int endM = std::min(baseMeasure + slicesToPaste - 1, std::max(0, static_cast<int>(getActiveTrack()->measures.size()) - 1));
        int lastBeatInEnd = std::max(0, static_cast<int>(getActiveTrack()->measures[static_cast<size_t>(endM)].beats.size()) - 1);
        cursor.measureIndex = endM;
        cursor.beatIndex = lastBeatInEnd;
        clampCursor();
        selectionActive = true;
        selectionAnchor = { baseMeasure, 0 };
        selectionEnd = { endM, lastBeatInEnd };

        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        if (onStatusHint) {
            onStatusHint(i18n::tr("Pasted across ALL tracks: ", "TÜM kanallara yapıştırıldı: ")
                + juce::String(slicesToPaste) + i18n::tr(" measure(s) -> ", " ölçü -> ")
                + juce::String(tracksPasted) + i18n::tr(" track(s).", " kanal."));
        }
        refreshLayout();
        return;
    }

    int baseMeasure = std::clamp(selStart.measureIndex, 0, std::max(0, static_cast<int>(tr->measures.size()) - 1));
    int firstStartBeat = clipboardSlices.front().isFullMeasure ? 0 : std::max(0, selStart.beatIndex);
    BeatAddress startAddr { baseMeasure, firstStartBeat };
    BeatAddress lastAddr = startAddr;

    // If user selected a multi-measure target area that is smaller than the copied measure count,
    // paste strictly into the selected measures without spilling or appending new measures.
    int slicesToPaste = static_cast<int>(clipboardSlices.size());
    if (hasRangeSelection && selMeasureSpan >= 2 && selMeasureSpan < slicesToPaste)
        slicesToPaste = selMeasureSpan;

    int totalPlaced = 0;
    bool anyClipped = false;

    for (int si = 0; si < slicesToPaste; ++si) {
        const auto& slice = clipboardSlices[static_cast<size_t>(si)];
        int targetM = baseMeasure + si;

        while (targetM >= static_cast<int>(tr->measures.size())) {
            int num = slice.sourceTimeSigNum > 0 ? slice.sourceTimeSigNum
                : (tr->measures.empty() ? 4 : tr->measures.back().timeSigNumerator);
            int den = slice.sourceTimeSigDen > 0 ? slice.sourceTimeSigDen
                : (tr->measures.empty() ? 4 : tr->measures.back().timeSigDenominator);
            song->appendMeasure(num, den);
            tr = getActiveTrack();
        }

        auto& meas = tr->measures[static_cast<size_t>(targetM)];
        if (meas.beats.empty())
            meas.normalizeToCapacity();

        // Sanitize copied beats for destination track's string count & fret/GM-drum range
        const int maxFret = tr->isPercussion ? 127 : tr->fretCount;
        std::vector<Beat> sanitized;
        sanitized.reserve(slice.beats.size());
        for (Beat pasted : slice.beats) {
            pasted.notes.erase(std::remove_if(pasted.notes.begin(), pasted.notes.end(),
                [tr](const Note& n) { return n.stringIndex < 0 || n.stringIndex >= tr->getStringCount(); }),
                pasted.notes.end());
            for (auto& n : pasted.notes)
                n.fret = std::clamp(n.fret, 0, maxFret);
            if (pasted.notes.empty())
                pasted.isRest = true;
            sanitized.push_back(std::move(pasted));
        }

        // Full measures ALWAYS start cleanly at beat 0; subsequent slices of a multi-measure copy also start at beat 0!
        int targetBeat = (si == 0 && !slice.isFullMeasure) ? std::max(0, selStart.beatIndex) : 0;
        int lastPlacedB = targetBeat;
        bool clipped = false;
        int placed = overwriteSpanInMeasure(meas, targetBeat, sanitized, lastPlacedB, clipped);
        totalPlaced += placed;
        if (clipped) anyClipped = true;

        if (placed > 0)
            lastAddr = { targetM, lastPlacedB };
    }

    if (totalPlaced == 0) {
        if (onStatusHint)
            onStatusHint(i18n::tr("Measure limit: Not enough space at cursor position. Click the start of the measure and press Ctrl+V.",
                                  "Ölçü sınırı: İmlecin bulunduğu konumda yeterli yer yok. Ölçü başına tıklayıp Ctrl+V yapın."));
        return;
    }

    cursor.measureIndex = lastAddr.measureIndex;
    cursor.beatIndex = lastAddr.beatIndex;
    clampCursor();
    selectionActive = (totalPlaced > 1);
    selectionAnchor = startAddr;
    selectionEnd = lastAddr;

    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (onStatusHint) {
        if (anyClipped)
            onStatusHint(i18n::tr("Pasted: ", "Yapıştırıldı: ") + juce::String(totalPlaced)
                + i18n::tr(" beat(s) (fitted to measure boundary).", " vuruş (ölçü sınırına göre sığdırıldı, sonraki ölçüye taşırılmadı)."));
        else
            onStatusHint(i18n::tr("Pasted: ", "Yapıştırıldı: ") + juce::String(totalPlaced)
                + i18n::tr(" beat(s) across ", " vuruş (") + juce::String(slicesToPaste)
                + i18n::tr(" measure(s).", " ölçü)."));
    }
    refreshLayout();
}

void TabScoreComponent::deleteSelectionOrNote() {
    auto* tr = getActiveTrack();
    if (!tr) return;

    if (selectionActive) {
        BeatAddress s, e;
        getNormalizedSelection(s, e);
        int n = getSelectedBeatCount();
        for (int m = s.measureIndex; m <= e.measureIndex && m < static_cast<int>(tr->measures.size()); ++m) {
            auto& meas = tr->measures[static_cast<size_t>(m)];
            if (meas.beats.empty()) continue;
            int lastIdx = static_cast<int>(meas.beats.size()) - 1;
            int b0 = (m == s.measureIndex) ? std::clamp(s.beatIndex, 0, lastIdx) : 0;
            int b1 = (m == e.measureIndex) ? std::clamp(e.beatIndex, 0, lastIdx) : lastIdx;

            if (b0 == 0 && b1 == lastIdx) {
                meas.beats.clear();
                meas.normalizeToCapacity();
            } else {
                for (int b = b0; b <= b1; ++b) {
                    auto& beat = meas.beats[static_cast<size_t>(b)];
                    beat.notes.clear();
                    beat.isRest = true;
                    beat.downstroke = false;
                    beat.upstroke = false;
                    beat.chordName.clear();
                beat.chordDiagramFrets.clear();
                }
            }
        }
        selectionActive = false;
        clampCursor();
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        if (onStatusHint) onStatusHint(juce::String(n) + i18n::tr(" selected beat(s) cleared.", " seçili vuruş temizlendi."));
        refreshLayout();
    } else {
        clearNoteAtCursor();
    }
}

void TabScoreComponent::duplicateCurrentBeat() {
    auto* tr = getActiveTrack();
    auto* curBeat = getCursorBeat();
    if (!tr || !curBeat || !song) return;

    Beat copy = *curBeat;
    const double copyLenQ = copy.getQuarterLength();
    const int srcNum = tr->measures[static_cast<size_t>(cursor.measureIndex)].timeSigNumerator;
    const int srcDen = tr->measures[static_cast<size_t>(cursor.measureIndex)].timeSigDenominator;
    auto isEmptyBeat = [](const Beat& b) { return b.isRest || b.notes.empty(); };

    bool placed = false;

    // Search forward from the beat after cursor for the next EMPTY (rest) span
    // wide enough to hold `copy` without ever overwriting an existing note!
    for (int m = cursor.measureIndex; m < static_cast<int>(tr->measures.size()) && !placed; ++m) {
        auto& dstMeas = tr->measures[static_cast<size_t>(m)];
        if (dstMeas.beats.empty())
            dstMeas.normalizeToCapacity();

        int startB = (m == cursor.measureIndex) ? (cursor.beatIndex + 1) : 0;
        double prefixQ = 0.0;
        for (int i = 0; i < startB && i < static_cast<int>(dstMeas.beats.size()); ++i)
            prefixQ += dstMeas.beats[static_cast<size_t>(i)].getQuarterLength();

        const double measCapQ = dstMeas.getCapacityInQuarters();
        for (int b = startB; b < static_cast<int>(dstMeas.beats.size()); ++b) {
            const double bLen = dstMeas.beats[static_cast<size_t>(b)].getQuarterLength();
            if (isEmptyBeat(dstMeas.beats[static_cast<size_t>(b)])) {
                double emptySpanQ = 0.0;
                for (int k = b; k < static_cast<int>(dstMeas.beats.size()) && isEmptyBeat(dstMeas.beats[static_cast<size_t>(k)]); ++k)
                    emptySpanQ += dstMeas.beats[static_cast<size_t>(k)].getQuarterLength();

                double remCapQ = measCapQ - prefixQ;
                if (copyLenQ <= emptySpanQ + kCapEps && copyLenQ <= remCapQ + kCapEps) {
                    int lastB = b;
                    bool clipped = false;
                    std::vector<Beat> one { copy };
                    if (overwriteSpanInMeasure(dstMeas, b, one, lastB, clipped) > 0) {
                        cursor.measureIndex = m;
                        cursor.beatIndex = lastB;
                        placed = true;
                        break;
                    }
                }
            }
            prefixQ += bLen;
        }
    }

    // If no empty slot exists after the cursor in existing measures, append a fresh measure at the end
    if (!placed) {
        song->appendMeasure(srcNum, srcDen);
        tr = getActiveTrack();
        int newM = std::max(0, static_cast<int>(tr->measures.size()) - 1);
        auto& dstMeas = tr->measures[static_cast<size_t>(newM)];
        int lastB = 0;
        bool clipped = false;
        std::vector<Beat> one { copy };
        overwriteSpanInMeasure(dstMeas, 0, one, lastB, clipped);
        cursor.measureIndex = newM;
        cursor.beatIndex = lastB;
    }

    selectionActive = false;
    clampCursor();
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (onAuditionBeat) onAuditionBeat(cursor.trackIndex, copy);
    refreshLayout();
}

void TabScoreComponent::shiftNoteString(int deltaString) {
    auto* tr = getActiveTrack();
    auto* beat = getCursorBeat();
    if (!tr || !beat || tr->isPercussion) return;

    auto* src = beat->findNoteOnString(cursor.stringIndex);
    if (!src) return;

    int targetStr = cursor.stringIndex + deltaString;
    if (targetStr < 0 || targetStr >= tr->getStringCount()) return;

    int midiPitch = tr->getMidiNoteFor(src->stringIndex, src->fret);
    int targetFret = midiPitch - (tr->stringTuning[static_cast<size_t>(targetStr)] + tr->capo);
    if (targetFret < 0 || targetFret > tr->fretCount) {
        if (onStatusHint) onStatusHint(i18n::tr("This note is out of fret range on the target string.",
                                                "Bu nota hedef telin perde aralığında değil."));
        return;
    }

    Note moved = *src;
    moved.stringIndex = targetStr;
    moved.fret = targetFret;
    beat->removeNoteOnString(cursor.stringIndex);
    beat->removeNoteOnString(targetStr);
    beat->notes.push_back(moved);
    std::sort(beat->notes.begin(), beat->notes.end(), [](const Note& a, const Note& b) {
        return a.stringIndex < b.stringIndex;
    });

    cursor.stringIndex = targetStr;
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (onAuditionNote) onAuditionNote(cursor.trackIndex, moved);
    repaint();
}

void TabScoreComponent::transposeSelection(int semitones) {
    auto* tr = getActiveTrack();
    if (!tr || tr->isPercussion || semitones == 0) return;

    const int numStr = tr->getStringCount();
    const int maxFret = tr->fretCount;

    // Remap a single note by `semitones`:
    // 1. Prefer keeping the same string when fret + semitones stays inside [0, maxFret] and unoccupied.
    // 2. Otherwise (especially for ±12 octave shifts!), find the best playable unoccupied string for targetMidi
    //    whose fret is closest to the original fret position.
    auto transposeBeatNotes = [&](Beat& b, bool singleNoteAtCursorOnly, int& movedCount, int& skippedCount, Note* outAuditionNote, int& outCursorStr) {
        if (b.isRest || b.notes.empty()) return;

        std::vector<Note> result;
        std::array<bool, 16> usedStr {};

        // If single-note mode, preserve all other strings in this beat first
        if (singleNoteAtCursorOnly) {
            for (const auto& n : b.notes) {
                if (n.stringIndex != cursor.stringIndex) {
                    result.push_back(n);
                    if (n.stringIndex >= 0 && n.stringIndex < 16)
                        usedStr[static_cast<size_t>(n.stringIndex)] = true;
                }
            }
        }

        // Process target notes (highest pitch first when transposing up, lowest first when transposing down
        // so multi-note chords distribute cleanly across strings without collisions)
        std::vector<Note> toMove;
        for (const auto& n : b.notes) {
            if (!singleNoteAtCursorOnly || n.stringIndex == cursor.stringIndex)
                toMove.push_back(n);
        }
        std::sort(toMove.begin(), toMove.end(), [&](const Note& a, const Note& c) {
            int ma = tr->getMidiNoteFor(a.stringIndex, a.fret);
            int mc = tr->getMidiNoteFor(c.stringIndex, c.fret);
            return (semitones > 0) ? (ma > mc) : (ma < mc);
        });

        for (Note n : toMove) {
            int targetMidi = tr->getMidiNoteFor(n.stringIndex, n.fret) + semitones;
            int sameStrFret = n.fret + semitones;

            int chosenStr = -1;
            int chosenFret = -1;

            // 1. Try keeping the exact same string first
            if (n.stringIndex >= 0 && n.stringIndex < numStr && n.stringIndex < 16
                && sameStrFret >= 0 && sameStrFret <= maxFret
                && !usedStr[static_cast<size_t>(n.stringIndex)]) {
                chosenStr = n.stringIndex;
                chosenFret = sameStrFret;
            } else {
                // 2. Automatically search all other unoccupied strings for exact targetMidi
                int bestCost = 1000000;
                for (int s = 0; s < numStr && s < 16; ++s) {
                    if (usedStr[static_cast<size_t>(s)]) continue;
                    int f = targetMidi - (tr->stringTuning[static_cast<size_t>(s)] + tr->capo);
                    if (f < 0 || f > maxFret) continue;
                    int cost = std::abs(f - n.fret) * 3 + std::abs(s - n.stringIndex);
                    if (cost < bestCost) {
                        bestCost = cost;
                        chosenStr = s;
                        chosenFret = f;
                    }
                }
            }

            if (chosenStr >= 0) {
                n.stringIndex = chosenStr;
                n.fret = chosenFret;
                usedStr[static_cast<size_t>(chosenStr)] = true;
                result.push_back(n);
                movedCount++;
                if (outAuditionNote) *outAuditionNote = n;
                if (singleNoteAtCursorOnly) outCursorStr = chosenStr;
            } else {
                // Out of entire instrument range: keep original note intact
                if (n.stringIndex >= 0 && n.stringIndex < 16)
                    usedStr[static_cast<size_t>(n.stringIndex)] = true;
                result.push_back(n);
                skippedCount++;
            }
        }

        std::sort(result.begin(), result.end(), [](const Note& a, const Note& c) {
            return a.stringIndex < c.stringIndex;
        });
        b.notes = std::move(result);
    };

    int movedCount = 0;
    int skippedCount = 0;
    Note auditionNote;
    bool hasAudition = false;
    int nextCursorStr = cursor.stringIndex;

    if (selectionActive) {
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            transposeBeatNotes(b, false, movedCount, skippedCount, nullptr, nextCursorStr);
        });
    } else if (auto* beat = getCursorBeat()) {
        int prevMoved = movedCount;
        transposeBeatNotes(*beat, true, movedCount, skippedCount, &auditionNote, nextCursorStr);
        hasAudition = (movedCount > prevMoved);
    }

    if (movedCount > 0) {
        cursor.stringIndex = std::clamp(nextCursorStr, 0, std::max(0, numStr - 1));
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        if (hasAudition && onAuditionNote) onAuditionNote(cursor.trackIndex, auditionNote);
        if (onStatusHint) {
            juce::String label;
            if (semitones == 12)       label = i18n::tr("Transposed +1 octave (+12 semitones)", "1 oktav yukarı taşındı (+12 yarım ton)");
            else if (semitones == -12) label = i18n::tr("Transposed -1 octave (-12 semitones)", "1 oktav aşağı taşındı (-12 yarım ton)");
            else if (semitones > 0)    label = i18n::tr("Transposed +", "Transpoze +") + juce::String(semitones) + i18n::tr(" semitone(s)", " yarım ton");
            else                       label = i18n::tr("Transposed ", "Transpoze ") + juce::String(semitones) + i18n::tr(" semitone(s)", " yarım ton");
            if (skippedCount > 0)
                label += i18n::tr(" (some notes reached instrument range limit)", " (bazı notalar enstrüman aralığı sınırına ulaştı)");
            onStatusHint(label);
        }
        repaint();
    } else if (skippedCount > 0 && onStatusHint) {
        onStatusHint(i18n::tr("Cannot transpose further: target pitch is outside instrument fret range.",
                              "Daha fazla taşınamıyor: hedef ses enstrümanın perde aralığı dışında."));
    }
}

void TabScoreComponent::showTimeSignatureMenu(int measureIdx, juce::Point<int> screenPos) {
    auto* tr = getActiveTrack();
    if (!tr || !song || measureIdx < 0 || measureIdx >= static_cast<int>(tr->measures.size()))
        return;

    struct TsPreset { int num; int den; };
    static const TsPreset presets[] = {
        { 4, 4 }, { 3, 4 }, { 2, 4 }, { 6, 8 }, { 3, 8 },
        { 5, 4 }, { 5, 8 }, { 7, 8 }, { 7, 4 }, { 9, 8 },
        { 12, 8 }, { 2, 2 }, { 6, 4 }
    };
    const int count = static_cast<int>(std::size(presets));
    const auto& curMeas = tr->measures[static_cast<size_t>(measureIdx)];

    juce::PopupMenu m;
    m.addSectionHeader(i18n::tr("Measure ", "Ölçü ") + juce::String(measureIdx + 1)
                       + i18n::tr(" Time Signature (", " Ölçü Birimi (")
                       + juce::String(curMeas.timeSigNumerator) + "/"
                       + juce::String(curMeas.timeSigDenominator) + ")");
    for (int i = 0; i < count; ++i) {
        bool ticked = (curMeas.timeSigNumerator == presets[i].num && curMeas.timeSigDenominator == presets[i].den);
        m.addItem(100 + i, juce::String(presets[i].num) + "/" + juce::String(presets[i].den), true, ticked);
    }

    m.addSeparator();
    juce::PopupMenu fromHereMenu;
    for (int i = 0; i < count; ++i)
        fromHereMenu.addItem(200 + i, juce::String(presets[i].num) + "/" + juce::String(presets[i].den));
    m.addSubMenu(i18n::tr("Apply from this measure onward", "Bu ölçü ve sonrakilere uygula"), fromHereMenu);

    juce::PopupMenu allMenu;
    for (int i = 0; i < count; ++i)
        allMenu.addItem(300 + i, juce::String(presets[i].num) + "/" + juce::String(presets[i].den));
    m.addSubMenu(i18n::tr("Apply to entire song", "Tüm şarkıya uygula"), allMenu);

    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [this, measureIdx, count](int res) {
            if (!song || res <= 0) return;
            static const TsPreset pList[] = {
                { 4, 4 }, { 3, 4 }, { 2, 4 }, { 6, 8 }, { 3, 8 },
                { 5, 4 }, { 5, 8 }, { 7, 8 }, { 7, 4 }, { 9, 8 },
                { 12, 8 }, { 2, 2 }, { 6, 4 }
            };
            int num = 4, den = 4;
            juce::String scopeDesc;
            if (res >= 100 && res < 100 + count) {
                num = pList[res - 100].num;
                den = pList[res - 100].den;
                song->setMeasureTimeSignature(measureIdx, num, den);
                scopeDesc = i18n::tr("Measure ", "Ölçü ") + juce::String(measureIdx + 1);
            } else if (res >= 200 && res < 200 + count) {
                num = pList[res - 200].num;
                den = pList[res - 200].den;
                int total = song->getMeasureCount();
                for (int mi = measureIdx; mi < total; ++mi)
                    song->setMeasureTimeSignature(mi, num, den);
                scopeDesc = i18n::tr("Measure ", "Ölçü ") + juce::String(measureIdx + 1) + i18n::tr(" onward", " ve sonrası");
            } else if (res >= 300 && res < 300 + count) {
                num = pList[res - 300].num;
                den = pList[res - 300].den;
                int total = song->getMeasureCount();
                for (int mi = 0; mi < total; ++mi)
                    song->setMeasureTimeSignature(mi, num, den);
                scopeDesc = i18n::tr("Entire song", "Tüm şarkı");
            } else {
                return;
            }

            selectionActive = false;
            clampCursor();
            if (onSongModified) onSongModified();
            if (onCursorMoved) onCursorMoved(cursor);
            if (onStatusHint)
                onStatusHint(scopeDesc + " -> " + juce::String(num) + "/" + juce::String(den));
            refreshLayout();
        });
}

void TabScoreComponent::showContextMenu(juce::Point<int> screenPos) {
    juce::PopupMenu m;
    m.addItem(1,  i18n::tr("Cut\tCtrl+X", "Kes\tCtrl+X"));
    m.addItem(2,  i18n::tr("Copy\tCtrl+C", "Kopyala\tCtrl+C"));
    m.addItem(16, i18n::tr("Copy All Tracks\tCtrl+Shift+C", "Tüm Kanalları Kopyala\tCtrl+Shift+C"));
    m.addItem(3,  i18n::tr("Paste\tCtrl+V", "Yapıştır\tCtrl+V"), hasClipboard());
    m.addItem(4,  i18n::tr("Select All\tCtrl+A", "Tümünü Seç\tCtrl+A"));
    m.addItem(15, i18n::tr("Select Entire Measure\tDouble-Click", "Tüm Ölçüyü Seç\tÇift Tık"));
    m.addSeparator();
    m.addItem(5,  i18n::tr("Repeat Beat (Copy to Next)\tC", "Vuruşu Tekrarla (Sonrakine Kopyala)\tC"));
    m.addItem(6,  i18n::tr("Clear Selection / Delete Note\tDel", "Seçimi Temizle / Notayı Sil\tDel"));
    m.addSeparator();
    m.addItem(7,  i18n::tr("Downstrum (Low -> High)\tD", "Downstrum (Kalın -> İnce)\tD"));
    m.addItem(8,  i18n::tr("Upstrum (High -> Low)\tU", "Upstrum (İnce -> Kalın)\tU"));
    {
        juce::PopupMenu strumMenu;
        int curDiv = 32;
        if (const auto* b = getCursorBeat()) curDiv = b->strumDuration;
        strumMenu.addItem(101, i18n::tr("1/128  (Very Fast)", "1/128  (Çok Hızlı)"), true, curDiv == 128);
        strumMenu.addItem(102, i18n::tr("1/64   (Fast)",      "1/64   (Hızlı)"),     true, curDiv == 64);
        strumMenu.addItem(103, i18n::tr("1/32   (Normal)",    "1/32   (Normal)"),    true, curDiv == 32);
        strumMenu.addItem(104, i18n::tr("1/16   (Medium)",    "1/16   (Orta)"),      true, curDiv == 16);
        strumMenu.addItem(105, i18n::tr("1/8    (Slow)",      "1/8    (Yavaş)"),     true, curDiv == 8);
        strumMenu.addItem(106, i18n::tr("1/4    (Very Slow)", "1/4    (Çok Yavaş)"), true, curDiv == 4);
        m.addSubMenu(i18n::tr("Strum / Brush Duration", "Strum Süresi (Nota Değeri)"), strumMenu);
    }
    m.addSeparator();
    m.addItem(13, i18n::tr("Change Measure Time Signature...", "Ölçü Birimini Değiştir..."));
    m.addItem(17, i18n::tr("Insert / Edit Chord Diagram...\tA", "Akor Ekle / Düzenle...\tA"));
    m.addItem(18, i18n::tr("Transpose +1 Octave\tAlt+Shift+Up", "1 Oktav Yukarı Taşı\tAlt+Shift+Yukarı"));
    m.addItem(19, i18n::tr("Transpose -1 Octave\tAlt+Shift+Down", "1 Oktav Aşağı Taşı\tAlt+Shift+Aşağı"));
    m.addItem(20, i18n::tr("Humanize Selection / Measures...\tCtrl+Shift+H", "Seçili Ölçüleri İnsanlaştır (Humanize)...\tCtrl+Shift+H"));
    m.addItem(14, i18n::tr("Fill with AI...\tCtrl+Shift+G", "AI ile Doldur...\tCtrl+Shift+G"));
    m.addSeparator();
    m.addItem(9,  i18n::tr("Insert Beat\tInsert", "Vuruş Ekle\tInsert"));
    m.addItem(10, i18n::tr("Delete Beat\tCtrl+Backspace", "Vuruşu Sil\tCtrl+Backspace"));
    m.addItem(11, i18n::tr("Insert Measure Before\tCtrl+Insert", "Öncesine Ölçü Ekle\tCtrl+Insert"));
    m.addItem(12, i18n::tr("Delete Current Measure\tCtrl+Shift+X", "Mevcut Ölçüyü Tamamen Sil\tCtrl+Shift+X"));

    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [this, screenPos](int res) {
            switch (res) {
                case 1: cutSelection(); break;
                case 2: copySelection(); break;
                case 3: pasteAtCursor(); break;
                case 4: selectAll(); break;
                case 5: duplicateCurrentBeat(); break;
                case 6: deleteSelectionOrNote(); break;
                case 7: toggleDownstrumAtCursor(); break;
                case 8: toggleUpstrumAtCursor(); break;
                case 9: insertBeatAfterCursor(); break;
                case 10: deleteBeatAtCursor(); break;
                case 11:
                    if (song) {
                        int num = 4, den = 4;
                        if (auto* tr = getActiveTrack(); tr && cursor.measureIndex < static_cast<int>(tr->measures.size())) {
                            num = tr->measures[static_cast<size_t>(cursor.measureIndex)].timeSigNumerator;
                            den = tr->measures[static_cast<size_t>(cursor.measureIndex)].timeSigDenominator;
                        }
                        song->insertMeasureAt(cursor.measureIndex, num, den);
                        if (onSongModified) onSongModified();
                        refreshLayout();
                    }
                    break;
                case 12:
                    deleteCurrentMeasure();
                    break;
                case 13:
                    showTimeSignatureMenu(cursor.measureIndex, screenPos);
                    break;
                case 14:
                    if (onRequestAiFill) onRequestAiFill();
                    break;
                case 15:
                    selectCurrentMeasure();
                    break;
                case 16:
                    copySelectionAllTracks();
                    break;
                case 17:
                    if (onRequestChordDialog) onRequestChordDialog();
                    break;
                case 18:
                    transposeSelection(+12);
                    break;
                case 19:
                    transposeSelection(-12);
                    break;
                case 20:
                    if (onRequestHumanizeDialog) onRequestHumanizeDialog();
                    break;
                case 101: setStrumDurationAtCursor(128); break;
                case 102: setStrumDurationAtCursor(64);  break;
                case 103: setStrumDurationAtCursor(32);  break;
                case 104: setStrumDurationAtCursor(16);  break;
                case 105: setStrumDurationAtCursor(8);   break;
                case 106: setStrumDurationAtCursor(4);   break;
                default: break;
            }
        });
}

void TabScoreComponent::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    const float mx = static_cast<float>(e.x);
    const float my = static_cast<float>(e.y);

    // Clicking the per-measure Time Signature badge (or printed time-sig at start of a measure) opens the selector!
    if (const auto* tr = getActiveTrack()) {
        for (const auto& ml : measureLayouts) {
            bool hitBadge = ml.timeSigBadgeRect.expanded(2.0f, 2.0f).contains(mx, my);
            bool hitPrintedTs = false;
            if (!hitBadge && ml.measureIndex >= 0 && ml.measureIndex < static_cast<int>(tr->measures.size())) {
                const auto& meas = tr->measures[static_cast<size_t>(ml.measureIndex)];
                bool timeSigChanged = (ml.measureIndex == 0) ||
                    (meas.timeSigNumerator != tr->measures[static_cast<size_t>(ml.measureIndex - 1)].timeSigNumerator ||
                     meas.timeSigDenominator != tr->measures[static_cast<size_t>(ml.measureIndex - 1)].timeSigDenominator);
                if (timeSigChanged) {
                    auto tsZone = juce::Rectangle<float>(ml.bounds.getX(), ml.bounds.getY(),
                                                         24.0f * zoom, ml.bounds.getHeight());
                    hitPrintedTs = tsZone.contains(mx, my);
                }
            }
            if (hitBadge || hitPrintedTs) {
                cursor.measureIndex = ml.measureIndex;
                clampCursor();
                selectionActive = false;
                repaint();
                if (onCursorMoved) onCursorMoved(cursor);
                showTimeSignatureMenu(ml.measureIndex, e.getScreenPosition());
                return;
            }
        }
    }

    int hitM = 0, hitB = 0, hitS = 0;
    if (!hitTestPoint(mx, my, hitM, hitB, hitS)) {
        clearSelection();
        return;
    }

    if (e.mods.isRightButtonDown()) {
        if (!isBeatSelected(hitM, hitB)) {
            cursor.measureIndex = hitM;
            cursor.beatIndex = hitB;
            cursor.stringIndex = hitS;
            selectionActive = false;
            repaint();
            if (onCursorMoved) onCursorMoved(cursor);
        }
        showContextMenu(e.getScreenPosition());
        return;
    }

    if (e.mods.isShiftDown()) {
        if (!selectionActive)
            selectionAnchor = { cursor.measureIndex, cursor.beatIndex };
        selectionActive = true;
        selectionEnd = { hitM, hitB };
        cursor.measureIndex = hitM;
        cursor.beatIndex = hitB;
        cursor.stringIndex = hitS;
    } else {
        cursor.measureIndex = hitM;
        cursor.beatIndex = hitB;
        cursor.stringIndex = hitS;
        selectionActive = false;
        selectionAnchor = { hitM, hitB };
        selectionEnd = { hitM, hitB };
        isMouseDraggingSelection = true;
    }

    lastDigitEntered = -1;
    repaint();
    if (onCursorMoved) onCursorMoved(cursor);

    if (!e.mods.isShiftDown()) {
        if (const auto* b = getCursorBeat()) {
            if (const auto* n = b->findNoteOnString(cursor.stringIndex)) {
                if (onAuditionNote)
                    onAuditionNote(cursor.trackIndex, *n);
            }
        }
    }
}

void TabScoreComponent::mouseDrag(const juce::MouseEvent& e) {
    if (!isMouseDraggingSelection) return;
    int hitM = 0, hitB = 0, hitS = 0;
    if (!hitTestPoint(static_cast<float>(e.x), static_cast<float>(e.y), hitM, hitB, hitS))
        return;

    BeatAddress target { hitM, hitB };
    if (target != selectionAnchor || selectionActive) {
        selectionActive = true;
        selectionEnd = target;
        cursor.measureIndex = hitM;
        cursor.beatIndex = hitB;
        cursor.stringIndex = hitS;
        repaint();
    }
}

void TabScoreComponent::mouseUp(const juce::MouseEvent&) {
    if (isMouseDraggingSelection) {
        isMouseDraggingSelection = false;
        if (selectionActive && selectionAnchor == selectionEnd)
            selectionActive = false;
        repaint();
    }
}

void TabScoreComponent::mouseDoubleClick(const juce::MouseEvent& e) {
    int hitM = 0, hitB = 0, hitS = 0;
    if (hitTestPoint(static_cast<float>(e.x), static_cast<float>(e.y), hitM, hitB, hitS)) {
        cursor.measureIndex = hitM;
        cursor.stringIndex = hitS;
        selectCurrentMeasure();
    }
}

void TabScoreComponent::setFretAtCursor(int fret, bool advanceAfter) {
    auto* tr = getActiveTrack();
    auto* beat = getCursorBeat();
    if (!tr || !beat) return;

    int maxVal = tr->isPercussion ? 87 : tr->fretCount;
    fret = std::clamp(fret, 0, maxVal);
    auto& note = beat->setNote(cursor.stringIndex, fret);

    if (onAuditionNote && (!tr->isPercussion || fret >= 27))
        onAuditionNote(cursor.trackIndex, note);
    if (onSongModified)
        onSongModified();
    if (onCursorMoved)
        onCursorMoved(cursor);

    if (advanceAfter) {
        keyPressed(juce::KeyPress(juce::KeyPress::rightKey));
    } else {
        repaint();
    }
}

void TabScoreComponent::toggleDrumHitAtCursor(int preferredLane, int gmMidiNote) {
    auto* tr = getActiveTrack();
    auto* beat = getCursorBeat();
    if (!tr || !beat || !tr->isPercussion) return;

    int numLanes = std::max(1, tr->getStringCount());
    int clampedMidi = std::clamp(gmMidiNote, 27, 87);

    // If this exact drum piece is already on the current beat, toggle it OFF cleanly!
    for (const auto& existing : beat->notes) {
        if (existing.fret == clampedMidi) {
            int lane = existing.stringIndex;
            beat->removeNoteOnString(lane);
            if (beat->notes.empty())
                beat->isRest = true;
            cursor.stringIndex = std::clamp(lane, 0, numLanes - 1);
            if (onSongModified) onSongModified();
            if (onCursorMoved) onCursorMoved(cursor);
            repaint();
            return;
        }
    }

    // Choose preferred lane if free, otherwise first free lane, otherwise overwrite preferred lane
    int targetLane = std::clamp(preferredLane, 0, numLanes - 1);
    if (beat->findNoteOnString(targetLane) != nullptr) {
        for (int l = 0; l < numLanes; ++l) {
            if (beat->findNoteOnString(l) == nullptr) {
                targetLane = l;
                break;
            }
        }
    }

    cursor.stringIndex = targetLane;
    auto& note = beat->setNote(targetLane, clampedMidi);
    if (onAuditionNote)
        onAuditionNote(cursor.trackIndex, note);
    if (onSongModified)
        onSongModified();
    if (onCursorMoved)
        onCursorMoved(cursor);
    repaint();
}

void TabScoreComponent::clearNoteAtCursor() {
    auto* beat = getCursorBeat();
    if (!beat) return;
    beat->removeNoteOnString(cursor.stringIndex);
    if (beat->notes.empty())
        beat->isRest = true;
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    repaint();
}

void TabScoreComponent::toggleRestAtCursor() {
    if (selectionActive) {
        bool anyChanged = false;
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            if (!b.isRest || !b.notes.empty()) {
                b.isRest = true;
                b.notes.clear();
                anyChanged = true;
            }
        });
        if (anyChanged) {
            if (onSongModified) onSongModified();
            if (onCursorMoved) onCursorMoved(cursor);
            repaint();
        }
        return;
    }

    auto* beat = getCursorBeat();
    if (!beat) return;
    beat->isRest = !beat->isRest;
    if (beat->isRest) beat->notes.clear();
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    repaint();
}

void TabScoreComponent::setDurationAtCursor(Duration d) {
    auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;

    juce::String rejectReason;
    bool anyChanged = false;
    if (selectionActive) {
        BeatAddress s, e;
        getNormalizedSelection(s, e);
        for (int m = std::min(e.measureIndex, static_cast<int>(tr->measures.size()) - 1); m >= s.measureIndex; --m) {
            auto& meas = tr->measures[static_cast<size_t>(m)];
            int b0 = (m == s.measureIndex) ? s.beatIndex : 0;
            int b1 = (m == e.measureIndex) ? e.beatIndex : static_cast<int>(meas.beats.size()) - 1;
            b0 = std::clamp(b0, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            b1 = std::clamp(b1, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            for (int b = b1; b >= b0; --b) {
                const auto& cur = meas.beats[static_cast<size_t>(b)];
                if (trySetBeatTiming(meas, b, d, cur.isDotted, cur.tupletNumerator, cur.tupletDenominator, rejectReason))
                    anyChanged = true;
            }
        }
        selectionActive = false;
    } else if (cursor.measureIndex >= 0 && cursor.measureIndex < static_cast<int>(tr->measures.size())) {
        auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];
        if (cursor.beatIndex >= 0 && cursor.beatIndex < static_cast<int>(meas.beats.size())) {
            const auto& cur = meas.beats[static_cast<size_t>(cursor.beatIndex)];
            anyChanged = trySetBeatTiming(meas, cursor.beatIndex, d, cur.isDotted, cur.tupletNumerator, cur.tupletDenominator, rejectReason);
        }
    }

    if (anyChanged) {
        clampCursor();
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        refreshLayout();
    } else if (rejectReason.isNotEmpty() && onStatusHint) {
        onStatusHint(rejectReason);
    }
}

void TabScoreComponent::stepDurationAtCursor(int delta) {
    auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;

    static const Duration order[] = {
        Duration::Whole, Duration::Half, Duration::Quarter,
        Duration::Eighth, Duration::Sixteenth, Duration::ThirtySecond
    };
    auto nextDuration = [&](Duration curDur) {
        int idx = 2;
        for (int i = 0; i < 6; ++i)
            if (order[i] == curDur) { idx = i; break; }
        idx = std::clamp(idx + delta, 0, 5);
        return order[idx];
    };

    juce::String rejectReason;
    bool anyChanged = false;
    if (selectionActive) {
        BeatAddress s, e;
        getNormalizedSelection(s, e);
        for (int m = std::min(e.measureIndex, static_cast<int>(tr->measures.size()) - 1); m >= s.measureIndex; --m) {
            auto& meas = tr->measures[static_cast<size_t>(m)];
            int b0 = (m == s.measureIndex) ? s.beatIndex : 0;
            int b1 = (m == e.measureIndex) ? e.beatIndex : static_cast<int>(meas.beats.size()) - 1;
            b0 = std::clamp(b0, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            b1 = std::clamp(b1, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            for (int b = b1; b >= b0; --b) {
                const auto& cur = meas.beats[static_cast<size_t>(b)];
                Duration target = nextDuration(cur.duration);
                if (target != cur.duration &&
                    trySetBeatTiming(meas, b, target, cur.isDotted, cur.tupletNumerator, cur.tupletDenominator, rejectReason))
                    anyChanged = true;
            }
        }
        selectionActive = false;
    } else if (cursor.measureIndex >= 0 && cursor.measureIndex < static_cast<int>(tr->measures.size())) {
        auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];
        if (cursor.beatIndex >= 0 && cursor.beatIndex < static_cast<int>(meas.beats.size())) {
            const auto& cur = meas.beats[static_cast<size_t>(cursor.beatIndex)];
            Duration target = nextDuration(cur.duration);
            if (target != cur.duration)
                anyChanged = trySetBeatTiming(meas, cursor.beatIndex, target, cur.isDotted, cur.tupletNumerator, cur.tupletDenominator, rejectReason);
        }
    }

    if (anyChanged) {
        clampCursor();
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        refreshLayout();
    } else if (rejectReason.isNotEmpty() && onStatusHint) {
        onStatusHint(rejectReason);
    }
}

void TabScoreComponent::toggleDottedAtCursor() {
    auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;

    juce::String rejectReason;
    bool anyChanged = false;
    if (selectionActive) {
        BeatAddress s, e;
        getNormalizedSelection(s, e);
        for (int m = std::min(e.measureIndex, static_cast<int>(tr->measures.size()) - 1); m >= s.measureIndex; --m) {
            auto& meas = tr->measures[static_cast<size_t>(m)];
            int b0 = (m == s.measureIndex) ? s.beatIndex : 0;
            int b1 = (m == e.measureIndex) ? e.beatIndex : static_cast<int>(meas.beats.size()) - 1;
            b0 = std::clamp(b0, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            b1 = std::clamp(b1, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            for (int b = b1; b >= b0; --b) {
                const auto& cur = meas.beats[static_cast<size_t>(b)];
                if (trySetBeatTiming(meas, b, cur.duration, !cur.isDotted, cur.tupletNumerator, cur.tupletDenominator, rejectReason))
                    anyChanged = true;
            }
        }
        selectionActive = false;
    } else if (cursor.measureIndex >= 0 && cursor.measureIndex < static_cast<int>(tr->measures.size())) {
        auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];
        if (cursor.beatIndex >= 0 && cursor.beatIndex < static_cast<int>(meas.beats.size())) {
            const auto& cur = meas.beats[static_cast<size_t>(cursor.beatIndex)];
            anyChanged = trySetBeatTiming(meas, cursor.beatIndex, cur.duration, !cur.isDotted, cur.tupletNumerator, cur.tupletDenominator, rejectReason);
        }
    }

    if (anyChanged) {
        clampCursor();
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        refreshLayout();
    } else if (rejectReason.isNotEmpty() && onStatusHint) {
        onStatusHint(rejectReason);
    }
}

void TabScoreComponent::toggleTripletAtCursor() {
    auto* tr = getActiveTrack();
    if (!tr || tr->measures.empty()) return;

    juce::String rejectReason;
    bool anyChanged = false;
    auto nextTup = [](const Beat& b, int& outN, int& outD) {
        if (b.tupletNumerator == 3) { outN = 1; outD = 1; }
        else { outN = 3; outD = 2; }
    };

    if (selectionActive) {
        BeatAddress s, e;
        getNormalizedSelection(s, e);
        for (int m = std::min(e.measureIndex, static_cast<int>(tr->measures.size()) - 1); m >= s.measureIndex; --m) {
            auto& meas = tr->measures[static_cast<size_t>(m)];
            int b0 = (m == s.measureIndex) ? s.beatIndex : 0;
            int b1 = (m == e.measureIndex) ? e.beatIndex : static_cast<int>(meas.beats.size()) - 1;
            b0 = std::clamp(b0, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            b1 = std::clamp(b1, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
            for (int b = b1; b >= b0; --b) {
                const auto& cur = meas.beats[static_cast<size_t>(b)];
                int tn = 1, td = 1;
                nextTup(cur, tn, td);
                if (trySetBeatTiming(meas, b, cur.duration, cur.isDotted, tn, td, rejectReason))
                    anyChanged = true;
            }
        }
        selectionActive = false;
    } else if (cursor.measureIndex >= 0 && cursor.measureIndex < static_cast<int>(tr->measures.size())) {
        auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];
        if (cursor.beatIndex >= 0 && cursor.beatIndex < static_cast<int>(meas.beats.size())) {
            const auto& cur = meas.beats[static_cast<size_t>(cursor.beatIndex)];
            int tn = 1, td = 1;
            nextTup(cur, tn, td);
            anyChanged = trySetBeatTiming(meas, cursor.beatIndex, cur.duration, cur.isDotted, tn, td, rejectReason);
        }
    }

    if (anyChanged) {
        clampCursor();
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        refreshLayout();
    } else if (rejectReason.isNotEmpty() && onStatusHint) {
        onStatusHint(rejectReason);
    }
}

void TabScoreComponent::toggleTechniqueAtCursor(const juce::String& tech) {
    // Special Guitar Pro-style smart Tie (L):
    // - Works even on empty/rest cells! Searches backwards on the active string (crossing barlines)
    //   and automatically extends the previous note as a continuous tie chain right up to the cursor.
    // - On an already-tied note, toggles tie OFF cleanly.
    // - Across a multi-beat selection, ties/extends from the first beat (or preceding note) across the selection.
    if (tech == "tie") {
        auto* tr = getActiveTrack();
        if (!tr || tr->measures.empty()) return;

        auto findPreviousNoteOnString = [&](int startM, int startB, int strIdx,
                                            int& outM, int& outB, int& outFret) -> bool {
            int pm = startM;
            int pb = startB - 1;
            while (pm >= 0) {
                const auto& pMeas = tr->measures[static_cast<size_t>(pm)];
                if (pb < 0) {
                    --pm;
                    if (pm >= 0)
                        pb = static_cast<int>(tr->measures[static_cast<size_t>(pm)].beats.size()) - 1;
                    continue;
                }
                if (pb < static_cast<int>(pMeas.beats.size())) {
                    const auto& pBeat = pMeas.beats[static_cast<size_t>(pb)];
                    if (!pBeat.isRest) {
                        if (const auto* n = pBeat.findNoteOnString(strIdx)) {
                            if (!n->isDead) {
                                outM = pm;
                                outB = pb;
                                outFret = n->fret;
                                return true;
                            }
                        }
                    }
                }
                --pb;
            }
            return false;
        };

        auto fillTieSpan = [&](int fromM, int fromB, int toM, int toB, int strIdx, int fret) -> int {
            int filled = 0;
            int cm = fromM;
            int cb = fromB + 1;
            while (cm < static_cast<int>(tr->measures.size())) {
                auto& cMeas = tr->measures[static_cast<size_t>(cm)];
                if (cb >= static_cast<int>(cMeas.beats.size())) {
                    ++cm;
                    cb = 0;
                    continue;
                }
                if (cm > toM || (cm == toM && cb > toB))
                    break;
                auto& cBeat = cMeas.beats[static_cast<size_t>(cb)];
                auto& n = cBeat.setNote(strIdx, fret);
                n.isTied = true;
                n.isDead = false;
                ++filled;
                if (cm == toM && cb == toB)
                    break;
                ++cb;
            }
            return filled;
        };

        if (selectionActive) {
            BeatAddress selStart, selEnd;
            getNormalizedSelection(selStart, selEnd);

            std::vector<std::pair<int, int>> selCoords;
            for (int m = selStart.measureIndex; m <= selEnd.measureIndex && m < static_cast<int>(tr->measures.size()); ++m) {
                const auto& meas = tr->measures[static_cast<size_t>(m)];
                int b0 = (m == selStart.measureIndex) ? selStart.beatIndex : 0;
                int b1 = (m == selEnd.measureIndex) ? selEnd.beatIndex : static_cast<int>(meas.beats.size()) - 1;
                b0 = std::clamp(b0, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
                b1 = std::clamp(b1, 0, std::max(0, static_cast<int>(meas.beats.size()) - 1));
                for (int b = b0; b <= b1; ++b)
                    selCoords.emplace_back(m, b);
            }
            if (selCoords.empty()) return;

            // Check if selected continuation beats already have tied notes -> toggle OFF
            bool anyTied = false;
            for (size_t i = (selCoords.size() > 1 ? 1 : 0); i < selCoords.size(); ++i) {
                const auto& b = tr->measures[static_cast<size_t>(selCoords[i].first)].beats[static_cast<size_t>(selCoords[i].second)];
                for (const auto& n : b.notes)
                    if (n.isTied) { anyTied = true; break; }
                if (anyTied) break;
            }

            if (anyTied) {
                int untiedCount = 0;
                for (const auto& coord : selCoords) {
                    auto& b = tr->measures[static_cast<size_t>(coord.first)].beats[static_cast<size_t>(coord.second)];
                    for (auto& n : b.notes) {
                        if (n.isTied) { n.isTied = false; ++untiedCount; }
                    }
                }
                if (onStatusHint)
                    onStatusHint(i18n::tr("Tie removed from ", "Bağ (Tie) kaldırıldı: ")
                                 + juce::String(untiedCount) + i18n::tr(" notes.", " nota."));
            } else {
                const auto& firstCoord = selCoords.front();
                const auto& lastCoord = selCoords.back();
                const auto& firstBeat = tr->measures[static_cast<size_t>(firstCoord.first)].beats[static_cast<size_t>(firstCoord.second)];
                int totalFilled = 0;

                if (!firstBeat.isRest && !firstBeat.notes.empty() && selCoords.size() > 1) {
                    // Extend every note in the first selected beat across the entire selection!
                    auto originNotes = firstBeat.notes;
                    for (const auto& orig : originNotes) {
                        if (orig.isDead) continue;
                        totalFilled += fillTieSpan(firstCoord.first, firstCoord.second,
                                                   lastCoord.first, lastCoord.second,
                                                   orig.stringIndex, orig.fret);
                    }
                } else {
                    // Selection starts on empty/rest beat (or single beat): look backwards on active string
                    int srcM = 0, srcB = 0, srcFret = 0;
                    if (findPreviousNoteOnString(firstCoord.first, firstCoord.second, cursor.stringIndex, srcM, srcB, srcFret)) {
                        totalFilled = fillTieSpan(srcM, srcB, lastCoord.first, lastCoord.second, cursor.stringIndex, srcFret);
                    } else {
                        if (onStatusHint)
                            onStatusHint(i18n::tr("No previous note on this string to tie from.",
                                                  "Bu telde uzatılacak önceki nota bulunamadı."));
                        return;
                    }
                }

                if (totalFilled > 0 && onStatusHint) {
                    onStatusHint(i18n::tr("Extended tie across ", "Nota bağı (Tie) uzatıldı: ")
                                 + juce::String(totalFilled) + i18n::tr(" beat(s).", " vuruş."));
                }
            }

            if (onSongModified) onSongModified();
            if (onCursorMoved) onCursorMoved(cursor);
            repaint();
            return;
        }

        // Single-cursor smart L key
        auto* beat = getCursorBeat();
        if (!beat) return;
        if (auto* existing = beat->findNoteOnString(cursor.stringIndex)) {
            if (existing->isTied) {
                existing->isTied = false;
                if (onStatusHint)
                    onStatusHint(i18n::tr("Tie removed.", "Nota bağı (Tie) kaldırıldı."));
                if (onSongModified) onSongModified();
                if (onCursorMoved) onCursorMoved(cursor);
                repaint();
                return;
            }
        }

        // Either empty cell or untied note: find nearest previous note on this string (crossing measures) and extend to cursor!
        int srcM = 0, srcB = 0, srcFret = 0;
        if (!findPreviousNoteOnString(cursor.measureIndex, cursor.beatIndex, cursor.stringIndex, srcM, srcB, srcFret)) {
            if (onStatusHint)
                onStatusHint(i18n::tr("No previous note on this string to tie from.",
                                      "Bu telde uzatılacak önceki nota bulunamadı."));
            return;
        }

        int filled = fillTieSpan(srcM, srcB, cursor.measureIndex, cursor.beatIndex, cursor.stringIndex, srcFret);
        if (onStatusHint) {
            onStatusHint(i18n::tr("Extended fret ", "Perde ") + juce::String(srcFret)
                         + i18n::tr(" to Bar ", " Ölçü ") + juce::String(cursor.measureIndex + 1)
                         + i18n::tr(" (", " konumuna uzatıldı (") + juce::String(filled)
                         + i18n::tr(" tied beat(s)).", " bağlı vuruş)."));
        }
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        repaint();
        return;
    }

    // Collect target notes:
    // - If a multi-beat/measure selection is active: ALL notes across all selected beats
    //   (for H/P & Slide across >=2 non-rest beats, apply to beats [0 .. last-1] so consecutive notes connect cleanly without dangling past the selection!)
    // - Otherwise: the single note under the cursor
    std::vector<Note*> targets;

    if (selectionActive) {
        std::vector<Beat*> selectedNoteBeats;
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            if (!b.isRest && !b.notes.empty())
                selectedNoteBeats.push_back(&b);
        });

        bool isConnectorTech = (tech == "hopo" || tech == "slide");
        size_t limit = selectedNoteBeats.size();
        if (isConnectorTech && limit >= 2)
            limit -= 1; // Connect beat[0]->beat[1]->...->beat[last] cleanly inside the selection

        for (size_t i = 0; i < limit; ++i) {
            for (auto& n : selectedNoteBeats[i]->notes)
                targets.push_back(&n);
        }
    } else {
        auto* beat = getCursorBeat();
        if (!beat) return;
        auto* note = beat->findNoteOnString(cursor.stringIndex);
        if (!note) return;
        targets.push_back(note);
    }

    if (targets.empty()) return;

    const int nCount = static_cast<int>(targets.size());
    const bool isMulti = selectionActive && (nCount > 1);

    auto reportBool = [&](const char* enName, const char* trName, bool turnedOn) {
        if (!onStatusHint || !isMulti) return;
        if (turnedOn) {
            onStatusHint(i18n::tr(enName, trName) + i18n::tr(" applied to ", " uygulandı: ")
                         + juce::String(nCount) + i18n::tr(" notes.", " nota."));
        } else {
            onStatusHint(i18n::tr(enName, trName) + i18n::tr(" removed from ", " kaldırıldı: ")
                         + juce::String(nCount) + i18n::tr(" notes.", " nota."));
        }
    };

    if (tech == "bend_clear") {
        for (auto* n : targets) {
            n->bendType = BendType::None;
            n->bendSemitones = 0.0f;
        }
        if (onStatusHint)
            onStatusHint(isMulti
                ? (i18n::tr("Bend removed from ", "Bend kaldırıldı: ") + juce::String(nCount) + i18n::tr(" notes.", " nota."))
                : i18n::tr("Bend removed.", "Bend kaldırıldı."));
    } else if (tech == "bend") {
        // Uniform cycle based on the first target note
        BendType nextType = BendType::Bend;
        float nextSemi = 2.0f;
        juce::String hint;
        const Note* ref = targets.front();
        if (ref->bendType == BendType::None) {
            nextType = BendType::Bend; nextSemi = 2.0f;
            hint = i18n::tr("Bend: Full (1 step)  [B: cycle / Shift+B: remove]",
                            "Bend: Tam (1 ton)  [B: değiştir / Shift+B: kaldır]");
        } else if (ref->bendType == BendType::Bend && ref->bendSemitones >= 1.5f) {
            nextType = BendType::BendRelease; nextSemi = 2.0f;
            hint = i18n::tr("Bend: Full Bend & Release  [B: cycle / Shift+B: remove]",
                            "Bend: Tam Bend & Release  [B: değiştir / Shift+B: kaldır]");
        } else if (ref->bendType == BendType::BendRelease && ref->bendSemitones >= 1.5f) {
            nextType = BendType::Bend; nextSemi = 1.0f;
            hint = i18n::tr("Bend: Half (1/2 step)  [B: remove / Shift+B: remove]",
                            "Bend: Yarım (1/2 ton)  [B: kaldır / Shift+B: kaldır]");
        } else {
            nextType = BendType::None; nextSemi = 0.0f;
            hint = i18n::tr("Bend removed.", "Bend kaldırıldı.");
        }
        for (auto* n : targets) {
            n->bendType = nextType;
            n->bendSemitones = nextSemi;
        }
        if (onStatusHint) onStatusHint(hint);
    } else if (tech == "hopo") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->isHammerOnPullOff; });
        bool newState = !allOn;
        for (auto* n : targets) n->isHammerOnPullOff = newState;
        reportBool("Hammer-On / Pull-Off", "Hammer-On / Pull-Off", newState);
    } else if (tech == "slide") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->slideType != SlideType::None; });
        SlideType newSlide = allOn ? SlideType::None : SlideType::LegatoSlide;
        for (auto* n : targets) n->slideType = newSlide;
        reportBool("Slide", "Slide", !allOn);
    } else if (tech == "pm") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->isPalmMute; });
        bool newState = !allOn;
        for (auto* n : targets) n->isPalmMute = newState;
        reportBool("Palm Mute", "Palm Mute", newState);
    } else if (tech == "dead") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->isDead; });
        bool newState = !allOn;
        for (auto* n : targets) n->isDead = newState;
        reportBool("Dead Note (X)", "Dead Note (X)", newState);
    } else if (tech == "vibrato") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->isVibrato; });
        bool newState = !allOn;
        for (auto* n : targets) n->isVibrato = newState;
        reportBool("Vibrato", "Vibrato", newState);
    } else if (tech == "harmonic") {
        const Note* ref = targets.front();
        HarmonicType nextH = (ref->harmonicType == HarmonicType::None) ? HarmonicType::Natural
                           : ((ref->harmonicType == HarmonicType::Natural) ? HarmonicType::Pinch : HarmonicType::None);
        for (auto* n : targets) n->harmonicType = nextH;
        if (onStatusHint && isMulti) {
            juce::String lbl = (nextH == HarmonicType::Natural) ? i18n::tr("Natural Harmonic", "Doğal Harmonik")
                             : ((nextH == HarmonicType::Pinch) ? i18n::tr("Pinch Harmonic", "Pinch Harmonik")
                                                               : i18n::tr("Harmonic removed", "Harmonik kaldırıldı"));
            onStatusHint(lbl + " (" + juce::String(nCount) + i18n::tr(" notes).", " nota)."));
        }
    } else if (tech == "letring") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->isLetRing; });
        bool newState = !allOn;
        for (auto* n : targets) n->isLetRing = newState;
        reportBool("Let Ring", "Let Ring", newState);
    } else if (tech == "ghost") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->isGhost; });
        bool newState = !allOn;
        for (auto* n : targets) n->isGhost = newState;
        reportBool("Ghost Note", "Ghost Note", newState);
    } else if (tech == "accent") {
        bool allOn = std::all_of(targets.begin(), targets.end(), [](const Note* n) { return n->isAccent; });
        bool newState = !allOn;
        for (auto* n : targets) n->isAccent = newState;
        reportBool("Accent", "Vurgu (Accent)", newState);
    }

    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    repaint();
}

void TabScoreComponent::toggleDownstrumAtCursor() {
    if (selectionActive) {
        std::vector<Beat*> beats;
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            if (!b.isRest && !b.notes.empty()) beats.push_back(&b);
        });
        if (beats.empty()) return;
        bool allOn = std::all_of(beats.begin(), beats.end(), [](const Beat* b) { return b->downstroke; });
        bool newState = !allOn;
        for (auto* b : beats) {
            b->downstroke = newState;
            if (newState) b->upstroke = false;
        }
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        repaint();
        return;
    }

    auto* beat = getCursorBeat();
    if (!beat) return;
    beat->downstroke = !beat->downstroke;
    if (beat->downstroke)
        beat->upstroke = false;
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (beat->downstroke && onAuditionBeat)
        onAuditionBeat(cursor.trackIndex, *beat);
    repaint();
}

void TabScoreComponent::toggleUpstrumAtCursor() {
    if (selectionActive) {
        std::vector<Beat*> beats;
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            if (!b.isRest && !b.notes.empty()) beats.push_back(&b);
        });
        if (beats.empty()) return;
        bool allOn = std::all_of(beats.begin(), beats.end(), [](const Beat* b) { return b->upstroke; });
        bool newState = !allOn;
        for (auto* b : beats) {
            b->upstroke = newState;
            if (newState) b->downstroke = false;
        }
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        repaint();
        return;
    }

    auto* beat = getCursorBeat();
    if (!beat) return;
    beat->upstroke = !beat->upstroke;
    if (beat->upstroke)
        beat->downstroke = false;
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (beat->upstroke && onAuditionBeat)
        onAuditionBeat(cursor.trackIndex, *beat);
    repaint();
}

void TabScoreComponent::setStrumDurationAtCursor(int divisor) {
    divisor = std::clamp(divisor, 4, 128);
    Beat* auditionTarget = nullptr;

    if (selectionActive) {
        int count = 0;
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            if (!b.isRest && !b.notes.empty()) {
                b.strumDuration = divisor;
                if (!b.downstroke && !b.upstroke)
                    b.downstroke = true;
                if (!auditionTarget) auditionTarget = &b;
                count++;
            }
        });
        if (count == 0) return;
        if (onStatusHint)
            onStatusHint(i18n::tr("Strum duration set to 1/", "Strum süresi ayarlandı: 1/")
                         + juce::String(divisor) + " (" + juce::String(count) + i18n::tr(" beats).", " vuruş)."));
    } else if (auto* beat = getCursorBeat()) {
        beat->strumDuration = divisor;
        if (!beat->downstroke && !beat->upstroke && !beat->isRest && !beat->notes.empty())
            beat->downstroke = true;
        auditionTarget = beat;
        if (onStatusHint)
            onStatusHint(i18n::tr("Strum duration: 1/", "Strum süresi: 1/") + juce::String(divisor));
    } else {
        return;
    }

    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (auditionTarget && !auditionTarget->isRest && onAuditionBeat)
        onAuditionBeat(cursor.trackIndex, *auditionTarget);
    repaint();
}

void TabScoreComponent::setDynamicAtCursor(Dynamic dyn) {
    if (selectionActive) {
        bool anyChanged = false;
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            for (auto& n : b.notes) {
                n.dynamic = dyn;
                anyChanged = true;
            }
        });
        if (anyChanged) {
            if (onSongModified) onSongModified();
            if (onCursorMoved) onCursorMoved(cursor);
            repaint();
        }
        return;
    }

    auto* beat = getCursorBeat();
    if (!beat) return;
    if (auto* note = beat->findNoteOnString(cursor.stringIndex)) {
        note->dynamic = dyn;
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        repaint();
    }
}

void TabScoreComponent::applyChordAtCursor(const juce::String& chordName,
                                           const std::vector<int>& frets,
                                           bool writeNotes,
                                           bool showDiagram,
                                           bool addDownstrum,
                                           int strumDurationDiv) {
    auto* tr = getActiveTrack();
    if (!tr || tr->isPercussion) return;

    const int numStr = std::max(1, tr->getStringCount());
    const int maxFret = tr->fretCount;

    auto applyToBeat = [&](Beat& beat, bool attachHeader) {
        if (attachHeader) {
            beat.chordName = chordName.trim();
            if (showDiagram && !frets.empty())
                beat.chordDiagramFrets = frets;
            else
                beat.chordDiagramFrets.clear();
        }
        if (writeNotes && !frets.empty()) {
            beat.notes.clear();
            beat.isRest = true;
            for (int s = 0; s < numStr && s < static_cast<int>(frets.size()); ++s) {
                int f = frets[static_cast<size_t>(s)];
                if (f >= 0) {
                    beat.setNote(s, std::clamp(f, 0, maxFret));
                }
            }
            if (addDownstrum && !beat.notes.empty()) {
                beat.downstroke = true;
                beat.upstroke = false;
                beat.strumDuration = std::clamp(strumDurationDiv, 4, 128);
            }
        }
    };

    Beat* auditionTarget = nullptr;
    if (selectionActive) {
        bool firstBeat = true;
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            applyToBeat(b, firstBeat);
            if (firstBeat) auditionTarget = &b;
            firstBeat = false;
        });
    } else if (auto* beat = getCursorBeat()) {
        applyToBeat(*beat, true);
        auditionTarget = beat;
    }

    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (auditionTarget && !auditionTarget->isRest && onAuditionBeat)
        onAuditionBeat(cursor.trackIndex, *auditionTarget);
    refreshLayout();
}

void TabScoreComponent::clearChordAtCursor() {
    bool changed = false;
    if (selectionActive) {
        forEachSelectedBeat([&](Measure&, Beat& b, int, int) {
            if (b.chordName.isNotEmpty() || !b.chordDiagramFrets.empty()) {
                b.chordName.clear();
                b.chordDiagramFrets.clear();
                changed = true;
            }
        });
    } else if (auto* beat = getCursorBeat()) {
        if (beat->chordName.isNotEmpty() || !beat->chordDiagramFrets.empty()) {
            beat->chordName.clear();
            beat->chordDiagramFrets.clear();
            changed = true;
        }
    }
    if (changed) {
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        refreshLayout();
    }
}

void TabScoreComponent::insertBeatAfterCursor() {
    auto* tr = getActiveTrack();
    if (!tr || cursor.measureIndex >= static_cast<int>(tr->measures.size())) return;
    auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];

    const double rem = meas.getRemainingQuarters();
    if (rem >= 0.125 - kCapEps) {
        // Measure has free room -> insert a rest that fits without exceeding capacity
        Duration inheritDur = Duration::Quarter;
        if (cursor.beatIndex >= 0 && cursor.beatIndex < static_cast<int>(meas.beats.size()))
            inheritDur = meas.beats[static_cast<size_t>(cursor.beatIndex)].duration;

        double maxAllowed = std::min(4.0 / static_cast<double>(inheritDur), rem);
        Beat nb;
        nb.duration = largestStandardDurationFitting(maxAllowed);
        nb.isRest = true;
        int insertPos = std::clamp(cursor.beatIndex + 1, 0, static_cast<int>(meas.beats.size()));
        meas.beats.insert(meas.beats.begin() + insertPos, nb);
        cursor.beatIndex = insertPos;

        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        refreshLayout();
        return;
    }

    // Measure is already at full capacity: if cursor is on a splittable pure rest, split it in half
    if (cursor.beatIndex >= 0 && cursor.beatIndex < static_cast<int>(meas.beats.size())) {
        auto& cur = meas.beats[static_cast<size_t>(cursor.beatIndex)];
        if (isPureRestBeat(cur) && !cur.isDotted && cur.tupletNumerator == 1 && cur.duration != Duration::ThirtySecond) {
            static const Duration order[] = {
                Duration::Whole, Duration::Half, Duration::Quarter,
                Duration::Eighth, Duration::Sixteenth, Duration::ThirtySecond
            };
            int idx = 2;
            for (int i = 0; i < 6; ++i)
                if (order[i] == cur.duration) { idx = i; break; }
            Duration halfDur = order[std::min(idx + 1, 5)];
            cur.duration = halfDur;
            Beat nb;
            nb.duration = halfDur;
            nb.isRest = true;
            int insertPos = cursor.beatIndex + 1;
            meas.beats.insert(meas.beats.begin() + insertPos, nb);
            cursor.beatIndex = insertPos;

            if (onSongModified) onSongModified();
            if (onCursorMoved) onCursorMoved(cursor);
            refreshLayout();
            return;
        }
    }

    if (onStatusHint) {
        onStatusHint(i18n::tr("Measure full (", "Ölçü dolu (") + juce::String(meas.timeSigNumerator) + "/" +
                     juce::String(meas.timeSigDenominator) +
                     i18n::tr("): Cannot add more beats. Press '+' to shorten duration or move to next measure.",
                              "): Bu ölçüye daha fazla nota sığmıyor. '+' ile nota süresini kısaltın veya sonraki ölçüye geçin."));
    }
}

void TabScoreComponent::deleteBeatAtCursor() {
    auto* tr = getActiveTrack();
    if (!tr || cursor.measureIndex >= static_cast<int>(tr->measures.size())) return;
    auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];
    if (meas.beats.size() <= 1) {
        meas.beats[0].notes.clear();
        meas.beats[0].isRest = true;
    } else if (cursor.beatIndex < static_cast<int>(meas.beats.size())) {
        meas.beats.erase(meas.beats.begin() + cursor.beatIndex);
    }
    meas.normalizeToCapacity();
    clampCursor();
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    refreshLayout();
}

void TabScoreComponent::deleteCurrentMeasure() {
    auto* tr = getActiveTrack();
    if (!tr || !song || tr->measures.empty()) return;

    int delIdx = std::clamp(cursor.measureIndex, 0, static_cast<int>(tr->measures.size()) - 1);
    if (song->getMeasureCount() <= 1) {
        // Cannot have 0 measures: clear the single remaining measure cleanly
        for (auto& track : song->tracks) {
            if (!track.measures.empty()) {
                track.measures[0].beats.clear();
                track.measures[0].normalizeToCapacity();
            }
        }
        selectionActive = false;
        clampCursor();
        if (onSongModified) onSongModified();
        if (onCursorMoved) onCursorMoved(cursor);
        if (onStatusHint)
            onStatusHint(i18n::tr("At least 1 measure is required; Measure 1 was cleared.",
                                  "En az 1 ölçü gereklidir; 1. ölçü temizlendi."));
        refreshLayout();
        return;
    }

    song->deleteMeasureAt(delIdx);
    selectionActive = false;
    cursor.measureIndex = std::clamp(delIdx, 0, song->getMeasureCount() - 1);
    cursor.beatIndex = 0;
    clampCursor();
    if (onSongModified) onSongModified();
    if (onCursorMoved) onCursorMoved(cursor);
    if (onStatusHint)
        onStatusHint(i18n::tr("Measure ", "Ölçü ") + juce::String(delIdx + 1)
            + i18n::tr(" deleted completely (Ctrl+Z to undo).", " tamamen silindi (Geri almak için Ctrl+Z)."));
    refreshLayout();
}

bool TabScoreComponent::keyPressed(const juce::KeyPress& key) {
    auto* tr = getActiveTrack();
    if (!tr) return false;

    auto mods = key.getModifiers();
    bool ctrl = mods.isCommandDown();
    bool shift = mods.isShiftDown();
    bool alt = mods.isAltDown();
    int code = key.getKeyCode();
    auto ch = key.getTextCharacter();

    // Escape clears selection first (otherwise propagates to MainComponent MIDI Panic)
    if (code == juce::KeyPress::escapeKey) {
        if (selectionActive) {
            clearSelection();
            return true;
        }
        return false;
    }

    // Play / Stop (Guitar Pro: Space = Play/Pause, Ctrl+Space / Shift+Space = Stop)
    if (code == juce::KeyPress::spaceKey) {
        if ((ctrl || shift) && onStopPlay) onStopPlay();
        else if (onTogglePlay) onTogglePlay();
        return true;
    }

    // Standard Clipboard, Select All & Measure Delete (Ctrl+A / Ctrl+C / Ctrl+Shift+C / Ctrl+X / Ctrl+Shift+X / Ctrl+V)
    if (ctrl && !alt) {
        if (code == 'A' || code == 'a') { selectAll(); return true; }
        if (code == 'C' || code == 'c') {
            if (shift) copySelectionAllTracks();
            else copySelection();
            return true;
        }
        if (code == 'X' || code == 'x') {
            if (shift) deleteCurrentMeasure();
            else cutSelection();
            return true;
        }
        if (code == 'V' || code == 'v') { pasteAtCursor(); return true; }
        if (code == juce::KeyPress::insertKey && song) {
            int num = 4, den = 4;
            if (cursor.measureIndex >= 0 && cursor.measureIndex < static_cast<int>(tr->measures.size())) {
                num = tr->measures[static_cast<size_t>(cursor.measureIndex)].timeSigNumerator;
                den = tr->measures[static_cast<size_t>(cursor.measureIndex)].timeSigDenominator;
            }
            song->insertMeasureAt(cursor.measureIndex, num, den);
            selectionActive = false;
            if (onSongModified) onSongModified();
            refreshLayout();
            return true;
        }
        if (code == juce::KeyPress::deleteKey && song) {
            deleteCurrentMeasure();
            return true;
        }
        if (code == juce::KeyPress::backspaceKey) {
            deleteBeatAtCursor();
            return true;
        }
        if (code == juce::KeyPress::leftKey) {
            lastDigitEntered = -1;
            selectionActive = false;
            cursor.measureIndex = std::max(0, cursor.measureIndex - 1);
            cursor.beatIndex = 0;
            repaint();
            if (onCursorMoved) onCursorMoved(cursor);
            return true;
        }
        if (code == juce::KeyPress::rightKey) {
            lastDigitEntered = -1;
            selectionActive = false;
            if (cursor.measureIndex + 1 < static_cast<int>(tr->measures.size())) {
                cursor.measureIndex++;
                cursor.beatIndex = 0;
            }
            repaint();
            if (onCursorMoved) onCursorMoved(cursor);
            return true;
        }
        if (code == juce::KeyPress::homeKey) {
            selectionActive = false;
            cursor.measureIndex = 0;
            cursor.beatIndex = 0;
            repaint();
            if (onCursorMoved) onCursorMoved(cursor);
            return true;
        }
        if (code == juce::KeyPress::endKey) {
            selectionActive = false;
            cursor.measureIndex = std::max(0, static_cast<int>(tr->measures.size()) - 1);
            cursor.beatIndex = std::max(0, static_cast<int>(tr->measures[static_cast<size_t>(cursor.measureIndex)].beats.size()) - 1);
            repaint();
            if (onCursorMoved) onCursorMoved(cursor);
            return true;
        }
        if (code == 'D' || code == 'd') { toggleDownstrumAtCursor(); return true; }
        if (code == 'U' || code == 'u') { toggleUpstrumAtCursor(); return true; }
        // Let MainComponent handle Ctrl+Z, Ctrl+Y, Ctrl+S, Ctrl+O, Ctrl+N
        return false;
    }

    // Alt+Shift+Up / Alt+Shift+Down transposes selected note(s) +1 / -1 octave (+12 / -12 semitones)
    if (alt && shift && code == juce::KeyPress::upKey)   { transposeSelection(+12); return true; }
    if (alt && shift && code == juce::KeyPress::downKey) { transposeSelection(-12); return true; }

    // Guitar Pro: Alt+Up / Alt+Down shifts note to adjacent string keeping exact same pitch!
    if (alt && code == juce::KeyPress::upKey)   { shiftNoteString(-1); return true; }
    if (alt && code == juce::KeyPress::downKey) { shiftNoteString(+1); return true; }

    // Shift+Up / Shift+Down transposes fret +1 / -1 semitone
    if (shift && code == juce::KeyPress::upKey)   { transposeSelection(+1); return true; }
    if (shift && code == juce::KeyPress::downKey) { transposeSelection(-1); return true; }

    // Home / End (with optional Shift selection)
    if (code == juce::KeyPress::homeKey) {
        if (shift && !selectionActive) selectionAnchor = { cursor.measureIndex, cursor.beatIndex };
        cursor.beatIndex = 0;
        if (shift) { selectionActive = true; selectionEnd = { cursor.measureIndex, cursor.beatIndex }; }
        else selectionActive = false;
        repaint();
        if (onCursorMoved) onCursorMoved(cursor);
        return true;
    }
    if (code == juce::KeyPress::endKey) {
        if (shift && !selectionActive) selectionAnchor = { cursor.measureIndex, cursor.beatIndex };
        cursor.beatIndex = std::max(0, static_cast<int>(tr->measures[static_cast<size_t>(cursor.measureIndex)].beats.size()) - 1);
        if (shift) { selectionActive = true; selectionEnd = { cursor.measureIndex, cursor.beatIndex }; }
        else selectionActive = false;
        repaint();
        if (onCursorMoved) onCursorMoved(cursor);
        return true;
    }

    // String Up / Down navigation
    if (code == juce::KeyPress::upKey) {
        cursor.stringIndex = std::max(0, cursor.stringIndex - 1);
        lastDigitEntered = -1;
        repaint();
        if (onCursorMoved) onCursorMoved(cursor);
        return true;
    }
    if (code == juce::KeyPress::downKey) {
        cursor.stringIndex = std::min(tr->getStringCount() - 1, cursor.stringIndex + 1);
        lastDigitEntered = -1;
        repaint();
        if (onCursorMoved) onCursorMoved(cursor);
        return true;
    }

    // Beat Left / Right navigation (Shift+Left/Right expands multi-beat selection!)
    if (code == juce::KeyPress::leftKey) {
        lastDigitEntered = -1;
        if (shift && !selectionActive)
            selectionAnchor = { cursor.measureIndex, cursor.beatIndex };

        if (cursor.beatIndex > 0) {
            cursor.beatIndex--;
        } else if (cursor.measureIndex > 0) {
            cursor.measureIndex--;
            cursor.beatIndex = std::max(0, static_cast<int>(tr->measures[static_cast<size_t>(cursor.measureIndex)].beats.size()) - 1);
        }

        if (shift) {
            selectionActive = true;
            selectionEnd = { cursor.measureIndex, cursor.beatIndex };
        } else {
            selectionActive = false;
        }
        repaint();
        if (onCursorMoved) onCursorMoved(cursor);
        return true;
    }
    if (code == juce::KeyPress::rightKey || code == juce::KeyPress::tabKey) {
        lastDigitEntered = -1;
        if (shift && !selectionActive)
            selectionAnchor = { cursor.measureIndex, cursor.beatIndex };

        auto& meas = tr->measures[static_cast<size_t>(cursor.measureIndex)];
        if (cursor.beatIndex + 1 < static_cast<int>(meas.beats.size())) {
            cursor.beatIndex++;
        } else if (cursor.measureIndex + 1 < static_cast<int>(tr->measures.size())) {
            cursor.measureIndex++;
            cursor.beatIndex = 0;
        } else if (!shift && song) {
            // Guitar Pro style: pressing Right at the very end appends a new measure!
            song->appendMeasure(meas.timeSigNumerator, meas.timeSigDenominator);
            cursor.measureIndex++;
            cursor.beatIndex = 0;
            if (onSongModified) onSongModified();
            refreshLayout();
        }

        if (shift) {
            selectionActive = true;
            selectionEnd = { cursor.measureIndex, cursor.beatIndex };
        } else {
            selectionActive = false;
        }
        repaint();
        if (onCursorMoved) onCursorMoved(cursor);
        return true;
    }

    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) {
        deleteSelectionOrNote();
        return true;
    }
    if (code == juce::KeyPress::insertKey) {
        selectionActive = false;
        insertBeatAfterCursor();
        return true;
    }

    // Fret digits 0-9 (including Numpad 0-9)
    int digit = -1;
    if (ch >= '0' && ch <= '9') digit = ch - '0';
    else if (code >= juce::KeyPress::numberPad0 && code <= juce::KeyPress::numberPad9) digit = code - juce::KeyPress::numberPad0;

    if (digit >= 0 && !ctrl && !alt) {
        selectionActive = false;
        auto now = juce::Time::currentTimeMillis();
        if (tr->isPercussion) {
            // Guitar Pro style 2-digit GM Drum TAB numbers (27..87, e.g. 36 Kick, 38 Snare, 42 HH, 49 Crash)
            int val = digit;
            if (lastDigitEntered >= 2 && lastDigitEntered <= 8 && (now - lastDigitTimeMs) < 950) {
                int combined = lastDigitEntered * 10 + digit;
                if (combined >= 27 && combined <= 87) {
                    val = combined;
                    lastDigitEntered = -1;
                } else {
                    lastDigitEntered = (digit >= 2 && digit <= 8) ? digit : -1;
                }
            } else {
                lastDigitEntered = (digit >= 2 && digit <= 8) ? digit : -1;
            }
            lastDigitTimeMs = now;
            setFretAtCursor(val, false);
            if (onStatusHint && val < 27 && lastDigitEntered >= 2) {
                onStatusHint(i18n::tr("Drum TAB entry: type 2nd digit (e.g. 36 Kick, 38 Snare, 42 Hi-Hat, 49 Crash)...",
                                      "Davul TAB girişi: 2. rakamı yazın (ör. 36 Kick, 38 Trampet, 42 Hi-Hat, 49 Crash)..."));
            }
        } else {
            int fret = digit;
            if (lastDigitEntered >= 0 && (now - lastDigitTimeMs) < 650) {
                int combined = lastDigitEntered * 10 + digit;
                if (combined <= tr->fretCount) {
                    fret = combined;
                    lastDigitEntered = -1;
                } else {
                    lastDigitEntered = digit;
                }
            } else {
                lastDigitEntered = (digit >= 1 && digit <= 2) ? digit : -1;
            }
            lastDigitTimeMs = now;
            setFretAtCursor(fret, false);
        }
        return true;
    }

    // Duration & Technique Shortcuts:
    // '+' = Shorter (faster) note (Whole -> 1/2 -> 1/4 -> 1/8 -> 1/16 -> 1/32)
    // '-' = Longer note (1/32 -> 1/16 -> 1/8 -> 1/4 -> 1/2 -> Whole)
    if (ch == '+' || ch == '=' || code == juce::KeyPress::numberPadAdd) { stepDurationAtCursor(+1); return true; }
    if (ch == '-' || code == juce::KeyPress::numberPadSubtract) { stepDurationAtCursor(-1); return true; }
    if (ch == '.' || code == juce::KeyPress::numberPadDecimalPoint) { toggleDottedAtCursor(); return true; }
    if (ch == '/' || code == juce::KeyPress::numberPadDivide) { toggleTripletAtCursor(); return true; }

    if (ch == 'r' || ch == 'R') { toggleRestAtCursor(); return true; }
    if (ch == 'a' || ch == 'A') { if (onRequestChordDialog) onRequestChordDialog(); return true; } // GP: A = Chord Diagram!
    if (ch == 'c' || ch == 'C') { duplicateCurrentBeat(); return true; } // Guitar Pro quick repeat beat!
    if (ch == 'b' || ch == 'B') {
        toggleTechniqueAtCursor(shift ? "bend_clear" : "bend");
        return true;
    }
    if (ch == 'h' || ch == 'H') { toggleTechniqueAtCursor("hopo"); return true; }
    if (ch == 's' || ch == 'S') { toggleTechniqueAtCursor("slide"); return true; }
    if (ch == 'p' || ch == 'P') { toggleTechniqueAtCursor("pm"); return true; }
    if (ch == 'x' || ch == 'X') { toggleTechniqueAtCursor("dead"); return true; }
    if (ch == 'v' || ch == 'V') { toggleTechniqueAtCursor("vibrato"); return true; }
    if (ch == 'f' || ch == 'F' || ch == 'n' || ch == 'N') { toggleTechniqueAtCursor("harmonic"); return true; } // GP: F = Harmonic
    if (ch == 'l' || ch == 'L') { toggleTechniqueAtCursor("tie"); return true; }      // GP: L = Tie note
    if (ch == 'i' || ch == 'I') { toggleTechniqueAtCursor("letring"); return true; }  // GP: I = Let Ring
    if (ch == 'o' || ch == 'O' || ch == 'g' || ch == 'G') { toggleTechniqueAtCursor("ghost"); return true; } // GP: O = Ghost note
    if (ch == ';' || ch == '>') { toggleTechniqueAtCursor("accent"); return true; }   // Accent
    if (ch == 'd' || ch == 'D') { toggleDownstrumAtCursor(); return true; }           // Downstrum
    if (ch == 'u' || ch == 'U') { toggleUpstrumAtCursor(); return true; }             // Upstrum

    return false;
}

} // namespace notate
