#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <vector>
#include <map>
#include <string>
#include <cmath>
#include <algorithm>

namespace notate {

enum class Duration : int {
    Whole = 1,
    Half = 2,
    Quarter = 4,
    Eighth = 8,
    Sixteenth = 16,
    ThirtySecond = 32
};

enum class Dynamic : int {
    PPP = 0,
    PP,
    P,
    MP,
    MF,
    F,
    FF,
    FFF
};

enum class BendType : int {
    None = 0,
    Bend = 1,
    BendRelease = 2,
    PreBend = 3,
    PreBendRelease = 4,
    BendReleaseBend = 5,
    Hold = 6
};

struct BendPoint {
    float position = 0.0f;  // 0.0 .. 1.0 along note duration
    float semitones = 0.0f; // 0.0 .. 6.0 semitones (0.5 = 1/4 step, 1.0 = 1/2 step, 2.0 = Full, 4.0 = 2 steps, 6.0 = 3 steps)
    bool vibrato = false;   // Expressive finger vibrato on/after this point
};

enum class SlideType : int {
    None = 0,
    ShiftSlide,
    LegatoSlide,
    SlideInBelow,
    SlideInAbove,
    SlideOutDown,
    SlideOutUp
};

enum class HarmonicType : int {
    None = 0,
    Natural,
    Artificial,
    Pinch,
    Tap
};

enum class ClefType : int {
    TrebleGuitar = 0, // Treble clef sounding 1 octave lower (standard guitar)
    Bass = 1,         // Bass clef sounding 1 octave lower (bass guitar)
    Percussion = 2
};

inline double durationToQuarters(Duration d, bool dotted = false, int tupletNum = 1, int tupletDen = 1) {
    double base = 4.0 / static_cast<double>(static_cast<int>(d));
    if (dotted)
        base *= 1.5;
    if (tupletNum > 1 && tupletDen > 0)
        base *= static_cast<double>(tupletDen) / static_cast<double>(tupletNum);
    return base;
}

inline int dynamicToVelocity(Dynamic dyn) {
    switch (dyn) {
        case Dynamic::PPP: return 24;
        case Dynamic::PP:  return 40;
        case Dynamic::P:   return 56;
        case Dynamic::MP:  return 72;
        case Dynamic::MF:  return 88;
        case Dynamic::F:   return 104;
        case Dynamic::FF:  return 116;
        case Dynamic::FFF: return 126;
    }
    return 88;
}

inline juce::String dynamicToString(Dynamic dyn) {
    switch (dyn) {
        case Dynamic::PPP: return "ppp";
        case Dynamic::PP:  return "pp";
        case Dynamic::P:   return "p";
        case Dynamic::MP:  return "mp";
        case Dynamic::MF:  return "mf";
        case Dynamic::F:   return "f";
        case Dynamic::FF:  return "ff";
        case Dynamic::FFF: return "fff";
    }
    return "mf";
}

inline juce::String midiNoteToName(int midiNote) {
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (midiNote < 0 || midiNote > 127)
        return "--";
    int octave = (midiNote / 12) - 1;
    return juce::String(names[midiNote % 12]) + juce::String(octave);
}

// Kontakt / Impact Soundworks / Yamaha convention (Middle C = C3 = MIDI 60)
inline juce::String midiNoteToKontaktName(int midiNote) {
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (midiNote < 0 || midiNote > 127)
        return "--";
    int octave = (midiNote / 12) - 2;
    return juce::String(names[midiNote % 12]) + juce::String(octave);
}

struct Note {
    int stringIndex = 0; // 0 = highest pitched string (high e)
    int fret = 0;
    bool isTied = false;
    bool isDead = false;
    bool isGhost = false;
    bool isAccent = false;
    bool isHeavyAccent = false;
    bool isPalmMute = false;
    bool isLetRing = false;
    bool isVibrato = false;
    bool isHammerOnPullOff = false;
    bool isStaccato = false;
    BendType bendType = BendType::None;
    float bendSemitones = 0.0f; // Peak height in semitones (e.g., 0.5 = 1/4, 1.0 = 1/2, 2.0 = Full)
    std::vector<BendPoint> bendPoints; // Custom Guitar Pro-style curve points (empty = auto realistic curve for bendType)
    float bendCurveSmoothness = 0.65f; // 0.0 = linear ramp, 0.65 = natural S-curve finger push, 1.0 = lush slow blues push
    bool bendVibratoOnPeak = false;    // Optional expressive micro-vibrato on sustained bend peak
    SlideType slideType = SlideType::None;
    HarmonicType harmonicType = HarmonicType::None;
    Dynamic dynamic = Dynamic::MF;
    int velocityOverride = -1;
    float humanizeTimingMs = 0.0f;      // Micro-timing offset in ms (negative = early/rushed, positive = laid-back)
    float humanizeDurationScale = 1.0f; // Micro-gate / sustain multiplier (1.0 = exact grid)
    float swingShiftQuarters = 0.0f;    // Tempo-independent Swing timing offset in quarter notes (applied cleanly on top of humanize)
    float swingGateScale = 1.0f;        // Swing groove gate multiplier (lengthens on-beat / tightens swung upbeat)
    int swingVelocityDelta = 0;         // Optional groove velocity offset for swung upbeats (-24..+24)

    bool hasBend() const {
        if (bendType == BendType::None) return false;
        if (!bendPoints.empty()) {
            for (const auto& pt : bendPoints)
                if (pt.semitones > 0.05f) return true;
        }
        return bendSemitones > 0.05f;
    }

    static std::vector<BendPoint> makeDefaultBendCurve(BendType type, float peakSemitones);
    std::vector<BendPoint> getEffectiveBendPoints() const;
    float evaluateBendSemitonesAt(float normPos, double elapsedSec = 0.0) const;
    float computePeakBendSemitones() const;
    static BendType inferBendTypeFromPoints(const std::vector<BendPoint>& pts);
    static juce::String formatBendStepsLabel(float semitones);

    int computeVelocity() const {
        if (velocityOverride >= 1 && velocityOverride <= 127)
            return velocityOverride;
        int vel = dynamicToVelocity(dynamic);
        if (isGhost) vel = static_cast<int>(vel * 0.55f);
        if (isAccent) vel = std::min(127, vel + 16);
        if (isHeavyAccent) vel = std::min(127, vel + 26);
        return std::clamp(vel, 1, 127);
    }
};

struct Beat {
    Duration duration = Duration::Quarter;
    bool isDotted = false;
    bool isRest = false;
    int tupletNumerator = 1;
    int tupletDenominator = 1;
    bool downstroke = false;
    bool upstroke = false;
    int strumDuration = 32; // Guitar Pro brush duration divisor: 128, 64, 32, 16, 8, 4 (1/32 default)
    juce::String chordName;
    std::vector<int> chordDiagramFrets; // Optional GP-style diagram frets (-1=mute, 0=open, 1..24=fret; empty=hide diagram)
    juce::String textAnnotation;
    std::vector<Note> notes;

    double getStrumTotalQuarters() const {
        int div = std::clamp(strumDuration, 4, 128);
        return 4.0 / static_cast<double>(div);
    }

    double getQuarterLength() const {
        return durationToQuarters(duration, isDotted, tupletNumerator, tupletDenominator);
    }

    Note* findNoteOnString(int stringIdx) {
        for (auto& n : notes)
            if (n.stringIndex == stringIdx)
                return &n;
        return nullptr;
    }

    const Note* findNoteOnString(int stringIdx) const {
        for (const auto& n : notes)
            if (n.stringIndex == stringIdx)
                return &n;
        return nullptr;
    }

    Note& setNote(int stringIdx, int fret) {
        isRest = false;
        if (auto* existing = findNoteOnString(stringIdx)) {
            existing->fret = fret;
            return *existing;
        }
        Note n;
        n.stringIndex = stringIdx;
        n.fret = fret;
        notes.push_back(n);
        std::sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) {
            return a.stringIndex < b.stringIndex;
        });
        return *findNoteOnString(stringIdx);
    }

    void removeNoteOnString(int stringIdx) {
        notes.erase(std::remove_if(notes.begin(), notes.end(),
            [stringIdx](const Note& n) { return n.stringIndex == stringIdx; }),
            notes.end());
    }
};

struct Measure {
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    double tempoOverride = 0.0; // <= 0 means unchanged
    bool repeatStart = false;
    bool repeatEnd = false;
    int repeatCount = 2;
    juce::String markerText;
    int swingSubdivision = 0;           // 0 = Straight, 8 = 8th-Note Swing, 16 = 16th-Note Swing (visual feel badge)
    float swingRatioPct = 50.0f;        // 50.0% = straight .. 66.7% = triplet shuffle .. 75.0% = heavy dotted
    std::vector<Beat> beats;

    double getCapacityInQuarters() const {
        return static_cast<double>(timeSigNumerator) * (4.0 / static_cast<double>(std::max(1, timeSigDenominator)));
    }

    double getUsedQuarters() const {
        double sum = 0.0;
        for (const auto& b : beats)
            sum += b.getQuarterLength();
        return sum;
    }

    double getRemainingQuarters() const {
        return getCapacityInQuarters() - getUsedQuarters();
    }

    // Ensures measure beats fit strictly within time signature capacity (fills gaps with rests, trims overflow)
    void normalizeToCapacity();
};

struct ArticulationMap {
    juce::String presetName = "Orange Tree Evolution (Velocity + Legato)";
    int pitchBendRangeSemitones = 2;
    int midiOctaveOffset = 0; // -1, 0, +1 octave shift for Kontakt mapping compatibility

    // Orange Tree Samples Evolution engine features
    bool useVelocityArticulationRanges = true;
    bool nonLatchingKeyswitches = true;   // Evolution keyswitches are non-latching by default
    bool useNativeLegatoHopo = true;      // Guaranteed MIDI overlap to trigger Evolution HO/PO
    bool useNativeLegatoSlide = true;     // Overlap + Slide KS instead of synthetic pitch-bend slide
    bool midiGuitarModePerString = false; // Route string 0..5 to MIDI channels 1..6 (Kontakt Omni + Evolution MIDI Guitar Mode)
    bool mpeMode = false;                 // Full MPE Lower Zone: Master Ch 1 + per-note isolated Member Ch 2..16 + MCM RPN 0,6
    bool sendPitchBendRangeRpn = true;    // Emit MIDI RPN 0,0 Pitch Bend Sensitivity so VSTs/MPE synths lock to bend range
    bool useSustainPedalForLetRing = true;// Send CC#64 for Let Ring passages

    // Velocity bands (1..127) used when useVelocityArticulationRanges == true
    int deadNoteVelMin = 1;
    int deadNoteVelMax = 25;
    int palmMuteVelMin = 26;
    int palmMuteVelMax = 64;
    int sustainVelMin = 65;
    int sustainVelMax = 118;
    int squealVelMin = 119;
    int squealVelMax = 127;

    // Optional keyswitches (-1 = disabled)
    int sustainKeyswitch = -1;
    int palmMuteKeyswitch = -1;
    int deadNoteKeyswitch = -1;
    int hammerOnKeyswitch = -1;
    int slideKeyswitch = -1;
    int harmonicKeyswitch = -1;
    int pinchHarmonicKeyswitch = -1;
    int downstrokeKeyswitch = -1;
    int upstrokeKeyswitch = -1;

    // Gate, strum spread & fallback velocity scalers
    float strumSpreadQuarters = 0.032f; // Per-string sweep spacing for Down/Up strum (~16ms @ 120 BPM)
    float palmMuteGateFactor = 0.52f;
    float palmMuteVelocityScale = 0.80f;
    float deadNoteGateFactor = 0.16f;
    float deadNoteVelocityScale = 0.65f;
    float hammerVelocityScale = 0.88f;
    int vibratoCC = 1;             // Mod Wheel (CC#1)
    int vibratoDepth = 74;

    // Drum / Percussion MIDI Register Mapping (GM TAB note -> Outgoing VST MIDI note)
    // Default = General MIDI (empty drumNoteMap = 1:1 identity)
    juce::String drumMapPresetName = "General MIDI (Standard - Default)";
    int drumMidiOctaveOffset = 0; // -1, 0, +1 octave shift for DAW/Kontakt compatibility
    std::map<int, int> drumNoteMap;

    int resolveDrumMidiNote(int gmNote) const {
        int outNote = gmNote;
        auto it = drumNoteMap.find(gmNote);
        if (it != drumNoteMap.end())
            outNote = it->second;
        return std::clamp(outNote + drumMidiOctaveOffset * 12, 0, 127);
    }

    int computeMidiVelocity(const Note& note, bool isHopoTarget, bool isPercussion) const;
    int resolveKeyswitch(const Note& note, bool isHopoTarget, bool isSlideOrigin) const;

    static ArticulationMap createOrangeTreeEvolutionVelocity();
    static ArticulationMap createOrangeTreeEvolutionMidiGuitar();
    static ArticulationMap createOrangeTreeEvolutionBass();
    static ArticulationMap createShreddage3();              // Alias -> Shreddage 3.5 6-String (Telos/Stratus/Rogue C0..A0)
    static ArticulationMap createShreddage3Velocity();      // Alias -> Shreddage 3.5 6-String Vel Split (C0)
    static ArticulationMap createShreddage35Factory();      // Shreddage 3.5 6-String (Telos/Stratus/Rogue — KS C0 Sus / C#0 PM)
    static ArticulationMap createShreddage35VelSplit6Str(); // Shreddage 3.5 6-String Vel Split (C0: Vel 1-58 PM / 64-119 Sus)
    static ArticulationMap createShreddage35Keyswitch();    // Shreddage 3.5 7/8-String (Hydra/Argent/Serpent — KS C-1 Sus / C#-1 PM)
    static ArticulationMap createShreddage35VelSplit8Str(); // Shreddage 3.5 7/8-String Vel Split (C-1: Vel 1-58 PM / 64-119 Sus)
    static ArticulationMap createShreddage35PowerChords();  // Shreddage 3.5 Power Chords 6-String (D#0 Sus / E0 PM)
    static ArticulationMap createShreddage35Bass();         // Shreddage 3.5 Bass (Abyss / Precision — KS C-1 / C#-1)
    static ArticulationMap createAmpleGuitar();             // Alias -> Ample Guitar Electric (C0..F0)
    static ArticulationMap createAmpleGuitarElectric();     // Ample Guitar Electric (AGP/AGG/AGF/AGTC/AGSC — C0..F0)
    static ArticulationMap createAmpleGuitarAcoustic();     // Ample Guitar Acoustic (AGM/AGT/AGL/AGH/AGPF — C0..F0)
    static ArticulationMap createAmpleMetalEclipse();       // Ample Metal Eclipse (AME — C0..F0, Heavy PM + Pinch)
    static ArticulationMap createAmpleMetalHellrazer();     // Ample Metal Hellrazer (AMH 9-String — C-1..F-1)
    static ArticulationMap createAmpleBass();               // Ample Bass (ABP/ABJ/ABY/AMR — C-1..F-1)
    static ArticulationMap createStandard();
    static ArticulationMap createOud();
    static ArticulationMap createOdinII();
};

struct PluginSlotState {
    juce::String pluginName;
    juce::String pluginIdentifier;
    juce::String fileOrIdentifier;
    bool bypassed = false;
    juce::String stateBase64;

    bool isEmpty() const { return fileOrIdentifier.isEmpty() && pluginIdentifier.isEmpty(); }
    void clear() {
        pluginName.clear();
        pluginIdentifier.clear();
        fileOrIdentifier.clear();
        bypassed = false;
        stateBase64.clear();
    }
};

struct Track {
    juce::String id;
    juce::String name = "Electric Guitar";
    juce::Colour colour = juce::Colour(0xff4ea8de);
    bool isPercussion = false;
    bool isOud = false;
    int midiChannel = 1;
    int capo = 0;
    int fretCount = 24;
    ClefType clef = ClefType::TrebleGuitar;
    // MIDI note numbers for each string, index 0 = highest string (e.g. high E4 = 64)
    std::vector<int> stringTuning = { 64, 59, 55, 50, 45, 40 };
    float volume = 0.85f;
    float pan = 0.0f;
    bool muted = false;
    bool soloed = false;
    ArticulationMap articulation;
    PluginSlotState instrumentPlugin;
    std::vector<PluginSlotState> fxPlugins; // up to 4 insert FX slots
    std::vector<Measure> measures;

    int getStringCount() const { return static_cast<int>(stringTuning.size()); }

    int getMidiNoteFor(int stringIdx, int fret) const {
        if (isPercussion)
            return std::clamp(fret, 0, 127);
        if (stringIdx < 0 || stringIdx >= static_cast<int>(stringTuning.size()))
            return 60;
        return std::clamp(stringTuning[static_cast<size_t>(stringIdx)] + capo + fret, 0, 127);
    }

    static Track createGuitar6String(const juce::String& trackName, juce::Colour col = juce::Colour(0xff4ea8de));
    static Track createGuitar7String(const juce::String& trackName, juce::Colour col = juce::Colour(0xffe76f51));
    static Track createGuitar8String(const juce::String& trackName, juce::Colour col = juce::Colour(0xffc084fc));
    static Track createDropDGuitar(const juce::String& trackName, juce::Colour col = juce::Colour(0xfff4a261));
    static Track createBass4String(const juce::String& trackName, juce::Colour col = juce::Colour(0xff2a9d8f));
    static Track createBass5String(const juce::String& trackName, juce::Colour col = juce::Colour(0xff14b8a6));
    static Track createTurkishOud(const juce::String& trackName = "Turkish Oud", juce::Colour col = juce::Colour(0xffd97706));
    static Track createArabicOud(const juce::String& trackName = "Arabic Oud", juce::Colour col = juce::Colour(0xffc27803));
    static Track createDrums(const juce::String& trackName, juce::Colour col = juce::Colour(0xffe9c46a));
};

struct Song {
    juce::String title = "Untitled Tab";
    juce::String artist;
    juce::String album;
    double tempo = 120.0;
    bool scaleEnabled = false;
    int scaleRootPc = 4;   // Default E
    int scaleIndex = 2;    // Default Minor Pentatonic
    std::vector<Track> tracks;

    int getMeasureCount() const {
        int maxM = 0;
        for (const auto& t : tracks)
            maxM = std::max(maxM, static_cast<int>(t.measures.size()));
        return maxM;
    }

    void ensureUniformMeasureCount();
    void appendMeasure(int num = 4, int den = 4);
    void insertMeasureAt(int index, int num = 4, int den = 4);
    void deleteMeasureAt(int index);
    void setMeasureTimeSignature(int measureIdx, int num, int den);

    double getMeasureTempo(int measureIdx) const;

    juce::var toJson() const;
    static bool fromJson(const juce::var& v, Song& outSong);

    bool saveToFile(const juce::File& file) const;
    static bool loadFromFile(const juce::File& file, Song& outSong);

    static Song createDefaultSong();
};

struct CursorPos {
    int trackIndex = 0;
    int measureIndex = 0;
    int beatIndex = 0;
    int stringIndex = 0;

    bool operator==(const CursorPos& o) const {
        return trackIndex == o.trackIndex && measureIndex == o.measureIndex
            && beatIndex == o.beatIndex && stringIndex == o.stringIndex;
    }
    bool operator!=(const CursorPos& o) const { return !(*this == o); }
};

} // namespace notate
