#pragma once

#include "TabModel.h"
#include <juce_core/juce_core.h>
#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace notate {

struct ScaleDefinition {
    const char* nameEn;
    const char* nameTr;
    uint16_t mask;       // 12-bit pitch-class mask relative to root (bit 0 = Root, bit 7 = P5, ...)
    int noteCount;       // Number of pitch classes in scale
    float commonPrior;   // Subtle tie-breaker favoring standard musical scales on identical coverage
    bool isMakam = false;// Dedicated Turkish Makam / Oud scale entry
};

struct ScaleMatch {
    int rootPc = 0;         // 0 = C .. 11 = B
    int scaleIndex = 0;     // Index into getScaleLibrary()
    double matchPercent = 0.0; // Exact percentage of notes in range that belong to this scale
    int inScaleNotes = 0;
    int totalNotes = 0;
    double score = 0.0;
};

inline constexpr uint16_t makeScaleMask(std::initializer_list<int> intervals) {
    uint16_t m = 0;
    for (int iv : intervals)
        m |= static_cast<uint16_t>(1u << ((iv % 12 + 12) % 12));
    return m;
}

inline const char* pitchClassNameSharp(int pc) {
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((pc % 12) + 12) % 12];
}

inline const char* pitchClassKeyDisplay(int pc) {
    static const char* names[12] = { "C", "C# / Db", "D", "D# / Eb", "E", "F", "F# / Gb", "G", "G# / Ab", "A", "A# / Bb", "B" };
    return names[((pc % 12) + 12) % 12];
}

inline const char* intervalShortLabel(int semitonesFromRoot) {
    static const char* labels[12] = { "R", "b2", "2", "b3", "3", "4", "b5", "5", "b6", "6", "b7", "7" };
    return labels[((semitonesFromRoot % 12) + 12) % 12];
}

inline const std::vector<ScaleDefinition>& getScaleLibrary() {
    static const std::vector<ScaleDefinition> scales = {
        // Core Diatonic & Modes
        { "Major (Ionian)",                "Majör (Ionian)",                 makeScaleMask({0,2,4,5,7,9,11}),         7, 1.00f },
        { "Natural Minor (Aeolian)",       "Doğal Minör (Nihavend)",         makeScaleMask({0,2,3,5,7,8,10}),         7, 1.00f },
        { "Minor Pentatonic",              "Minör Pentatonik",               makeScaleMask({0,3,5,7,10}),             5, 0.96f },
        { "Major Pentatonic",              "Majör Pentatonik",               makeScaleMask({0,2,4,7,9}),              5, 0.94f },
        { "Minor Blues",                   "Minör Blues",                    makeScaleMask({0,3,5,6,7,10}),           6, 0.92f },
        { "Major Blues",                   "Majör Blues",                    makeScaleMask({0,2,3,4,7,9}),            6, 0.88f },
        { "Dorian",                        "Dorian",                         makeScaleMask({0,2,3,5,7,9,10}),         7, 0.90f },
        { "Phrygian (Kurdi)",              "Phrygian (Kürdi)",               makeScaleMask({0,1,3,5,7,8,10}),         7, 0.88f },
        { "Lydian",                        "Lydian (Lidyen)",                makeScaleMask({0,2,4,6,7,9,11}),         7, 0.86f },
        { "Mixolydian",                    "Mixolydian (Miksolidyen)",       makeScaleMask({0,2,4,5,7,9,10}),         7, 0.90f },
        { "Locrian",                       "Locrian (Lokriyen)",             makeScaleMask({0,1,3,5,6,8,10}),         7, 0.72f },

        // Harmonic / Melodic Minor, Makam & Exotic
        { "Harmonic Minor",                "Armonik Minör",                  makeScaleMask({0,2,3,5,7,8,11}),         7, 0.93f },
        { "Phrygian Dominant (Hicaz)",     "Hicaz (Phrygian Dominant)",      makeScaleMask({0,1,4,5,7,8,10}),         7, 0.91f },
        { "Hicaz Humayun (M6)",            "Hicaz Hümayun / Uzzal (M6)",     makeScaleMask({0,1,4,5,7,9,10}),         7, 0.86f },
        { "Nikriz (Ukrainian Dorian)",     "Nikriz (Ukrayna Dorian)",        makeScaleMask({0,2,3,6,7,9,10}),         7, 0.84f },
        { "Melodic Minor",                 "Melodik Minör",                  makeScaleMask({0,2,3,5,7,9,11}),         7, 0.84f },
        { "Lydian Dominant",               "Lydian Dominant",                makeScaleMask({0,2,4,6,7,9,10}),         7, 0.76f },
        { "Altered (Super Locrian)",       "Altered (Super Locrian)",        makeScaleMask({0,1,3,4,6,8,10}),         7, 0.70f },
        { "Hungarian Minor (Gypsy)",       "Macar Minör (Gypsy)",            makeScaleMask({0,2,3,6,7,8,11}),         7, 0.80f },
        { "Double Harmonic (Hicazkar)",    "Hicazkar (Çift Armonik)",        makeScaleMask({0,1,4,5,7,8,11}),         7, 0.82f },
        { "Neapolitan Minor",              "Napoliten Minör",                makeScaleMask({0,1,3,5,7,8,11}),         7, 0.72f },

        // Symmetric & World (21..25)
        { "Whole Tone",                    "Tam Ton (Whole Tone)",           makeScaleMask({0,2,4,6,8,10}),           6, 0.68f, false },
        { "Diminished (Half-Whole)",       "Diminished (Yarım-Tam)",         makeScaleMask({0,1,3,4,6,7,9,10}),       8, 0.65f, false },
        { "Diminished (Whole-Half)",       "Diminished (Tam-Yarım)",         makeScaleMask({0,2,3,5,6,8,9,11}),       8, 0.65f, false },
        { "Hirajoshi (Japanese)",          "Hirajoshi (Japon)",              makeScaleMask({0,2,3,7,8}),              5, 0.74f, false },
        { "Chromatic (All 12 Notes)",      "Kromatik (Tüm 12 Nota)",         0x0FFFu,                                 12, 0.10f, false },

        // Turkish Makam / Oud Scales (26..38) — 12-TET fretless Oud & Makam reference library
        { "Hicaz (Makam — Humayun)",       "Hicaz (Hümayun / M6)",           makeScaleMask({0,1,4,5,7,9,10}),         7, 0.96f, true },
        { "Hicaz (Makam — Uzzal / b6)",    "Hicaz (Uzzal / b6)",             makeScaleMask({0,1,4,5,7,8,10}),         7, 0.98f, true },
        { "Hicazkar (Makam — Zirgule)",    "Hicazkar (Zirgüleli Hicaz)",     makeScaleMask({0,1,4,5,7,8,11}),         7, 0.94f, true },
        { "Nihavend (Makam — Natural)",    "Nihavend (Doğal / Buselik)",     makeScaleMask({0,2,3,5,7,8,10}),         7, 0.99f, true },
        { "Nihavend (Makam — Harmonic)",   "Nihavend (Yedenli / Armonik)",   makeScaleMask({0,2,3,5,7,8,11}),         7, 0.97f, true },
        { "Kurdi / Kurdilihicazkar",       "Kürdi / Kürdilihicazkar",        makeScaleMask({0,1,3,5,7,8,10}),         7, 0.95f, true },
        { "Huseyni / Ussak (12-TET)",      "Hüseyni / Uşşak (12-TET)",       makeScaleMask({0,2,3,5,7,9,10}),         7, 0.94f, true },
        { "Rast / Mahur (12-TET)",         "Rast / Mahur (12-TET)",          makeScaleMask({0,2,4,5,7,9,11}),         7, 0.96f, true },
        { "Saba (Makam — 12-TET)",         "Saba Makamı (12-TET)",           makeScaleMask({0,2,3,4,7,8,10}),         7, 0.90f, true },
        { "Huzzam (Makam — 12-TET)",       "Hüzzam Makamı (12-TET)",         makeScaleMask({0,1,3,4,7,8,10}),         7, 0.90f, true },
        { "Karcigar (Makam — 12-TET)",     "Karcığar Makamı (12-TET)",       makeScaleMask({0,2,3,5,6,9,10}),         7, 0.88f, true },
        { "Suzinak (Makam — 12-TET)",      "Suzinak Makamı (12-TET)",        makeScaleMask({0,2,4,5,7,8,11}),         7, 0.89f, true },
        { "Nikriz (Makam)",                "Nikriz Makamı",                  makeScaleMask({0,2,3,6,7,9,10}),         7, 0.88f, true }
    };
    return scales;
}

inline bool isPitchClassInScale(int pc, int rootPc, int scaleIndex) {
    const auto& scales = getScaleLibrary();
    if (scaleIndex < 0 || scaleIndex >= static_cast<int>(scales.size()))
        return false;
    int rel = ((pc - rootPc) % 12 + 12) % 12;
    return (scales[static_cast<size_t>(scaleIndex)].mask & (1u << rel)) != 0;
}

// Guitar Pro-style Scale Finder: analyzes notes across [startMeasure..endMeasure]
// and returns the top matching (Key, Scale) candidates ranked by accuracy & tonal gravity.
inline std::vector<ScaleMatch> findScalesInTrack(const Track& track,
                                                 int startMeasure,
                                                 int endMeasure,
                                                 int maxResults = 12) {
    std::vector<ScaleMatch> results;
    if (track.isPercussion || track.measures.empty())
        return results;

    int mStart = std::clamp(startMeasure, 0, static_cast<int>(track.measures.size()) - 1);
    int mEnd   = std::clamp(endMeasure, mStart, static_cast<int>(track.measures.size()) - 1);

    std::array<int, 12> pcCounts {};
    std::array<double, 12> pcWeights {};
    std::array<double, 12> bassWeights {};
    int totalNotes = 0;
    double totalWeight = 0.0;
    int firstBassPc = -1;
    int lastBassPc = -1;

    for (int m = mStart; m <= mEnd; ++m) {
        const auto& meas = track.measures[static_cast<size_t>(m)];
        for (size_t b = 0; b < meas.beats.size(); ++b) {
            const auto& beat = meas.beats[b];
            if (beat.isRest || beat.notes.empty())
                continue;

            double durW = std::clamp(beat.getQuarterLength(), 0.2, 4.0);
            double metricalW = (b == 0) ? 1.45 : 1.0;

            int lowestMidi = 999;
            int lowestPc = -1;

            for (const auto& note : beat.notes) {
                if (note.isDead || note.isTied) continue;
                int midi = track.getMidiNoteFor(note.stringIndex, note.fret);
                int pc = ((midi % 12) + 12) % 12;

                pcCounts[static_cast<size_t>(pc)]++;
                double w = durW * metricalW;
                pcWeights[static_cast<size_t>(pc)] += w;
                totalNotes++;
                totalWeight += w;

                if (midi < lowestMidi) {
                    lowestMidi = midi;
                    lowestPc = pc;
                }
            }

            if (lowestPc >= 0) {
                bassWeights[static_cast<size_t>(lowestPc)] += durW * (b == 0 ? 2.0 : 1.0);
                if (firstBassPc < 0) firstBassPc = lowestPc;
                lastBassPc = lowestPc;
            }
        }
    }

    if (totalNotes == 0 || totalWeight <= 1e-6)
        return results;

    int distinctPcs = 0;
    double maxBassW = 0.0;
    double maxPcW = 0.0;
    for (int i = 0; i < 12; ++i) {
        if (pcCounts[static_cast<size_t>(i)] > 0) distinctPcs++;
        maxBassW = std::max(maxBassW, bassWeights[static_cast<size_t>(i)]);
        maxPcW   = std::max(maxPcW, pcWeights[static_cast<size_t>(i)]);
    }

    const auto& scales = getScaleLibrary();
    // Exclude Chromatic (last item, noteCount == 12) from auto-detection
    for (int sIdx = 0; sIdx < static_cast<int>(scales.size()); ++sIdx) {
        const auto& sc = scales[static_cast<size_t>(sIdx)];
        if (sc.noteCount >= 12) continue;

        for (int root = 0; root < 12; ++root) {
            int inCount = 0;
            int usedScalePcs = 0;
            double inWeight = 0.0;
            double outWeight = 0.0;

            for (int pc = 0; pc < 12; ++pc) {
                int rel = (pc - root + 12) % 12;
                bool inSc = (sc.mask & (1u << rel)) != 0;
                if (inSc) {
                    inCount += pcCounts[static_cast<size_t>(pc)];
                    inWeight += pcWeights[static_cast<size_t>(pc)];
                    if (pcCounts[static_cast<size_t>(pc)] > 0)
                        usedScalePcs++;
                } else {
                    outWeight += pcWeights[static_cast<size_t>(pc)];
                }
            }

            if (inCount == 0) continue;

            double matchPct = 100.0 * static_cast<double>(inCount) / static_cast<double>(totalNotes);
            double weightedFit = inWeight / totalWeight;              // 0..1
            double outPenalty  = (outWeight / totalWeight) * 1.45;    // Strongly penalize out-of-scale notes

            // Scale parsimony / completeness:
            // Reward scales whose tones are actually used, avoid unnecessarily big 8-note scales when 5 or 7 fits!
            double fillRatio = static_cast<double>(usedScalePcs) / static_cast<double>(std::max(1, sc.noteCount));
            double sizeBonus = (sc.noteCount == 8) ? -0.08 : 0.0;

            // Tonic gravity: bass anchor, first/last bass cadence, root prominence, and 5th support
            double tonicScore = 0.0;
            if (maxBassW > 1e-6)
                tonicScore += 0.24 * (bassWeights[static_cast<size_t>(root)] / maxBassW);
            if (maxPcW > 1e-6)
                tonicScore += 0.14 * (pcWeights[static_cast<size_t>(root)] / maxPcW);
            if (root == firstBassPc) tonicScore += 0.12;
            if (root == lastBassPc)  tonicScore += 0.10;

            int fifthPc = (root + 7) % 12;
            if ((sc.mask & (1u << 7)) && pcCounts[static_cast<size_t>(fifthPc)] > 0)
                tonicScore += 0.06;

            // Require root itself to appear if we have more than 2 distinct notes (gentle penalty if root absent)
            if (distinctPcs >= 2 && pcCounts[static_cast<size_t>(root)] == 0)
                tonicScore -= 0.18;

            double makamBonus = track.isOud
                ? (sc.isMakam ? 0.14 : 0.0)
                : (sc.isMakam ? -0.06 : 0.0);

            double totalScore = weightedFit * 1.55
                              - outPenalty
                              + fillRatio * 0.24
                              + tonicScore
                              + static_cast<double>(sc.commonPrior) * 0.16
                              + sizeBonus
                              + makamBonus;

            results.push_back({ root, sIdx, matchPct, inCount, totalNotes, totalScore });
        }
    }

    std::sort(results.begin(), results.end(), [](const ScaleMatch& a, const ScaleMatch& b) {
        const int64_t ka = std::llround(a.score * 1e5);
        const int64_t kb = std::llround(b.score * 1e5);
        if (ka != kb)
            return ka > kb;
        return a.matchPercent > b.matchPercent;
    });

    // Deduplicate identical (root, pitch-mask) matches so Oud shows Makam names and Guitar shows Western names cleanly
    std::vector<ScaleMatch> uniqueResults;
    uniqueResults.reserve(static_cast<size_t>(std::max(1, maxResults)));
    for (const auto& r : results) {
        uint16_t rMask = scales[static_cast<size_t>(r.scaleIndex)].mask;
        bool dup = false;
        for (const auto& kept : uniqueResults) {
            if (kept.rootPc == r.rootPc && scales[static_cast<size_t>(kept.scaleIndex)].mask == rMask) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            uniqueResults.push_back(r);
            if (static_cast<int>(uniqueResults.size()) >= maxResults)
                break;
        }
    }
    return uniqueResults;
}

} // namespace notate
