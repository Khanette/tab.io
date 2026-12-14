#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <array>
#include <map>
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

struct DrumMidiPreset {
    juce::String id;
    juce::String nameEn;
    juce::String nameTr;
    juce::String hintEn;
    juce::String hintTr;
    std::map<int, int> gmToOutNote; // Empty or identity = standard General MIDI
};

inline const std::vector<DrumMidiPreset>& getDrumMidiPresets() {
    static const std::vector<DrumMidiPreset> presets = {
        {
            "gm_standard",
            "General MIDI (Standard - Default)",
            "General MIDI (Standart - Varsayilan)",
            "Standard GM drum register (Kick=36 C1, Snare=38 D1, HH Closed=42 F#1, Crash=49 C#2). Works with GM kits and GGD when GGD Mapping is set to 'GM'.",
            "Standart GM davul register'i (Kick=36 C1, Snare=38 D1, HH Kapali=42 F#1, Crash=49 C#2). Standart GM kitler ve GGD 'GM' harita moduyla birebir uyumludur.",
            {} // Identity (GM -> GM)
        },
        {
            "ggd_native",
            "GetGood Drums (GGD Native - Invasion / P4 / Halpern)",
            "GetGood Drums (GGD Native - Invasion / P4 / Halpern)",
            "Native GetGood Drums Kontakt mapping (Kick=24 C0, Snare=26 D0, Sidestick=30 F#0, Toms=33..38, HH Closed=43 G1, HH Open=46, HH Pedal=48 C2, Crash L/R=52/54, Ride=62/61, China=65, Splash=73).",
            "GetGood Drums Kontakt yerel haritasi (Kick=24 C0, Snare=26 D0, Sidestick=30 F#0, Tomlar=33..38, HH Kapali=43 G1, HH Acik=46, HH Pedal=48 C2, Crash L/R=52/54, Ride=62/61, China=65, Splash=73).",
            {
                { 36, 24 }, // Kick -> C0 (24)
                { 35, 24 }, // Ac. Kick -> C0 (24)
                { 38, 26 }, // Snare -> D0 (26)
                { 40, 27 }, // El. Snare -> D#0 (27 Snare Flam)
                { 37, 30 }, // Side Stick -> F#0 (30 Snare Sidestick/Click)
                { 39, 28 }, // Clap -> E0 (28 Snare Ruff)
                { 50, 33 }, // High Tom -> A0 (33 Rack Tom 1)
                { 48, 34 }, // Hi-Mid Tom -> A#0 (34 Rack Tom 2)
                { 47, 35 }, // Low-Mid Tom -> B0 (35 Rack Tom 3)
                { 45, 36 }, // Low Tom -> C1 (36 Floor Tom 1)
                { 43, 37 }, // High Floor Tom -> C#1 (37 Floor Tom 2)
                { 41, 38 }, // Low Floor Tom -> D1 (38 Floor Tom 3)
                { 42, 43 }, // Closed Hi-Hat -> G1 (43 HH Tip Closed)
                { 44, 48 }, // Pedal Hi-Hat -> C2 (48 HH Pedal Close)
                { 46, 46 }, // Open Hi-Hat -> A#1 (46 HH Open 2)
                { 49, 52 }, // Crash 1 -> E2 (52 Main Crash Left)
                { 57, 54 }, // Crash 2 -> F#2 (54 Main Crash Right)
                { 51, 62 }, // Ride 1 -> D3 (62 Ride Bow)
                { 53, 61 }, // Ride Bell -> C#3 (61 Ride Bell)
                { 59, 63 }, // Ride 2 -> D#3 (63 Ride Edge)
                { 52, 65 }, // China -> F3 (65 China Left)
                { 55, 73 }, // Splash -> C#4 (73 Splash Left)
                { 54, 73 }, // Tambourine -> C#4 (73 Splash Left)
                { 56, 75 }, // Cowbell -> D#4 (75 Splash Right)
                { 75, 30 }  // Claves -> F#0 (30 Stick Click)
            }
        },
        {
            "ggd_mm_okw",
            "GetGood Drums (GGD Modern & Massive / OKW)",
            "GetGood Drums (GGD Modern & Massive / OKW)",
            "GetGood Drums Modern & Massive / One Kit Wonder layout (Kick=24 C0, Snare=26 D0, HH Tight=41 F1, HH Open=46, HH Pedal=48 C2, Crash L/R=52/54, Splash=56 G#2, Ride=62/61, China=65).",
            "GetGood Drums Modern & Massive / One Kit Wonder dizilimi (Kick=24 C0, Snare=26 D0, HH Sik=41 F1, HH Acik=46, HH Pedal=48 C2, Crash L/R=52/54, Splash=56 G#2, Ride=62/61, China=65).",
            {
                { 36, 24 }, // Kick -> C0 (24)
                { 35, 24 }, // Ac. Kick -> C0 (24)
                { 38, 26 }, // Snare -> D0 (26)
                { 40, 27 }, // El. Snare -> D#0 (27 Snare Flam)
                { 37, 30 }, // Side Stick -> F#0 (30 Sidestick)
                { 39, 28 }, // Clap -> E0 (28 Snare Ruff)
                { 50, 33 }, // High Tom -> A0 (33 Rack Tom 1)
                { 48, 34 }, // Hi-Mid Tom -> A#0 (34 Rack Tom 2)
                { 47, 35 }, // Low-Mid Tom -> B0 (35 Rack Tom 3)
                { 45, 36 }, // Low Tom -> C1 (36 Floor Tom 1)
                { 43, 37 }, // High Floor Tom -> C#1 (37 Floor Tom 2)
                { 41, 38 }, // Low Floor Tom -> D1 (38 Floor Tom 3)
                { 42, 41 }, // Closed Hi-Hat -> F1 (41 HH Tight Tip)
                { 44, 48 }, // Pedal Hi-Hat -> C2 (48 HH Pedal)
                { 46, 46 }, // Open Hi-Hat -> A#1 (46 HH Open)
                { 49, 52 }, // Crash 1 -> E2 (52 Crash Left)
                { 57, 54 }, // Crash 2 -> F#2 (54 Crash Right)
                { 51, 62 }, // Ride 1 -> D3 (62 Ride Bow)
                { 53, 61 }, // Ride Bell -> C#3 (61 Ride Bell)
                { 59, 63 }, // Ride 2 -> D#3 (63 Ride Edge)
                { 52, 65 }, // China -> F3 (65 China)
                { 55, 56 }, // Splash -> G#2 (56 Splash)
                { 54, 56 }, // Tambourine -> G#2 (56)
                { 56, 56 }, // Cowbell -> G#2 (56)
                { 75, 30 }  // Claves -> F#0 (30)
            }
        },
        {
            "soundblind_counterkit",
            "Soundblind Drums Counterkit (Kyle Brownlee)",
            "Soundblind Drums Counterkit (Kyle Brownlee)",
            "Soundblind Counterkit native mapping (Kick=36 C1, Snare=39 D#1, Rimshot=40 E1, Rack Tom=45 A1, Floor Tom=43 G1, HH Closed Tip=62 D3, HH Pedal=63 D#3, HH Open=60 C3, Crash=49/57, Ride=51/53, MegaBell=55/56, China=52).",
            "Soundblind Counterkit yerel haritasi (Kick=36 C1, Snare=39 D#1, Rimshot=40 E1, Rack Tom=45 A1, Floor Tom=43 G1, HH Kapali=62 D3, HH Pedal=63 D#3, HH Acik=60 C3, Crash=49/57, Ride=51/53, MegaBell=55/56, China=52).",
            {
                { 36, 36 }, // Kick -> C1 (36)
                { 35, 36 }, // Ac. Kick -> C1 (36)
                { 38, 39 }, // Snare -> D#1 (39)
                { 40, 40 }, // El. Snare -> E1 (40 Snare Rimshot)
                { 37, 40 }, // Side Stick -> E1 (40 Snare Rimshot)
                { 39, 39 }, // Clap -> D#1 (39 Snare)
                { 42, 62 }, // Closed Hi-Hat -> D3 (62 HH Closed Tip)
                { 44, 63 }, // Pedal Hi-Hat -> D#3 (63 HH Pedal)
                { 46, 60 }, // Open Hi-Hat -> C3 (60 HH Open 3)
                { 50, 45 }, // High Tom -> A1 (45 Rack Tom 1)
                { 48, 45 }, // Hi-Mid Tom -> A1 (45 Rack Tom 1)
                { 47, 45 }, // Low-Mid Tom -> A1 (45 Rack Tom 1)
                { 45, 43 }, // Low Tom -> G1 (43 Floor Tom 1)
                { 43, 43 }, // High Floor Tom -> G1 (43 Floor Tom 1)
                { 41, 43 }, // Low Floor Tom -> G1 (43 Floor Tom 1)
                { 49, 49 }, // Crash 1 -> C#2 (49)
                { 57, 57 }, // Crash 2 -> A2 (57)
                { 51, 51 }, // Ride 1 -> D#2 (51)
                { 53, 53 }, // Ride Bell -> F2 (53)
                { 59, 55 }, // Ride 2 -> G2 (55 Ride 2 / MegaBell)
                { 52, 52 }, // China -> E2 (52 China 1)
                { 55, 56 }, // Splash -> G#2 (56 Ride 2 Bell / MegaBell Bell)
                { 54, 61 }, // Tambourine -> C#3 (61 HH Closed Edge)
                { 56, 56 }, // Cowbell -> G#2 (56 Ride 2 Bell / MegaBell Bell)
                { 75, 40 }  // Claves -> E1 (40 Snare Rimshot)
            }
        },
        {
            "mixwave_gojira",
            "MixWave: Gojira - Mario Duplantier (I & II)",
            "MixWave: Gojira - Mario Duplantier (I & II)",
            "MixWave Gojira Mario Duplantier I & II mapping (Kick=36/35, Snare=38, Rimshot=40, Side Stick=37, Toms=50/48/47/45/43/41, HH Closed Tip=75, Pedal=44, Open=46, Crash=49/57, Ride=51/53/59, China 1=54, Splash=55, Stack=56/62, Sticks=31).",
            "MixWave Gojira Mario Duplantier I & II haritasi (Kick=36/35, Snare=38, Rimshot=40, Side Stick=37, Tomlar=50..41, HH Kapali Tip=75, Pedal=44, Acik=46, Crash=49/57, Ride=51/53/59, China 1=54, Splash=55, Stack=56/62, Sticks=31).",
            {
                { 36, 36 }, { 35, 35 },
                { 38, 38 }, { 40, 40 }, { 37, 37 }, { 39, 39 },
                { 42, 75 }, // Closed HH -> D#4 (75 HH Closed Tip, works on both I & II)
                { 44, 44 }, // Pedal HH -> G#1 (44)
                { 46, 46 }, // Open HH -> A#1 (46)
                { 50, 50 }, { 48, 48 }, { 47, 47 }, { 45, 45 }, { 43, 43 }, { 41, 41 },
                { 49, 49 }, { 57, 57 }, { 51, 51 }, { 53, 53 }, { 59, 59 },
                { 52, 54 }, // China -> F#2 (54 China 1; 52 is China 2)
                { 55, 55 }, // Splash 1 -> G2 (55)
                { 54, 56 }, // Tambourine -> G#2 (56 Stack 1)
                { 56, 62 }, // Cowbell -> D3 (62 Stack 1/2)
                { 75, 31 }  // Claves -> G0 (31 Sticks; avoids HH Closed Tip at 75)
            }
        },
        {
            "mixwave_sleep_token_2",
            "MixWave: Sleep Token II",
            "MixWave: Sleep Token II",
            "MixWave Sleep Token II native mapping (Kick=36/35, Snare=38, Flam=39, Rimshot=40, Side Stick=37, HH Closed Edge=42, Pedal=44, Open=46, Toms=50..41, Crash=49/57, Ride=51/53/59, China=52, Splash 1/2=55/56, Stack=63, Sticks=31).",
            "MixWave Sleep Token II yerel haritasi (Kick=36/35, Snare=38, Flam=39, Rimshot=40, Side Stick=37, HH Kapali Edge=42, Pedal=44, Acik=46, Tomlar=50..41, Crash=49/57, Ride=51/53/59, China=52, Splash 1/2=55/56, Stack=63, Sticks=31).",
            {
                { 36, 36 }, { 35, 35 },
                { 38, 38 }, { 40, 40 }, { 37, 37 }, { 39, 39 },
                { 42, 42 }, { 44, 44 }, { 46, 46 },
                { 50, 50 }, { 48, 48 }, { 47, 47 }, { 45, 45 }, { 43, 43 }, { 41, 41 },
                { 49, 49 }, { 57, 57 }, { 51, 51 }, { 53, 53 }, { 59, 59 },
                { 52, 52 }, // China 1 -> E2 (52)
                { 55, 55 }, // Splash 1 -> G2 (55)
                { 54, 63 }, // Tambourine -> D#3 (63 Stack 1)
                { 56, 56 }, // Cowbell -> G#2 (56 Splash 2)
                { 75, 31 }  // Claves -> G0 (31 Sticks)
            }
        },
        {
            "mixwave_metal_weinberg_archey",
            "MixWave: Jay Weinberg / Lorna Shore (Austin Archey)",
            "MixWave: Jay Weinberg / Lorna Shore (Austin Archey)",
            "MixWave Extreme Metal mapping for Jay Weinberg & Lorna Shore Austin Archey (Dual Kick=36/35, Snare=38/40, Ruff=25, HH=42/44/46, 4-5 Toms=50..41, Crash=49/57, Ride=51/53, China 1/2=54/52, Splash=55, Bell/Splash=56, Sticks=31).",
            "MixWave Jay Weinberg & Lorna Shore Austin Archey haritasi (Cift Kick=36/35, Snare=38/40, Ruff=25, HH=42/44/46, 4-5 Tom=50..41, Crash=49/57, Ride=51/53, China 1/2=54/52, Splash=55, Bell/Splash=56, Sticks=31).",
            {
                { 36, 36 }, { 35, 35 },
                { 38, 38 }, { 40, 40 }, { 37, 37 },
                { 39, 25 }, // Clap -> C#0 (25 Snare Ruff)
                { 42, 42 }, { 44, 44 }, { 46, 46 },
                { 50, 50 }, { 48, 48 }, { 47, 47 }, { 45, 45 }, { 43, 43 }, { 41, 41 },
                { 49, 49 }, { 57, 57 }, { 51, 51 }, { 53, 53 },
                { 59, 60 }, // Ride 2 -> C3 (60 Ride Bell Tip / Crash 3)
                { 52, 54 }, // China 1 -> F#2 (54)
                { 55, 55 }, // Splash 1 -> G2 (55)
                { 54, 52 }, // Tambourine -> E2 (52 China 2)
                { 56, 56 }, // Cowbell -> G#2 (56 Bell 1 / Splash 3)
                { 75, 31 }  // Claves -> G0 (31 Sticks)
            }
        },
        {
            "mixwave_luke_holland",
            "MixWave: Luke Holland / Tony Royster Jr / Thomas Pridgen",
            "MixWave: Luke Holland / Tony Royster Jr / Thomas Pridgen",
            "MixWave Modern Rock / Fusion mapping (Kick=36/35, Snare=38/40, Snare 2=39, Side Stick=37, HH Closed Tip=42, Pedal=44, Open=46, Rack Tom=47/45, Floor Tom=43/41, Crash=49/57, Ride=51/53, China=52, Splash=55, Stack=56, Sticks=31).",
            "MixWave Luke Holland / Tony Royster Jr / Thomas Pridgen haritasi (Kick=36/35, Snare=38/40, Snare 2=39, Side Stick=37, HH=42/44/46, Rack Tom=47/45, Floor Tom=43/41, Crash=49/57, Ride=51/53, China=52, Splash=55, Stack=56, Sticks=31).",
            {
                { 36, 36 }, { 35, 35 },
                { 38, 38 }, { 40, 40 }, { 37, 37 }, { 39, 39 },
                { 42, 42 }, { 44, 44 }, { 46, 46 },
                { 50, 47 }, { 48, 45 }, { 47, 47 }, { 45, 45 }, { 43, 43 }, { 41, 41 },
                { 49, 49 }, { 57, 57 }, { 51, 51 }, { 53, 53 }, { 59, 51 },
                { 52, 52 }, { 55, 55 },
                { 54, 56 }, // Tambourine -> G#2 (56 Stack 1)
                { 56, 56 }, // Cowbell -> G#2 (56 Stack 1)
                { 75, 31 }  // Claves -> G0 (31 Sticks)
            }
        },
        {
            "mixwave_turnstile_fang",
            "MixWave: Turnstile - Daniel Fang (Hardcore + Percussion)",
            "MixWave: Turnstile - Daniel Fang (Hardcore + Perkusyon)",
            "MixWave Turnstile Daniel Fang mapping with dedicated percussion (Kick=36/35, Snare=38/40, Clap=39, HH=42/44/46, Toms=47/45/43/41, Crash=49/57/52, Ride=51/53/59, Stack=55, Cowbell=108, Claves=112, Tambourine=120).",
            "MixWave Turnstile Daniel Fang haritasi (Kick=36/35, Snare=38/40, Clap=39, HH=42/44/46, Tomlar=47/45/43/41, Crash=49/57/52, Ride=51/53/59, Stack=55, Cowbell=108, Claves=112, Tambourine=120).",
            {
                { 36, 36 }, { 35, 35 },
                { 38, 38 }, { 40, 40 }, { 37, 37 }, { 39, 39 },
                { 42, 42 }, { 44, 44 }, { 46, 46 },
                { 50, 47 }, { 48, 45 }, { 47, 47 }, { 45, 45 }, { 43, 43 }, { 41, 41 },
                { 49, 49 }, { 57, 57 }, { 51, 51 }, { 53, 53 }, { 59, 59 },
                { 52, 52 }, // Crash 3 -> E2 (52)
                { 55, 55 }, // Stack 1 -> G2 (55)
                { 54, 120 }, // Tambourine -> C8 (120)
                { 56, 108 }, // Cowbell -> C7 (108)
                { 75, 112 }  // Claves -> E7 (112)
            }
        },
        {
            "mixwave_prog_wackerman_mangini",
            "MixWave: Brooks Wackerman / Mike Mangini (Prog & Metal)",
            "MixWave: Brooks Wackerman / Mike Mangini (Prog & Metal)",
            "MixWave Brooks Wackerman (A7X) & Mike Mangini mapping (Kick=36, Snare=38/40, Snare Off=26, HH=42/44/46, Toms=50..41, Crash=49/57, Ride 1=51/53, Ride 2=120, China=52, Tambourine=122, Sticks=31).",
            "MixWave Brooks Wackerman (A7X) & Mike Mangini haritasi (Kick=36, Snare=38/40, Snare Off=26, HH=42/44/46, Tomlar=50..41, Crash=49/57, Ride 1=51/53, Ride 2=120, China=52, Tambourine=122, Sticks=31).",
            {
                { 36, 36 }, { 35, 36 },
                { 38, 38 }, { 40, 40 }, { 37, 37 },
                { 39, 26 }, // Clap -> D0 (26 Snare Off)
                { 42, 42 }, { 44, 44 }, { 46, 46 },
                { 50, 50 }, { 48, 48 }, { 47, 47 }, { 45, 45 }, { 43, 43 }, { 41, 41 },
                { 49, 49 }, { 57, 57 }, { 51, 51 }, { 53, 53 },
                { 59, 120 }, // Ride 2 -> C8 (120)
                { 52, 52 },  // China 1 / Crash 3 -> E2 (52)
                { 55, 55 },  // Splash 1 -> G2 (55)
                { 54, 122 }, // Tambourine / Ride 2 Bell -> D8 (122)
                { 56, 58 },  // Cowbell -> A#2 (58 Stack)
                { 75, 31 }   // Claves -> G0 (31 Sticks)
            }
        },
        {
            "toontrack_sd3",
            "Superior Drummer 3 / EZdrummer (Toontrack)",
            "Superior Drummer 3 / EZdrummer (Toontrack)",
            "Toontrack SD3 / EZD standard mapping (Kick=36, Snare=38, Rimshot=40, Sidestick=37, HH Closed=42, Pedal=44, Open=46, Toms=48/47/45/43/41, Crash=49/57, Ride=51/53).",
            "Toontrack SD3 / EZD standart haritasi (Kick=36, Snare=38, Rimshot=40, Sidestick=37, HH Kapali=42, Pedal=44, Acik=46, Tomlar=48/47/45/43/41, Crash=49/57, Ride=51/53).",
            {
                { 50, 48 }, // High Tom -> 48
                { 48, 47 }, // Hi-Mid Tom -> 47
                { 47, 45 }, // Low-Mid Tom -> 45
                { 45, 43 }, // Low Tom -> 43
                { 43, 41 }, // High Floor Tom -> 41
                { 41, 41 }  // Low Floor Tom -> 41
            }
        },
        {
            "addictive_drums_2",
            "Addictive Drums 2 (XLN Audio)",
            "Addictive Drums 2 (XLN Audio)",
            "XLN Audio Addictive Drums 2 mapping (Kick=36, Snare=38, Rimshot=37, Sidestick=42, HH Closed=49, Pedal=48, Open=55, Toms=71/69/67/65, Crash=77/79, Ride=60/61, China=89, Splash=81).",
            "XLN Audio Addictive Drums 2 haritasi (Kick=36, Snare=38, Rimshot=37, Sidestick=42, HH Kapali=49, Pedal=48, Acik=55, Tomlar=71/69/67/65, Crash=77/79, Ride=60/61, China=89, Splash=81).",
            {
                { 36, 36 }, { 35, 36 },
                { 38, 38 }, { 40, 37 }, { 37, 42 }, { 39, 39 },
                { 42, 49 }, { 44, 48 }, { 46, 55 },
                { 50, 71 }, { 48, 69 }, { 47, 67 }, { 45, 65 }, { 43, 65 }, { 41, 65 },
                { 49, 77 }, { 57, 79 }, { 51, 60 }, { 53, 61 }, { 59, 62 },
                { 52, 89 }, { 55, 81 }, { 54, 47 }, { 56, 47 }, { 75, 42 }
            }
        }
    };
    return presets;
}

} // namespace notate
