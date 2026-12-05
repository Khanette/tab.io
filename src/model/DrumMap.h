#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <array>
#include <vector>

namespace notate {

enum class DrumCategory : int {
    Kick = 0,
    Snare,
    HiHat,
    Toms,
    Cymbals,
    Percussion
};

enum class DrumNoteHead : int {
    Normal = 0,    // Filled/open oval (Kick, Snare, Toms)
    Cross,         // X notehead (Hi-Hat, Crash, Ride, Side Stick)
    CircledCross,  // X inside circle (Open Hi-Hat)
    Diamond        // Diamond notehead (Ride Bell, Splash, Cowbell)
};

struct DrumPieceInfo {
    int midiNote;              // GM MIDI drum note = Guitar Pro TAB number (e.g. 36, 38, 42...)
    const char* shortName;     // Compact label
    const char* nameEn;        // English full name
    const char* nameTr;        // Turkish full name (UTF-8)
    DrumCategory category;
    int defaultLane;           // 0 = top tab line .. 5 = bottom tab line
    int staffRelStep;          // Diatonic half-steps from bottom staff line (0 = bottom line E4, 1 = F4 space, 8 = top line F5, 9 = G5 above, 10 = A5 ledger)
    DrumNoteHead noteHead;
};

// Complete General MIDI / Guitar Pro Drum Reference Table
inline const std::vector<DrumPieceInfo>& getGmDrumKitTable() {
    static const std::vector<DrumPieceInfo> kit = {
        // KICK (Lane 5 - bottom)
        { 36, "Kick",       "Bass Drum 1 (Kick)", "Bas Davul 1 (Kick)",      DrumCategory::Kick,       5,  1, DrumNoteHead::Normal },
        { 35, "Ac. Kick",   "Acoustic Bass Drum", "Akustik Bas Davul",       DrumCategory::Kick,       5,  0, DrumNoteHead::Normal },

        // SNARE (Lane 3)
        { 38, "Snare",      "Acoustic Snare",     "Akustik Trampet",         DrumCategory::Snare,      3,  5, DrumNoteHead::Normal },
        { 40, "El. Snare",  "Electric Snare",     "Elektro Trampet",         DrumCategory::Snare,      3,  5, DrumNoteHead::Normal },
        { 37, "Rim / XSt",  "Side Stick (Rim)",   "Side Stick (Kasnak)",     DrumCategory::Snare,      3,  5, DrumNoteHead::Cross },
        { 39, "Clap",       "Hand Clap",          "El Çırpma (Clap)",        DrumCategory::Snare,      3,  5, DrumNoteHead::Cross },

        // HI-HAT (Lane 1)
        { 42, "HH Closed",  "Closed Hi-Hat",      "Kapalı Hi-Hat",           DrumCategory::HiHat,      1,  9, DrumNoteHead::Cross },
        { 44, "HH Pedal",   "Pedal Hi-Hat",       "Pedal Hi-Hat",            DrumCategory::HiHat,      1, -1, DrumNoteHead::Cross },
        { 46, "HH Open",    "Open Hi-Hat",        "Açık Hi-Hat",             DrumCategory::HiHat,      1,  9, DrumNoteHead::CircledCross },

        // TOMS (Lane 2 = High/Mid, Lane 4 = Low/Floor)
        { 50, "High Tom",   "High Tom",           "Yüksek Tom (High)",       DrumCategory::Toms,       2,  7, DrumNoteHead::Normal },
        { 48, "Hi-Mid Tm",  "Hi-Mid Tom",         "Orta-Üst Tom (Hi-Mid)",   DrumCategory::Toms,       2,  6, DrumNoteHead::Normal },
        { 47, "Lo-Mid Tm",  "Low-Mid Tom",        "Orta-Alt Tom (Low-Mid)",  DrumCategory::Toms,       2,  4, DrumNoteHead::Normal },
        { 45, "Low Tom",    "Low Tom",            "Alçak Tom (Low)",         DrumCategory::Toms,       4,  3, DrumNoteHead::Normal },
        { 43, "Hi Floor",   "High Floor Tom",     "Üst Floor Tom",           DrumCategory::Toms,       4,  2, DrumNoteHead::Normal },
        { 41, "Lo Floor",   "Low Floor Tom",      "Alt Floor Tom",           DrumCategory::Toms,       4,  1, DrumNoteHead::Normal },

        // CYMBALS (Lane 0 - top)
        { 49, "Crash 1",    "Crash Cymbal 1",     "Crash Zil 1",             DrumCategory::Cymbals,    0, 10, DrumNoteHead::Cross },
        { 57, "Crash 2",    "Crash Cymbal 2",     "Crash Zil 2",             DrumCategory::Cymbals,    0, 11, DrumNoteHead::Cross },
        { 51, "Ride 1",     "Ride Cymbal 1",      "Ride Zil 1",              DrumCategory::Cymbals,    0,  8, DrumNoteHead::Cross },
        { 53, "Ride Bell",  "Ride Bell",          "Ride Zili Göbeği (Bell)", DrumCategory::Cymbals,    0,  8, DrumNoteHead::Diamond },
        { 55, "Splash",     "Splash Cymbal",      "Splash Zil",              DrumCategory::Cymbals,    0, 10, DrumNoteHead::Diamond },
        { 52, "China",      "Chinese Cymbal",     "China Zil",               DrumCategory::Cymbals,    0, 11, DrumNoteHead::Cross },

        // PERCUSSION (Lane 1)
        { 59, "Ride 2",     "Ride Cymbal 2",      "Ride Zil 2",              DrumCategory::Percussion, 0,  8, DrumNoteHead::Cross },
        { 54, "Tambourine", "Tambourine",         "Tef (Tambourine)",        DrumCategory::Percussion, 1,  7, DrumNoteHead::Diamond },
        { 56, "Cowbell",    "Cowbell",            "Çan (Cowbell)",           DrumCategory::Percussion, 1,  6, DrumNoteHead::Diamond },
        { 75, "Claves",     "Claves",             "Klaves (Claves)",         DrumCategory::Percussion, 1,  7, DrumNoteHead::Cross }
    };
    return kit;
}

inline const DrumPieceInfo* findDrumPieceByMidi(int midiNote) {
    for (const auto& d : getGmDrumKitTable()) {
        if (d.midiNote == midiNote)
            return &d;
    }
    return nullptr;
}

inline juce::Colour getDrumCategoryColour(DrumCategory cat) {
    switch (cat) {
        case DrumCategory::Kick:       return juce::Colour(0xffef4444); // Red
        case DrumCategory::Snare:      return juce::Colour(0xfff59e0b); // Amber
        case DrumCategory::HiHat:      return juce::Colour(0xff06b6d4); // Cyan
        case DrumCategory::Toms:       return juce::Colour(0xff3b82f6); // Blue
        case DrumCategory::Cymbals:    return juce::Colour(0xffeab308); // Gold
        case DrumCategory::Percussion: return juce::Colour(0xffa855f7); // Purple
    }
    return juce::Colour(0xff94a3b8);
}

inline const char* getDrumLaneLabel(int lane) {
    switch (lane) {
        case 0: return "CYM";
        case 1: return "HH";
        case 2: return "TMH";
        case 3: return "SNR";
        case 4: return "TML";
        case 5: return "KCK";
        default: return "DRM";
    }
}

} // namespace notate
