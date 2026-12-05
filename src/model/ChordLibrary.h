#pragma once

#include "TabModel.h"
#include "ScaleLibrary.h"
#include <juce_core/juce_core.h>
#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace notate {

struct ChordQualityDef {
    const char* symbol;        // e.g. "", "m", "5", "7", "maj7", "m7", "sus4", "add9"
    const char* displayNameEn;
    const char* displayNameTr;
    uint16_t allowedMask;      // All chord tones (bit 0 = Root)
    uint16_t requiredMask;     // Essential tones that MUST be present (e.g. 5th can be omitted in 9ths)
    bool isPowerChord = false;
};

struct ChordVoicing {
    // One entry per string (index 0 = highest string .. N-1 = lowest string):
    // -1 = muted (X), 0 = open (O), 1..24 = fret number
    std::vector<int> frets;
    int baseFret = 1;          // Top fret shown on diagram (1 = open nut)
    int barreFret = 0;         // >0 if a clean barre applies on this fret
    double playabilityScore = 0.0;
};

struct DetectedChord {
    bool valid = false;
    int rootPc = 0;
    int qualityIndex = 0;
    int bassPc = -1; // -1 if root == bass
    juce::String name;
};

inline const std::vector<ChordQualityDef>& getChordQualities() {
    static const std::vector<ChordQualityDef> quals = {
        { "",       "Major",                "Majör",                  makeScaleMask({0, 4, 7}),         makeScaleMask({0, 4, 7}),    false },
        { "m",      "Minor (m)",            "Minör (m)",              makeScaleMask({0, 3, 7}),         makeScaleMask({0, 3, 7}),    false },
        { "5",      "Power Chord (5)",      "Power Chord (5)",        makeScaleMask({0, 7}),            makeScaleMask({0, 7}),       true  },
        { "7",      "Dominant 7 (7)",       "Dominant 7 (7)",         makeScaleMask({0, 4, 7, 10}),     makeScaleMask({0, 4, 10}),   false },
        { "maj7",   "Major 7 (maj7)",       "Majör 7 (maj7)",         makeScaleMask({0, 4, 7, 11}),     makeScaleMask({0, 4, 11}),   false },
        { "m7",     "Minor 7 (m7)",         "Minör 7 (m7)",           makeScaleMask({0, 3, 7, 10}),     makeScaleMask({0, 3, 10}),   false },
        { "mMaj7",  "Minor Maj7 (mMaj7)",   "Minör Maj7 (mMaj7)",     makeScaleMask({0, 3, 7, 11}),     makeScaleMask({0, 3, 11}),   false },
        { "sus2",   "Sus2",                 "Sus2",                   makeScaleMask({0, 2, 7}),         makeScaleMask({0, 2, 7}),    false },
        { "sus4",   "Sus4",                 "Sus4",                   makeScaleMask({0, 5, 7}),         makeScaleMask({0, 5, 7}),    false },
        { "7sus4",  "7sus4",                "7sus4",                  makeScaleMask({0, 5, 7, 10}),     makeScaleMask({0, 5, 10}),   false },
        { "add9",   "Add9",                 "Add9",                   makeScaleMask({0, 2, 4, 7}),      makeScaleMask({0, 2, 4}),    false },
        { "madd9",  "Minor Add9 (madd9)",   "Minör Add9 (madd9)",     makeScaleMask({0, 2, 3, 7}),      makeScaleMask({0, 2, 3}),    false },
        { "dim",    "Diminished (dim)",     "Eksik (dim)",            makeScaleMask({0, 3, 6}),         makeScaleMask({0, 3, 6}),    false },
        { "dim7",   "Diminished 7 (dim7)",  "Eksik 7 (dim7)",         makeScaleMask({0, 3, 6, 9}),      makeScaleMask({0, 3, 6, 9}), false },
        { "m7b5",   "Half-Dim (m7b5)",      "Yarı Eksik (m7b5)",      makeScaleMask({0, 3, 6, 10}),     makeScaleMask({0, 3, 6, 10}),false },
        { "aug",    "Augmented (aug)",      "Artık (aug)",            makeScaleMask({0, 4, 8}),         makeScaleMask({0, 4, 8}),    false },
        { "6",      "Major 6 (6)",          "Majör 6 (6)",            makeScaleMask({0, 4, 7, 9}),      makeScaleMask({0, 4, 9}),    false },
        { "m6",     "Minor 6 (m6)",         "Minör 6 (m6)",           makeScaleMask({0, 3, 7, 9}),      makeScaleMask({0, 3, 9}),    false },
        { "9",      "Dominant 9 (9)",       "Dominant 9 (9)",         makeScaleMask({0, 2, 4, 7, 10}),  makeScaleMask({0, 2, 4, 10}),false },
        { "maj9",   "Major 9 (maj9)",       "Majör 9 (maj9)",         makeScaleMask({0, 2, 4, 7, 11}),  makeScaleMask({0, 2, 4, 11}),false },
        { "m9",     "Minor 9 (m9)",         "Minör 9 (m9)",           makeScaleMask({0, 2, 3, 7, 10}),  makeScaleMask({0, 2, 3, 10}),false }
    };
    return quals;
}

inline juce::String formatChordName(int rootPc, int qualityIdx, int bassPc = -1) {
    const auto& quals = getChordQualities();
    int qi = std::clamp(qualityIdx, 0, static_cast<int>(quals.size()) - 1);
    juce::String name = juce::String(pitchClassNameSharp(rootPc)) + juce::String(quals[static_cast<size_t>(qi)].symbol);
    if (bassPc >= 0 && ((bassPc % 12 + 12) % 12) != ((rootPc % 12 + 12) % 12))
        name += "/" + juce::String(pitchClassNameSharp(bassPc));
    return name;
}

inline int computeDiagramBaseFret(const std::vector<int>& frets) {
    int minPos = 99;
    int maxPos = 0;
    for (int f : frets) {
        if (f > 0) {
            minPos = std::min(minPos, f);
            maxPos = std::max(maxPos, f);
        }
    }
    if (minPos == 99 || maxPos <= 4)
        return 1;
    return minPos;
}

inline int detectBarreFret(const std::vector<int>& frets) {
    int minPos = 99;
    int countAtMin = 0;
    bool hasOpen = false;
    for (int f : frets) {
        if (f == 0) hasOpen = true;
        else if (f > 0) {
            if (f < minPos) { minPos = f; countAtMin = 1; }
            else if (f == minPos) { countAtMin++; }
        }
    }
    if (!hasOpen && minPos >= 1 && minPos < 99 && countAtMin >= 3)
        return minPos;
    return 0;
}

// Generates ergonomically ranked, tuning-aware guitar/bass chord voicings (open CAGED + barre + movable shapes)
inline std::vector<ChordVoicing> generateChordVoicings(const Track& track,
                                                       int rootPc,
                                                       int qualityIdx,
                                                       int bassPc = -1,
                                                       int maxResults = 12) {
    std::vector<ChordVoicing> results;
    if (track.isPercussion || track.stringTuning.empty())
        return results;

    const auto& quals = getChordQualities();
    const auto& q = quals[static_cast<size_t>(std::clamp(qualityIdx, 0, static_cast<int>(quals.size()) - 1))];
    const int numStr = static_cast<int>(track.stringTuning.size());
    const int maxFret = std::clamp(track.fretCount, 12, 24);
    const int targetBassPc = (bassPc >= 0) ? ((bassPc % 12 + 12) % 12) : ((rootPc % 12 + 12) % 12);

    uint16_t allowedMask = q.allowedMask;
    // Allow slash bass pitch class even if it is an inversion or non-chord pedal tone
    int bassRel = (targetBassPc - rootPc + 12) % 12;
    allowedMask |= static_cast<uint16_t>(1u << bassRel);

    auto openPc = [&](int s) -> int {
        int midi = track.stringTuning[static_cast<size_t>(s)] + track.capo;
        return ((midi % 12) + 12) % 12;
    };

    // Helper: evaluate & record a candidate voicing
    auto considerVoicing = [&](const std::vector<int>& frets) {
        int playedCount = 0;
        int minPosFret = 99;
        int maxPosFret = 0;
        int openCount = 0;
        int lowestString = -1; // highest index = lowest pitched string
        int highestString = 99;
        uint16_t coveredMask = 0;

        for (int s = 0; s < numStr; ++s) {
            int f = frets[static_cast<size_t>(s)];
            if (f < 0) continue;
            playedCount++;
            lowestString = std::max(lowestString, s);
            highestString = std::min(highestString, s);
            if (f == 0) openCount++;
            else {
                minPosFret = std::min(minPosFret, f);
                maxPosFret = std::max(maxPosFret, f);
            }
            int pc = (openPc(s) + f) % 12;
            int rel = (pc - rootPc + 12) % 12;
            if ((allowedMask & (1u << rel)) == 0) return;
            coveredMask |= static_cast<uint16_t>(1u << rel);
        }

        if (playedCount < (q.isPowerChord ? 2 : std::min(3, numStr))) return;
        if (lowestString < 0) return;

        // Lowest sounded string must match targetBassPc
        int lowestPc = (openPc(lowestString) + frets[static_cast<size_t>(lowestString)]) % 12;
        if (lowestPc != targetBassPc) return;

        // All required chord tones must be present
        if ((coveredMask & q.requiredMask) != q.requiredMask) return;

        // Check hand span (max 3 frets between lowest and highest fretted fingers, or 4 if open/low)
        int span = (minPosFret < 99) ? (maxPosFret - minPosFret) : 0;
        if (span > 4) return;

        // Count internal muted strings (between highest and lowest sounded string)
        int internalMutes = 0;
        for (int s = highestString; s <= lowestString; ++s)
            if (frets[static_cast<size_t>(s)] < 0) internalMutes++;
        if (internalMutes > 1) return;
        if (q.isPowerChord && (internalMutes > 0 || playedCount > 3)) return;

        // Count distinct finger positions (non-open frets above minimum barre fret)
        int barreF = detectBarreFret(frets);
        int fingersNeeded = 0;
        for (int s = 0; s < numStr; ++s) {
            int f = frets[static_cast<size_t>(s)];
            if (f > 0 && f != barreF) fingersNeeded++;
        }
        if (barreF > 0) fingersNeeded += 1;
        if (fingersNeeded > 4) return;

        // Deduplicate exact fret arrays
        for (const auto& existing : results) {
            if (existing.frets == frets) return;
        }

        // Playability & musicality score (higher = better)
        double score = 0.0;
        int avgFret = (minPosFret < 99) ? minPosFret : 0;
        score += 36.0 - static_cast<double>(avgFret) * 2.1; // Prefer lower neck positions first
        score += static_cast<double>(openCount) * 6.5;      // Open CAGED voicings shine!
        score += static_cast<double>(playedCount) * (q.isPowerChord ? 4.0 : 5.2);
        score -= static_cast<double>(span) * 3.8;
        score -= static_cast<double>(internalMutes) * 14.0;
        if (q.isPowerChord && playedCount == 3) score += 8.0; // Root-5th-Octave power chord!
        if (q.isPowerChord && highestString >= 2 && lowestString >= numStr - 2) score += 6.0;
        if ((coveredMask & q.allowedMask) == q.allowedMask) score += 9.0; // All tones including 5th!
        if (openCount == 0 && barreF > 0) score += 3.5;     // Clean movable barre shapes!

        ChordVoicing v;
        v.frets = frets;
        v.baseFret = computeDiagramBaseFret(frets);
        v.barreFret = barreF;
        v.playabilityScore = score;
        results.push_back(std::move(v));
    };

    // Power chord fast dedicated generator (Root + 5th + optional Octave on adjacent 2-3 strings)
    if (q.isPowerChord) {
        for (int bassStr = numStr - 1; bassStr >= 1; --bassStr) {
            for (int f = 0; f <= std::min(14, maxFret - 2); ++f) {
                if ((openPc(bassStr) + f) % 12 != targetBassPc) continue;

                // 2-string power chord
                std::vector<int> v2(static_cast<size_t>(numStr), -1);
                v2[static_cast<size_t>(bassStr)] = f;
                int f5 = -1;
                for (int cand = std::max(0, f - 1); cand <= std::min(maxFret, f + 3); ++cand) {
                    if ((openPc(bassStr - 1) + cand) % 12 == (rootPc + 7) % 12) { f5 = cand; break; }
                }
                if (f5 >= 0) {
                    v2[static_cast<size_t>(bassStr - 1)] = f5;
                    considerVoicing(v2);

                    // 3-string power chord (Root + 5th + Octave)
                    if (bassStr >= 2) {
                        std::vector<int> v3 = v2;
                        for (int cand = std::max(0, f - 1); cand <= std::min(maxFret, f + 3); ++cand) {
                            if ((openPc(bassStr - 2) + cand) % 12 == rootPc) {
                                v3[static_cast<size_t>(bassStr - 2)] = cand;
                                considerVoicing(v3);
                                break;
                            }
                        }
                    }
                }
            }
        }
    } else {
        // General CAGED + Movable Voicing Search across open & movable fret windows
        // Window w == 0 allows open strings (0..4); w >= 1 searches barre/movable window [w .. w+3]
        int maxWindow = std::min(12, maxFret - 3);
        for (int w = 0; w <= maxWindow; ++w) {
            int fLo = (w == 0) ? 0 : w;
            int fHi = (w == 0) ? 4 : std::min(maxFret, w + 3);

            // Precompute valid fret options per string in this window (closest chord tone(s) + mute)
            std::vector<std::vector<int>> strOpts(static_cast<size_t>(numStr));
            for (int s = 0; s < numStr; ++s) {
                for (int f = fLo; f <= fHi; ++f) {
                    int pc = (openPc(s) + f) % 12;
                    int rel = (pc - rootPc + 12) % 12;
                    if ((allowedMask & (1u << rel)) != 0)
                        strOpts[static_cast<size_t>(s)].push_back(f);
                }
                if (w == 0) {
                    // Already includes 0 in [0..4]
                }
                strOpts[static_cast<size_t>(s)].push_back(-1); // Allow muted string
            }

            // Try each possible bass string (lowest sounded string: N-1, N-2, N-3)
            int minBassStr = std::max(2, numStr - 3);
            for (int bassStr = numStr - 1; bassStr >= minBassStr; --bassStr) {
                // Find bass fret on bassStr matching targetBassPc
                for (int bf : strOpts[static_cast<size_t>(bassStr)]) {
                    if (bf < 0) continue;
                    if ((openPc(bassStr) + bf) % 12 != targetBassPc) continue;

                    std::vector<int> cur(static_cast<size_t>(numStr), -1);
                    cur[static_cast<size_t>(bassStr)] = bf;

                    // Recursive pick on upper strings (bassStr-1 down to 0)
                    std::function<void(int, int)> dfs = [&](int s, int mutesSoFar) {
                        if (s < 0) {
                            considerVoicing(cur);
                            return;
                        }
                        for (int f : strOpts[static_cast<size_t>(s)]) {
                            if (f < 0) {
                                // Only allow mute on outermost top string (s == 0) or max 1 internal mute
                                if (s > 0 && mutesSoFar >= 1) continue;
                                cur[static_cast<size_t>(s)] = -1;
                                dfs(s - 1, s > 0 ? mutesSoFar + 1 : mutesSoFar);
                            } else {
                                cur[static_cast<size_t>(s)] = f;
                                dfs(s - 1, mutesSoFar);
                            }
                        }
                    };
                    dfs(bassStr - 1, 0);
                }
            }
        }
    }

    // Sort best voicings first and prune overly similar duplicates in same position
    std::sort(results.begin(), results.end(), [](const ChordVoicing& a, const ChordVoicing& b) {
        return a.playabilityScore > b.playabilityScore;
    });

    std::vector<ChordVoicing> diverse;
    for (const auto& v : results) {
        // Keep diverse voicings across neck positions (avoid 5 nearly-identical muted variants at same baseFret)
        int sameBaseCount = 0;
        for (const auto& d : diverse) {
            if (d.baseFret == v.baseFret) sameBaseCount++;
        }
        if (sameBaseCount >= 3 && diverse.size() >= 4)
            continue;
        diverse.push_back(v);
        if (static_cast<int>(diverse.size()) >= maxResults)
            break;
    }

    return diverse;
}

// Detects the best matching chord from a set of frets on a Track
inline DetectedChord detectChordFromFrets(const Track& track, const std::vector<int>& frets) {
    DetectedChord best;
    if (track.isPercussion || track.stringTuning.empty())
        return best;

    int numStr = std::min(static_cast<int>(track.stringTuning.size()), static_cast<int>(frets.size()));
    uint16_t pitchMask = 0;
    int lowestMidi = 999;
    int lowestPc = -1;
    int noteCount = 0;

    for (int s = 0; s < numStr; ++s) {
        int f = frets[static_cast<size_t>(s)];
        if (f < 0) continue;
        int midi = track.getMidiNoteFor(s, f);
        int pc = ((midi % 12) + 12) % 12;
        pitchMask |= static_cast<uint16_t>(1u << pc);
        if (midi < lowestMidi) {
            lowestMidi = midi;
            lowestPc = pc;
        }
        noteCount++;
    }

    if (noteCount < 2 || lowestPc < 0)
        return best;

    const auto& quals = getChordQualities();
    double bestScore = -1e9;

    for (int root = 0; root < 12; ++root) {
        // Rotate pitchMask relative to root
        uint16_t relMask = 0;
        for (int pc = 0; pc < 12; ++pc) {
            if ((pitchMask & (1u << pc)) != 0)
                relMask |= static_cast<uint16_t>(1u << ((pc - root + 12) % 12));
        }

        for (int qi = 0; qi < static_cast<int>(quals.size()); ++qi) {
            const auto& q = quals[static_cast<size_t>(qi)];
            // Must contain all required tones and NO out-of-chord tones
            if ((relMask & q.requiredMask) != q.requiredMask) continue;
            if ((relMask & ~q.allowedMask) != 0) continue;

            double sc = 100.0;
            if (root == lowestPc) sc += 30.0; // Root position strongly preferred over slash inversion!
            if (relMask == q.allowedMask) sc += 12.0; // Complete voicing
            sc -= static_cast<double>(qi) * 0.45;     // Prefer simpler standard chord names on ties
            if (sc > bestScore) {
                bestScore = sc;
                best.valid = true;
                best.rootPc = root;
                best.qualityIndex = qi;
                best.bassPc = (root == lowestPc) ? -1 : lowestPc;
                best.name = formatChordName(root, qi, best.bassPc);
            }
        }
    }

    return best;
}

inline DetectedChord detectChordFromBeat(const Track& track, const Beat& beat) {
    if (track.isPercussion || beat.isRest || beat.notes.empty())
        return {};
    std::vector<int> frets(static_cast<size_t>(track.getStringCount()), -1);
    for (const auto& n : beat.notes) {
        if (!n.isDead && n.stringIndex >= 0 && n.stringIndex < track.getStringCount())
            frets[static_cast<size_t>(n.stringIndex)] = n.fret;
    }
    return detectChordFromFrets(track, frets);
}

} // namespace notate
