#include "TabModel.h"

namespace notate {

std::vector<BendPoint> Note::makeDefaultBendCurve(BendType type, float peakSemitones) {
    float peak = std::clamp(peakSemitones, 0.25f, 6.0f);
    switch (type) {
        case BendType::Bend:
            // Clean pick transient (0..0.08), realistic finger push (0.08..0.46), steady sustain at peak (0.46..1.0)
            return {
                { 0.00f, 0.0f, false },
                { 0.08f, 0.0f, false },
                { 0.46f, peak, false },
                { 1.00f, peak, false }
            };
        case BendType::BendRelease:
            return {
                { 0.00f, 0.0f, false },
                { 0.07f, 0.0f, false },
                { 0.38f, peak, false },
                { 0.56f, peak, false },
                { 0.88f, 0.0f, false },
                { 1.00f, 0.0f, false }
            };
        case BendType::BendReleaseBend:
            return {
                { 0.00f, 0.0f, false },
                { 0.05f, 0.0f, false },
                { 0.28f, peak, false },
                { 0.55f, 0.0f, false },
                { 0.80f, peak, false },
                { 1.00f, peak, false }
            };
        case BendType::PreBend:
        case BendType::Hold:
            return {
                { 0.00f, peak, false },
                { 1.00f, peak, false }
            };
        case BendType::PreBendRelease:
            return {
                { 0.00f, peak, false },
                { 0.22f, peak, false },
                { 0.82f, 0.0f, false },
                { 1.00f, 0.0f, false }
            };
        case BendType::None:
        default:
            return {};
    }
}

std::vector<BendPoint> Note::getEffectiveBendPoints() const {
    if (bendType == BendType::None)
        return {};
    std::vector<BendPoint> pts = bendPoints;
    if (pts.size() < 2)
        pts = makeDefaultBendCurve(bendType, bendSemitones > 0.05f ? bendSemitones : 2.0f);

    for (auto& p : pts) {
        p.position = std::clamp(p.position, 0.0f, 1.0f);
        p.semitones = std::clamp(p.semitones, 0.0f, 6.0f);
    }
    std::sort(pts.begin(), pts.end(), [](const BendPoint& a, const BendPoint& b) {
        return a.position < b.position;
    });
    if (pts.front().position > 0.001f)
        pts.insert(pts.begin(), { 0.0f, pts.front().semitones, false });
    if (pts.back().position < 0.999f)
        pts.push_back({ 1.0f, pts.back().semitones, pts.back().vibrato });
    return pts;
}

float Note::computePeakBendSemitones() const {
    if (bendType == BendType::None) return 0.0f;
    auto pts = getEffectiveBendPoints();
    float peak = 0.0f;
    for (const auto& p : pts)
        peak = std::max(peak, p.semitones);
    return peak > 0.05f ? peak : bendSemitones;
}

BendType Note::inferBendTypeFromPoints(const std::vector<BendPoint>& pts) {
    if (pts.size() < 2)
        return BendType::None;
    float peak = 0.0f;
    for (const auto& p : pts)
        peak = std::max(peak, p.semitones);
    if (peak < 0.05f)
        return BendType::None;

    float startV = pts.front().semitones;
    float endV = pts.back().semitones;
    bool startsHigh = (startV >= peak * 0.45f && startV > 0.15f);

    if (startsHigh) {
        bool dropsDown = (endV < startV - 0.25f);
        if (!dropsDown) {
            for (const auto& p : pts)
                if (p.semitones < startV - 0.35f) { dropsDown = true; break; }
        }
        return dropsDown ? BendType::PreBendRelease : BendType::PreBend;
    }

    // Count rise/fall peaks for Bend vs BendRelease vs BendReleaseBend
    int rises = 0;
    int falls = 0;
    int dir = 0; // +1 rising, -1 falling
    for (size_t i = 1; i < pts.size(); ++i) {
        float dv = pts[i].semitones - pts[i - 1].semitones;
        if (dv > 0.20f) {
            if (dir != 1) { ++rises; dir = 1; }
        } else if (dv < -0.20f) {
            if (dir != -1) { ++falls; dir = -1; }
        }
    }
    if (rises >= 2 && falls >= 1)
        return BendType::BendReleaseBend;
    if (falls >= 1 && endV < peak - 0.25f)
        return BendType::BendRelease;
    return BendType::Bend;
}

float Note::evaluateBendSemitonesAt(float normPos, double elapsedSec) const {
    auto pts = getEffectiveBendPoints();
    if (pts.empty()) return 0.0f;
    float t = std::clamp(normPos, 0.0f, 1.0f);
    float smooth = std::clamp(bendCurveSmoothness, 0.0f, 1.0f);

    float semi = pts.back().semitones;
    bool segVibrato = false;
    float segHoldProgress = 0.0f;
    float peakSemi = 0.0f;
    for (const auto& p : pts) peakSemi = std::max(peakSemi, p.semitones);

    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const auto& a = pts[i];
        const auto& b = pts[i + 1];
        if (t <= b.position || i + 2 == pts.size()) {
            float span = std::max(0.0001f, b.position - a.position);
            float u = std::clamp((t - a.position) / span, 0.0f, 1.0f);

            // Smooth S-curve shaping (natural finger push acceleration & settle)
            // Higher smoothness gives a slightly slower bluesy ramp-in then confident peak settle
            float shaped = u;
            if (smooth > 0.001f) {
                float sCurve = u * u * (3.0f - 2.0f * u);
                float bluesPush = 0.5f - 0.5f * std::cos(3.14159265f * std::pow(u, 0.85f + 0.35f * smooth));
                float blended = sCurve * (1.0f - smooth * 0.45f) + bluesPush * (smooth * 0.45f);
                shaped = u * (1.0f - smooth) + blended * smooth;
            }
            semi = a.semitones + (b.semitones - a.semitones) * shaped;
            segVibrato = a.vibrato || b.vibrato;
            if (std::abs(b.semitones - a.semitones) < 0.1f && a.semitones >= peakSemi * 0.85f && peakSemi > 0.2f)
                segHoldProgress = u;
            break;
        }
    }

    // Subtle expressive finger vibrato on sustained bent peak
    if ((bendVibratoOnPeak || segVibrato) && semi >= peakSemi * 0.85f && peakSemi > 0.2f) {
        float fadeIn = std::clamp((segHoldProgress > 0.01f ? segHoldProgress : t) * 2.5f, 0.0f, 1.0f);
        double phase = (elapsedSec > 0.001 ? elapsedSec : static_cast<double>(t) * 1.1) * 5.6 * 6.28318530718;
        float vibDepth = 0.14f * fadeIn;
        semi = std::max(0.0f, semi + static_cast<float>(std::sin(phase)) * vibDepth);
    }
    return std::clamp(semi, 0.0f, 6.0f);
}

juce::String Note::formatBendStepsLabel(float semitones) {
    // Convert semitones to Guitar Pro whole-step fractions (2.0 semitones = "Full", 1.0 = "1/2", 0.5 = "1/4")
    int qSteps = static_cast<int>(std::round(semitones * 2.0f)); // 1 unit = 0.5 semitones = 1/4 step
    if (qSteps <= 0) return {};
    int whole = qSteps / 4;
    int rem = qSteps % 4;
    if (whole == 1 && rem == 0) return "Full";
    juce::String frac;
    if (rem == 1) frac = juce::String::fromUTF8("\xc2\xbc");      // ¼
    else if (rem == 2) frac = juce::String::fromUTF8("\xc2\xbd"); // ½
    else if (rem == 3) frac = juce::String::fromUTF8("\xc2\xbe"); // ¾
    if (whole == 0) return frac;
    return juce::String(whole) + frac;
}

int ArticulationMap::computeMidiVelocity(const Note& note, bool isHopoTarget, bool isPercussion) const {
    int rawVel = note.computeVelocity();

    if (useVelocityArticulationRanges && !isPercussion) {
        // Normalize dynamic expression (24..126) into [0.0, 1.0]
        float t = std::clamp((static_cast<float>(rawVel) - 24.0f) / 102.0f, 0.0f, 1.0f);
        auto mapInto = [&](int lo, int hi) {
            int mn = std::clamp(std::min(lo, hi), 1, 127);
            int mx = std::clamp(std::max(lo, hi), 1, 127);
            return std::clamp(mn + static_cast<int>(std::round(t * static_cast<float>(mx - mn))), 1, 127);
        };

        if (note.isDead)
            return mapInto(deadNoteVelMin, deadNoteVelMax);
        if (note.isPalmMute)
            return mapInto(palmMuteVelMin, palmMuteVelMax);
        if (note.harmonicType == HarmonicType::Pinch)
            return mapInto(squealVelMin, squealVelMax);

        // Normal Sustain / Natural Harmonic / Slide / Legato stays safely inside [sustainVelMin, sustainVelMax]
        if (isHopoTarget)
            t = std::max(0.0f, t * 0.78f);
        return mapInto(sustainVelMin, sustainVelMax);
    }

    int vel = rawVel;
    if (note.isDead)
        vel = static_cast<int>(vel * deadNoteVelocityScale);
    else if (note.isPalmMute)
        vel = static_cast<int>(vel * palmMuteVelocityScale);
    if (isHopoTarget)
        vel = static_cast<int>(vel * hammerVelocityScale);
    return std::clamp(vel, 1, 127);
}

int ArticulationMap::resolveKeyswitch(const Note& note, bool isHopoTarget, bool isSlideTarget) const {
    if (note.isDead && deadNoteKeyswitch >= 0) return deadNoteKeyswitch;
    if (note.isPalmMute && palmMuteKeyswitch >= 0) return palmMuteKeyswitch;
    if (note.harmonicType == HarmonicType::Pinch && pinchHarmonicKeyswitch >= 0) return pinchHarmonicKeyswitch;
    if (note.harmonicType != HarmonicType::None && harmonicKeyswitch >= 0) return harmonicKeyswitch;
    if ((isSlideTarget
         || (useNativeLegatoSlide && (note.slideType == SlideType::LegatoSlide || note.slideType == SlideType::ShiftSlide))
         || note.slideType == SlideType::SlideInBelow || note.slideType == SlideType::SlideInAbove
         || note.slideType == SlideType::SlideOutDown || note.slideType == SlideType::SlideOutUp)
        && slideKeyswitch >= 0)
        return slideKeyswitch;
    if ((note.isHammerOnPullOff || isHopoTarget) && hammerOnKeyswitch >= 0) return hammerOnKeyswitch;
    return sustainKeyswitch;
}

ArticulationMap ArticulationMap::createOrangeTreeEvolutionVelocity() {
    ArticulationMap m;
    m.presetName = "Orange Tree Evolution (Velocity + Legato)";
    m.pitchBendRangeSemitones = 2;
    m.midiOctaveOffset = 0;
    m.useVelocityArticulationRanges = true;
    m.nonLatchingKeyswitches = true;
    m.useNativeLegatoHopo = true;
    m.useNativeLegatoSlide = true;
    m.midiGuitarModePerString = false;
    m.useSustainPedalForLetRing = true;
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 25;
    m.palmMuteVelMin = 26;   m.palmMuteVelMax = 64;
    m.sustainVelMin = 65;    m.sustainVelMax = 118;
    m.squealVelMin = 119;    m.squealVelMax = 127;
    m.palmMuteGateFactor = 0.56f;
    m.deadNoteGateFactor = 0.18f;
    m.vibratoCC = 1;
    m.vibratoDepth = 74;
    return m;
}

ArticulationMap ArticulationMap::createOrangeTreeEvolutionMidiGuitar() {
    ArticulationMap m = createOrangeTreeEvolutionVelocity();
    m.presetName = "Orange Tree Evolution (MIDI Guitar Ch 1-6 + KS)";
    m.midiGuitarModePerString = true;
    m.nonLatchingKeyswitches = true;
    // Non-latching keyswitches in C0..F0 range (user-configurable in Evolution Mapping tab)
    m.sustainKeyswitch = -1;       // Velocity fallback handles sustain cleanly
    m.palmMuteKeyswitch = 13;      // C#0 (Kontakt C-1 / C0 depending on Mapping Octave)
    m.deadNoteKeyswitch = 14;      // D0
    m.slideKeyswitch = 15;         // D#0
    m.harmonicKeyswitch = 16;      // E0
    m.pinchHarmonicKeyswitch = 17; // F0
    return m;
}

ArticulationMap ArticulationMap::createOrangeTreeEvolutionBass() {
    ArticulationMap m = createOrangeTreeEvolutionVelocity();
    m.presetName = "Orange Tree Evolution Bass (Rick / Roundwound)";
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 24;
    m.palmMuteVelMin = 25;   m.palmMuteVelMax = 60;
    m.sustainVelMin = 61;    m.sustainVelMax = 118;
    m.squealVelMin = 119;    m.squealVelMax = 127;
    m.palmMuteGateFactor = 0.58f;
    return m;
}

ArticulationMap ArticulationMap::createStandard() {
    ArticulationMap m;
    m.presetName = "Standard (Pitch Bend + CC)";
    m.pitchBendRangeSemitones = 2;
    m.useVelocityArticulationRanges = false;
    m.nonLatchingKeyswitches = false;
    m.useNativeLegatoHopo = false;
    m.useNativeLegatoSlide = false;
    m.midiGuitarModePerString = false;
    m.useSustainPedalForLetRing = false;
    return m;
}

ArticulationMap ArticulationMap::createAmpleGuitar() {
    return createAmpleGuitarElectric();
}

ArticulationMap ArticulationMap::createAmpleGuitarElectric() {
    // Official Ample Sound 6-String Electric Guitar Keyswitches (Middle C = C3 = MIDI 60, Low E1 = MIDI 40)
    // AGP, AGG, AGF, AGTC, AGSC, AGVC, AGSH:
    //   C0 (24) = Sustain (Vel 1-126; Vel 127 = Pop/Accent)
    //   C#0 (25) = Natural Harmonic (Vel 127 = Artificial/Pinch Harmonic)
    //   D0 (26) = Palm Mute (Vel controls mute depth; very low Vel 1-20 = Dead/Muted note)
    //   D#0 (27) = Slide In & Slide Out (SIO)
    //   E0 (28) = Legato Slide (LS — overlapping notes)
    //   F0 (29) = Hammer-On & Pull-Off (HP — overlapping notes)
    ArticulationMap m = createStandard();
    m.presetName = "Ample Guitar Electric (AGP/AGG/AGF/AGTC - C0..F0)";
    m.pitchBendRangeSemitones = 2;
    m.midiOctaveOffset = 0;
    m.useVelocityArticulationRanges = true;
    m.nonLatchingKeyswitches = false;      // Ample Sound keyswitches latch
    m.useNativeLegatoHopo = true;          // Overlapping notes + F0 trigger genuine HO/PO
    m.useNativeLegatoSlide = true;         // Overlapping notes + E0 trigger genuine Poly Legato Slide
    m.midiGuitarModePerString = false;
    m.useSustainPedalForLetRing = true;    // CC#64 Sustain Pedal supported
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 20;   // Low-velocity D0 triggers tight percussive dead note
    m.palmMuteVelMin = 28;   m.palmMuteVelMax = 96;   // Expressive palm mute tightness on D0
    m.sustainVelMin  = 42;   m.sustainVelMax  = 124;  // Stays < 127 so loud sustains never trigger accidental Pop
    m.squealVelMin   = 127;  m.squealVelMax   = 127;  // C#0 @ Vel 127 triggers Artificial/Pinch Harmonic
    m.sustainKeyswitch       = 24;         // C0  (MIDI 24)
    m.harmonicKeyswitch      = 25;         // C#0 (MIDI 25) -> Natural Harmonic
    m.pinchHarmonicKeyswitch = 25;         // C#0 (MIDI 25) @ Vel 127 -> Artificial Harmonic
    m.palmMuteKeyswitch      = 26;         // D0  (MIDI 26) -> Palm Mute
    m.deadNoteKeyswitch      = 26;         // D0  (MIDI 26) @ Vel 1-20 -> Dead Note
    m.slideKeyswitch         = 28;         // E0  (MIDI 28) -> Legato Slide
    m.hammerOnKeyswitch      = 29;         // F0  (MIDI 29) -> Hammer-On / Pull-Off
    m.strumSpreadQuarters    = 0.030f;
    m.palmMuteGateFactor     = 0.54f;
    m.deadNoteGateFactor     = 0.16f;
    m.vibratoCC              = 1;
    m.vibratoDepth           = 68;
    return m;
}

ArticulationMap ArticulationMap::createAmpleGuitarAcoustic() {
    // Official Ample Sound Acoustic & Nylon Guitar Keyswitches (AGM, AGT, AGL, AGH, AGPF, AGT — C0..F0)
    ArticulationMap m = createAmpleGuitarElectric();
    m.presetName = "Ample Guitar Acoustic (AGM/AGT/AGL/AGH - C0..F0)";
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 18;
    m.palmMuteVelMin = 30;   m.palmMuteVelMax = 90;
    m.sustainVelMin  = 38;   m.sustainVelMax  = 122;
    m.squealVelMin   = 127;  m.squealVelMax   = 127;
    m.strumSpreadQuarters    = 0.036f;     // Natural acoustic chord brush sweep
    m.palmMuteGateFactor     = 0.58f;
    m.vibratoDepth           = 54;
    return m;
}

ArticulationMap ArticulationMap::createAmpleMetalEclipse() {
    // Official Ample Metal Eclipse (AME — 6-string baritone/metal, C0..F0 = MIDI 24..29)
    ArticulationMap m = createAmpleGuitarElectric();
    m.presetName = "Ample Metal Eclipse (AME - C0..F0, Tight PM)";
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 20;
    m.palmMuteVelMin = 26;   m.palmMuteVelMax = 88;   // Tighter metal palm-mute chug dynamics on D0
    m.sustainVelMin  = 62;   m.sustainVelMax  = 124;  // High-gain punchy sustain range
    m.squealVelMin   = 127;  m.squealVelMax   = 127;  // C#0 @ Vel 127 Artificial/Pinch Harmonic
    m.strumSpreadQuarters    = 0.024f;
    m.palmMuteGateFactor     = 0.46f;
    m.deadNoteGateFactor     = 0.14f;
    m.vibratoDepth           = 74;
    return m;
}

ArticulationMap ArticulationMap::createAmpleMetalHellrazer() {
    // Official Ample Metal Hellrazer (AMH — 9-string down to C#0/F#0; keyswitches shift down 1 oct to C-1..F-1 = MIDI 12..17)
    ArticulationMap m = createAmpleMetalEclipse();
    m.presetName = "Ample Metal Hellrazer (AMH 9-String - C-1..F-1)";
    m.sustainKeyswitch       = 12;         // C-1  (MIDI 12)
    m.harmonicKeyswitch      = 13;         // C#-1 (MIDI 13) -> Natural Harmonic
    m.pinchHarmonicKeyswitch = 13;         // C#-1 (MIDI 13) @ Vel 127 -> Artificial Harmonic
    m.palmMuteKeyswitch      = 14;         // D-1  (MIDI 14) -> Palm Mute
    m.deadNoteKeyswitch      = 14;         // D-1  (MIDI 14) @ Vel 1-20 -> Dead Note
    m.slideKeyswitch         = 16;         // E-1  (MIDI 16) -> Legato Slide
    m.hammerOnKeyswitch      = 17;         // F-1  (MIDI 17) -> Hammer-On / Pull-Off
    m.palmMuteGateFactor     = 0.45f;
    return m;
}

ArticulationMap ArticulationMap::createAmpleBass() {
    // Official Ample Bass (ABP, ABJ, ABY, ABU, AMR 5-String)
    // Playable range starts at Low E1 (MIDI 28) / Low B0 (MIDI 23); keyswitches sit below at MIDI 12..17 (C0..F0 in C4=60 / C-1..F-1 in C3=60)
    ArticulationMap m = createStandard();
    m.presetName = "Ample Bass (ABP/ABJ/ABY/AMR - C-1..F-1)";
    m.pitchBendRangeSemitones = 2;
    m.midiOctaveOffset = 0;
    m.useVelocityArticulationRanges = true;
    m.nonLatchingKeyswitches = false;
    m.useNativeLegatoHopo = true;
    m.useNativeLegatoSlide = true;
    m.midiGuitarModePerString = false;
    m.useSustainPedalForLetRing = true;
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 20;   // Low-velocity D-1 triggers dead note on Ample Bass
    m.palmMuteVelMin = 30;   m.palmMuteVelMax = 92;   // High-velocity D-1 triggers palm mute on Ample Bass
    m.sustainVelMin  = 48;   m.sustainVelMax  = 124;  // C-1 Sustain (< 126 avoids accidental accent)
    m.squealVelMin   = 126;  m.squealVelMax   = 127;  // Accent / Pop layer
    m.sustainKeyswitch       = 12;         // C-1  (MIDI 12) -> Sustain
    m.harmonicKeyswitch      = 13;         // C#-1 (MIDI 13) -> Natural Harmonic
    m.pinchHarmonicKeyswitch = 12;         // C-1  (MIDI 12) @ Vel 126-127 -> Accent
    m.palmMuteKeyswitch      = 14;         // D-1  (MIDI 14) -> Palm Mute
    m.deadNoteKeyswitch      = 14;         // D-1  (MIDI 14) @ Vel 1-20 -> Dead Note
    m.slideKeyswitch         = 16;         // E-1  (MIDI 16) -> Legato Slide
    m.hammerOnKeyswitch      = 17;         // F-1  (MIDI 17) -> Hammer-On / Pull-Off
    m.palmMuteGateFactor     = 0.56f;
    m.deadNoteGateFactor     = 0.16f;
    m.vibratoCC              = 1;
    m.vibratoDepth           = 52;
    return m;
}

ArticulationMap ArticulationMap::createShreddage3() {
    return createShreddage35Factory();
}

ArticulationMap ArticulationMap::createShreddage3Velocity() {
    return createShreddage35VelSplit6Str();
}

ArticulationMap ArticulationMap::createShreddage35Factory() {
    // Impact Soundworks Shreddage 3 / 3.5 — 6-String Guitars (Telos, Stratus, Rogue, Legacy, Archtop)
    // Kontakt Middle C = C3 (MIDI 60), 6-String Open Low E1 = MIDI 40.
    // 6-String S3/S3.5 Articulation Keyswitches live in Octave 0 (C0 = MIDI 24 .. A0 = MIDI 33):
    //   C0  (24) = Sustain
    //   C#0 (25) = Mute (Palm Mute) — velocity also controls mute tightness (kept in 20..58 for tight realistic chug)
    //   D0  (26) = Staccato / Slide
    //   D#0 (27) = Power Chord Sustain | E0 (28) = Power Chord Mute | F0 (29) = Power Chord Staccato
    //   G0  (31) = Choke | G#0 (32) = Harmonics | A0 (33) = Tapping / Pinch
    ArticulationMap m = createStandard();
    m.presetName = "Shreddage 3.5 - 6-String (Telos/Stratus/Rogue: KS C0/C#0)";
    m.pitchBendRangeSemitones = 2;
    m.midiOctaveOffset = 0;              // Standard guitar E2 (MIDI 40) = Kontakt E1
    m.useVelocityArticulationRanges = true;
    m.nonLatchingKeyswitches = false;    // Shreddage 3.5 TACT keyswitches latch by default (KS (L))
    m.useNativeLegatoHopo = true;        // Overlapping notes trigger S3.5 Hammer-On / Pull-Off natively
    m.useNativeLegatoSlide = true;       // Overlapping notes + Slide KS trigger S3.5 Legato Slide
    m.midiGuitarModePerString = false;
    m.useSustainPedalForLetRing = true;  // CC#64 Sustain Pedal holds Let Ring passages
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 22;   // Tightest choke/dead velocity band
    m.palmMuteVelMin = 20;   m.palmMuteVelMax = 58;   // Realistic tight mute dynamics (also works if TACT velocity split is on!)
    m.sustainVelMin  = 64;   m.sustainVelMax  = 120;  // Full sustain velocity band
    m.squealVelMin   = 121;  m.squealVelMax   = 127;  // Top velocity layer for Pinch/Squeal
    m.sustainKeyswitch       = 24;       // Kontakt C0  (MIDI 24) -> Sustain
    m.palmMuteKeyswitch      = 25;       // Kontakt C#0 (MIDI 25) -> Palm Mute (Mute)
    m.slideKeyswitch         = 26;       // Kontakt D0  (MIDI 26) -> Slide / Staccato
    m.deadNoteKeyswitch      = 31;       // Kontakt G0  (MIDI 31) -> Choke / Dead Note
    m.harmonicKeyswitch      = 32;       // Kontakt G#0 (MIDI 32) -> Natural Harmonics
    m.pinchHarmonicKeyswitch = 33;       // Kontakt A0  (MIDI 33) -> Pinch Harmonics / Tapping
    m.hammerOnKeyswitch      = -1;       // Handled natively by S3.5 Legato overlap engine
    m.downstrokeKeyswitch    = -1;
    m.upstrokeKeyswitch      = -1;
    m.strumSpreadQuarters    = 0.028f;
    m.palmMuteGateFactor     = 0.52f;
    m.palmMuteVelocityScale  = 0.55f;
    m.deadNoteGateFactor     = 0.16f;
    m.deadNoteVelocityScale  = 0.35f;
    m.hammerVelocityScale    = 0.88f;
    m.vibratoCC              = 1;        // CC#1 Mod Wheel -> Shreddage 3.5 Vibrato
    m.vibratoDepth           = 72;
    return m;
}

ArticulationMap ArticulationMap::createShreddage35VelSplit6Str() {
    // Shreddage 3 / 3.5 — 6-String Velocity-Split Snapshot (C0 shared: Vel 1-58 Mute / 64-119 Sustain)
    ArticulationMap m = createShreddage35Factory();
    m.presetName = "Shreddage 3.5 - 6-String Vel Split (C0: 1-58 PM / 64-119 Sus)";
    m.sustainKeyswitch       = 24;       // Kontakt C0 (MIDI 24)
    m.palmMuteKeyswitch      = 24;       // Same base KS C0, selected strictly via Vel 16-58
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 22;
    m.palmMuteVelMin = 16;   m.palmMuteVelMax = 58;
    m.sustainVelMin  = 64;   m.sustainVelMax  = 119;
    m.squealVelMin   = 120;  m.squealVelMax   = 127;
    return m;
}

ArticulationMap ArticulationMap::createShreddage35Keyswitch() {
    // Impact Soundworks Shreddage 3 / 3.5 — 7/8-String Extended Range (Hydra, Argent, Serpent, Jupiter)
    // Because 7/8-string guitars play down to B0 (35) / F#0 (30) / C#0 (25), keyswitches shift down 1 octave to C-1..A-1 (MIDI 12..21).
    ArticulationMap m = createShreddage35Factory();
    m.presetName = "Shreddage 3.5 - 7/8-String (Hydra/Argent/Serpent: KS C-1/C#-1)";
    m.sustainKeyswitch       = 12;       // Kontakt C-1  (MIDI 12) -> Sustain
    m.palmMuteKeyswitch      = 13;       // Kontakt C#-1 (MIDI 13) -> Palm Mute (Mute)
    m.slideKeyswitch         = 14;       // Kontakt D-1  (MIDI 14) -> Slide
    m.deadNoteKeyswitch      = 19;       // Kontakt G-1  (MIDI 19) -> Choke
    m.harmonicKeyswitch      = 20;       // Kontakt G#-1 (MIDI 20) -> Harmonics
    m.pinchHarmonicKeyswitch = 21;       // Kontakt A-1  (MIDI 21) -> Pinch Harmonics
    return m;
}

ArticulationMap ArticulationMap::createShreddage35VelSplit8Str() {
    // Shreddage 3 / 3.5 — 7/8-String Velocity-Split Snapshot (C-1 shared: Vel 1-58 Mute / 64-119 Sustain)
    ArticulationMap m = createShreddage35Keyswitch();
    m.presetName = "Shreddage 3.5 - 7/8-String Vel Split (C-1: 1-58 PM / 64-119 Sus)";
    m.sustainKeyswitch       = 12;       // Kontakt C-1 (MIDI 12)
    m.palmMuteKeyswitch      = 12;       // Same base KS C-1, selected strictly via Vel 16-58
    m.palmMuteVelMin = 16;   m.palmMuteVelMax = 58;
    m.sustainVelMin  = 64;   m.sustainVelMax  = 119;
    m.squealVelMin   = 120;  m.squealVelMax   = 127;
    return m;
}

ArticulationMap ArticulationMap::createShreddage35PowerChords() {
    // Shreddage 3 / 3.5 — 6-String Power Chords (D#0 Power Chord Sustain / E0 Power Chord Mute)
    ArticulationMap m = createShreddage35Factory();
    m.presetName = "Shreddage 3.5 - Power Chords 6-String (D#0 Sus / E0 PM)";
    m.sustainKeyswitch       = 27;       // Kontakt D#0 (MIDI 27) -> Power Chord Sustain
    m.palmMuteKeyswitch      = 28;       // Kontakt E0  (MIDI 28) -> Power Chord Mute
    m.slideKeyswitch         = 26;       // Kontakt D0  (MIDI 26) -> Slide
    m.deadNoteKeyswitch      = 31;       // Kontakt G0  (MIDI 31) -> Choke
    m.harmonicKeyswitch      = 32;       // Kontakt G#0 (MIDI 32) -> Harmonics
    m.pinchHarmonicKeyswitch = 33;       // Kontakt A0  (MIDI 33) -> Pinch Harmonics
    m.palmMuteVelMin = 18;   m.palmMuteVelMax = 58;
    m.sustainVelMin  = 64;   m.sustainVelMax  = 122;
    m.palmMuteGateFactor     = 0.48f;
    return m;
}

ArticulationMap ArticulationMap::createShreddage35Bass() {
    // Shreddage 3 / 3.5 Bass (Abyss, Precision, Fretless — C-1 Sustain / C#-1 Mute, below Low E1 = MIDI 28)
    ArticulationMap m = createShreddage35Keyswitch();
    m.presetName = "Shreddage 3.5 Bass (Abyss / Precision - KS C-1/C#-1)";
    m.deadNoteVelMin = 1;    m.deadNoteVelMax = 22;
    m.palmMuteVelMin = 16;   m.palmMuteVelMax = 58;
    m.sustainVelMin  = 64;   m.sustainVelMax  = 125;
    m.squealVelMin   = 126;  m.squealVelMax   = 127;
    m.palmMuteGateFactor     = 0.56f;
    m.vibratoDepth           = 54;
    return m;
}

ArticulationMap ArticulationMap::createOdinII() {
    ArticulationMap m = createStandard();
    m.presetName = "Odin II / Metal Guitar";
    m.pitchBendRangeSemitones = 2;
    m.useNativeLegatoHopo = true;
    m.sustainKeyswitch = 24;   // C1
    m.palmMuteKeyswitch = 25;  // C#1
    m.deadNoteKeyswitch = 26;  // D1
    m.hammerOnKeyswitch = 27;  // D#1
    m.slideKeyswitch = 28;     // E1
    m.harmonicKeyswitch = 29;  // F1
    m.palmMuteGateFactor = 0.50f;
    return m;
}

ArticulationMap ArticulationMap::createOud() {
    ArticulationMap m = createStandard();
    m.presetName = "Oud / Ud (Kontakt +1 Oct, Natural Dynamics)";
    m.pitchBendRangeSemitones = 2;
    m.midiOctaveOffset = 1; // +1 octave (C#3..D5+) to match Kontakt Middle East / Ethno World / Silk Oud key ranges!
    m.useVelocityArticulationRanges = false;
    m.useNativeLegatoHopo = true;
    m.useNativeLegatoSlide = false; // Smooth continuous fretless pitch-bend slide!
    m.midiGuitarModePerString = false;
    m.useSustainPedalForLetRing = true;
    m.strumSpreadQuarters = 0.026f;
    m.palmMuteGateFactor = 0.45f;
    m.deadNoteGateFactor = 0.14f;
    m.vibratoCC = 1;
    m.vibratoDepth = 64;
    return m;
}

static Duration denominatorToDuration(int den) {
    switch (den) {
        case 1:  return Duration::Whole;
        case 2:  return Duration::Half;
        case 4:  return Duration::Quarter;
        case 8:  return Duration::Eighth;
        case 16: return Duration::Sixteenth;
        case 32: return Duration::ThirtySecond;
        default: return Duration::Quarter;
    }
}

static void appendRestsForQuarters(std::vector<Beat>& beats, double quarters) {
    static const std::pair<Duration, double> table[] = {
        { Duration::Whole, 4.0 },
        { Duration::Half, 2.0 },
        { Duration::Quarter, 1.0 },
        { Duration::Eighth, 0.5 },
        { Duration::Sixteenth, 0.25 },
        { Duration::ThirtySecond, 0.125 }
    };
    double rem = quarters;
    int guard = 0;
    while (rem >= 0.125 - 1e-4 && guard++ < 64) {
        bool placed = false;
        for (const auto& [dur, len] : table) {
            if (len <= rem + 1e-4) {
                Beat r;
                r.duration = dur;
                r.isRest = true;
                beats.push_back(r);
                rem -= len;
                placed = true;
                break;
            }
        }
        if (!placed) break;
    }
}

void Measure::normalizeToCapacity() {
    double cap = getCapacityInQuarters();
    if (cap <= 0.0) cap = 4.0;

    // Trim beats that exceed capacity
    double acc = 0.0;
    std::vector<Beat> fitted;
    for (auto& b : beats) {
        double len = b.getQuarterLength();
        if (acc + len <= cap + 1e-4) {
            fitted.push_back(b);
            acc += len;
        } else {
            double rem = cap - acc;
            if (rem >= 0.125 - 1e-4) {
                // Shrink this beat to fit remaining capacity if possible
                static const Duration durs[] = {
                    Duration::Whole, Duration::Half, Duration::Quarter,
                    Duration::Eighth, Duration::Sixteenth, Duration::ThirtySecond
                };
                for (Duration d : durs) {
                    double dl = durationToQuarters(d, false, 1, 1);
                    if (dl <= rem + 1e-4) {
                        Beat trimmed = b;
                        trimmed.duration = d;
                        trimmed.isDotted = false;
                        trimmed.tupletNumerator = 1;
                        trimmed.tupletDenominator = 1;
                        fitted.push_back(trimmed);
                        acc += dl;
                        break;
                    }
                }
            }
            break;
        }
    }

    // If empty, fill with beat-unit rests (e.g. 4 Quarter rests in 4/4) rather than a single Whole rest
    // so the user can immediately enter multiple notes across the bar.
    if (fitted.empty()) {
        Beat r;
        r.duration = denominatorToDuration(timeSigDenominator);
        r.isRest = true;
        for (int k = 0; k < std::max(1, timeSigNumerator); ++k)
            fitted.push_back(r);
    } else {
        // Fill any remaining gap with clean rests
        double rem = cap - acc;
        if (rem >= 0.125 - 1e-4)
            appendRestsForQuarters(fitted, rem);
    }
    beats = std::move(fitted);
}

static Measure makeEmptyMeasure(int num = 4, int den = 4) {
    Measure m;
    m.timeSigNumerator = std::max(1, num);
    m.timeSigDenominator = std::max(1, den);
    Beat b;
    b.duration = denominatorToDuration(m.timeSigDenominator);
    b.isRest = true;
    for (int i = 0; i < m.timeSigNumerator; ++i)
        m.beats.push_back(b);
    return m;
}

Track Track::createGuitar6String(const juce::String& trackName, juce::Colour col) {
    Track t;
    t.id = juce::Uuid().toString();
    t.name = trackName;
    t.colour = col;
    t.clef = ClefType::TrebleGuitar;
    t.stringTuning = { 64, 59, 55, 50, 45, 40 }; // E4 B3 G3 D3 A2 E2
    t.fxPlugins.resize(4);
    return t;
}

Track Track::createGuitar7String(const juce::String& trackName, juce::Colour col) {
    Track t = createGuitar6String(trackName, col);
    t.stringTuning = { 64, 59, 55, 50, 45, 40, 35 }; // E4..B1
    return t;
}

Track Track::createGuitar8String(const juce::String& trackName, juce::Colour col) {
    Track t = createGuitar6String(trackName, col);
    t.stringTuning = { 64, 59, 55, 50, 45, 40, 35, 30 }; // E4..F#1
    return t;
}

Track Track::createDropDGuitar(const juce::String& trackName, juce::Colour col) {
    Track t = createGuitar6String(trackName, col);
    t.stringTuning = { 64, 59, 55, 50, 45, 38 }; // E4 B3 G3 D3 A2 D2
    return t;
}

Track Track::createBass4String(const juce::String& trackName, juce::Colour col) {
    Track t;
    t.id = juce::Uuid().toString();
    t.name = trackName;
    t.colour = col;
    t.clef = ClefType::Bass;
    t.stringTuning = { 43, 38, 33, 28 }; // G2 D2 A1 E1
    t.articulation = ArticulationMap::createOrangeTreeEvolutionBass();
    t.fxPlugins.resize(4);
    return t;
}

Track Track::createBass5String(const juce::String& trackName, juce::Colour col) {
    Track t = createBass4String(trackName, col);
    t.stringTuning = { 43, 38, 33, 28, 23 }; // G2 D2 A1 E1 B0
    return t;
}

Track Track::createTurkishOud(const juce::String& trackName, juce::Colour col) {
    Track t;
    t.id = juce::Uuid().toString();
    t.name = trackName;
    t.colour = col;
    t.isOud = true;
    t.clef = ClefType::TrebleGuitar;
    t.fretCount = 15; // Fretless Oud playable neck span (0..15 semitones)
    // Standard Turkish Oud (Bolahenk, High -> Low): D4 A3 E3 B2 F#2 C#2
    t.stringTuning = { 62, 57, 52, 47, 42, 37 };
    t.articulation = ArticulationMap::createOud();
    t.fxPlugins.resize(4);
    return t;
}

Track Track::createArabicOud(const juce::String& trackName, juce::Colour col) {
    Track t = createTurkishOud(trackName, col);
    // Standard Arabic Oud (High -> Low): C4 G3 D3 A2 F2 C2
    t.stringTuning = { 60, 55, 50, 45, 41, 36 };
    return t;
}

Track Track::createDrums(const juce::String& trackName, juce::Colour col) {
    Track t;
    t.id = juce::Uuid().toString();
    t.name = trackName;
    t.colour = col;
    t.isPercussion = true;
    t.midiChannel = 10;
    t.fretCount = 87; // GM Percussion MIDI notes 27..87
    t.clef = ClefType::Percussion;
    t.articulation = ArticulationMap::createStandard();
    // 6 drum lanes (top to bottom): Cymbals (49), Hi-Hat (42), High Toms (48), Snare (38), Low Toms (45), Kick (36)
    t.stringTuning = { 49, 42, 48, 38, 45, 36 };
    t.fxPlugins.resize(4);
    return t;
}

void Song::ensureUniformMeasureCount() {
    int maxM = std::max(1, getMeasureCount());
    // Capture reference time signature per measure index from existing tracks
    std::vector<std::pair<int, int>> refTimeSigs(static_cast<size_t>(maxM), { 4, 4 });
    for (int m = 0; m < maxM; ++m) {
        for (const auto& t : tracks) {
            if (m < static_cast<int>(t.measures.size())) {
                refTimeSigs[static_cast<size_t>(m)] = {
                    std::max(1, t.measures[static_cast<size_t>(m)].timeSigNumerator),
                    std::max(1, t.measures[static_cast<size_t>(m)].timeSigDenominator)
                };
                break;
            }
        }
    }
    for (auto& t : tracks) {
        while (static_cast<int>(t.measures.size()) < maxM) {
            auto ts = refTimeSigs[t.measures.size()];
            t.measures.push_back(makeEmptyMeasure(ts.first, ts.second));
        }
        if (t.fxPlugins.size() < 4)
            t.fxPlugins.resize(4);
    }
}

void Song::appendMeasure(int num, int den) {
    for (auto& t : tracks)
        t.measures.push_back(makeEmptyMeasure(num, den));
}

void Song::insertMeasureAt(int index, int num, int den) {
    for (auto& t : tracks) {
        int clamped = std::clamp(index, 0, static_cast<int>(t.measures.size()));
        t.measures.insert(t.measures.begin() + clamped, makeEmptyMeasure(num, den));
    }
}

void Song::deleteMeasureAt(int index) {
    if (getMeasureCount() <= 1)
        return;
    for (auto& t : tracks) {
        if (index >= 0 && index < static_cast<int>(t.measures.size()))
            t.measures.erase(t.measures.begin() + index);
    }
}

void Song::setMeasureTimeSignature(int measureIdx, int num, int den) {
    num = std::clamp(num, 1, 16);
    den = (den == 2 || den == 4 || den == 8 || den == 16) ? den : 4;
    for (auto& t : tracks) {
        if (measureIdx >= 0 && measureIdx < static_cast<int>(t.measures.size())) {
            auto& m = t.measures[static_cast<size_t>(measureIdx)];
            m.timeSigNumerator = num;
            m.timeSigDenominator = den;
            m.normalizeToCapacity();
        }
    }
}

double Song::getMeasureTempo(int measureIdx) const {
    double current = tempo;
    if (tracks.empty())
        return current;
    const auto& refTrack = tracks.front();
    int limit = std::min(measureIdx, static_cast<int>(refTrack.measures.size()) - 1);
    for (int i = 0; i <= limit; ++i) {
        if (refTrack.measures[static_cast<size_t>(i)].tempoOverride > 1.0)
            current = refTrack.measures[static_cast<size_t>(i)].tempoOverride;
    }
    return current;
}

static juce::var pluginSlotToJson(const PluginSlotState& p) {
    auto* obj = new juce::DynamicObject();
    obj->setProperty("pluginName", p.pluginName);
    obj->setProperty("pluginIdentifier", p.pluginIdentifier);
    obj->setProperty("fileOrIdentifier", p.fileOrIdentifier);
    obj->setProperty("bypassed", p.bypassed);
    obj->setProperty("stateBase64", p.stateBase64);
    return juce::var(obj);
}

static PluginSlotState pluginSlotFromJson(const juce::var& v) {
    PluginSlotState p;
    if (auto* obj = v.getDynamicObject()) {
        p.pluginName = obj->getProperty("pluginName").toString();
        p.pluginIdentifier = obj->getProperty("pluginIdentifier").toString();
        p.fileOrIdentifier = obj->getProperty("fileOrIdentifier").toString();
        p.bypassed = static_cast<bool>(obj->getProperty("bypassed"));
        p.stateBase64 = obj->getProperty("stateBase64").toString();
    }
    return p;
}

static juce::var articulationToJson(const ArticulationMap& a) {
    auto* obj = new juce::DynamicObject();
    obj->setProperty("presetName", a.presetName);
    obj->setProperty("pitchBendRangeSemitones", a.pitchBendRangeSemitones);
    obj->setProperty("midiOctaveOffset", a.midiOctaveOffset);
    obj->setProperty("useVelocityArticulationRanges", a.useVelocityArticulationRanges);
    obj->setProperty("nonLatchingKeyswitches", a.nonLatchingKeyswitches);
    obj->setProperty("useNativeLegatoHopo", a.useNativeLegatoHopo);
    obj->setProperty("useNativeLegatoSlide", a.useNativeLegatoSlide);
    obj->setProperty("midiGuitarModePerString", a.midiGuitarModePerString);
    obj->setProperty("mpeMode", a.mpeMode);
    obj->setProperty("sendPitchBendRangeRpn", a.sendPitchBendRangeRpn);
    obj->setProperty("useSustainPedalForLetRing", a.useSustainPedalForLetRing);
    obj->setProperty("deadNoteVelMin", a.deadNoteVelMin);
    obj->setProperty("deadNoteVelMax", a.deadNoteVelMax);
    obj->setProperty("palmMuteVelMin", a.palmMuteVelMin);
    obj->setProperty("palmMuteVelMax", a.palmMuteVelMax);
    obj->setProperty("sustainVelMin", a.sustainVelMin);
    obj->setProperty("sustainVelMax", a.sustainVelMax);
    obj->setProperty("squealVelMin", a.squealVelMin);
    obj->setProperty("squealVelMax", a.squealVelMax);
    obj->setProperty("sustainKeyswitch", a.sustainKeyswitch);
    obj->setProperty("palmMuteKeyswitch", a.palmMuteKeyswitch);
    obj->setProperty("deadNoteKeyswitch", a.deadNoteKeyswitch);
    obj->setProperty("hammerOnKeyswitch", a.hammerOnKeyswitch);
    obj->setProperty("slideKeyswitch", a.slideKeyswitch);
    obj->setProperty("harmonicKeyswitch", a.harmonicKeyswitch);
    obj->setProperty("pinchHarmonicKeyswitch", a.pinchHarmonicKeyswitch);
    obj->setProperty("downstrokeKeyswitch", a.downstrokeKeyswitch);
    obj->setProperty("upstrokeKeyswitch", a.upstrokeKeyswitch);
    obj->setProperty("strumSpreadQuarters", a.strumSpreadQuarters);
    obj->setProperty("palmMuteGateFactor", a.palmMuteGateFactor);
    obj->setProperty("palmMuteVelocityScale", a.palmMuteVelocityScale);
    obj->setProperty("deadNoteGateFactor", a.deadNoteGateFactor);
    obj->setProperty("deadNoteVelocityScale", a.deadNoteVelocityScale);
    obj->setProperty("hammerVelocityScale", a.hammerVelocityScale);
    obj->setProperty("vibratoCC", a.vibratoCC);
    obj->setProperty("vibratoDepth", a.vibratoDepth);
    obj->setProperty("drumMapPresetName", a.drumMapPresetName);
    obj->setProperty("drumMidiOctaveOffset", a.drumMidiOctaveOffset);
    if (!a.drumNoteMap.empty()) {
        auto* dmObj = new juce::DynamicObject();
        for (const auto& [gm, outN] : a.drumNoteMap)
            dmObj->setProperty(juce::String(gm), outN);
        obj->setProperty("drumNoteMap", juce::var(dmObj));
    }
    return juce::var(obj);
}

static ArticulationMap articulationFromJson(const juce::var& v) {
    ArticulationMap a;
    if (auto* obj = v.getDynamicObject()) {
        if (obj->hasProperty("presetName")) a.presetName = obj->getProperty("presetName").toString();
        if (obj->hasProperty("pitchBendRangeSemitones")) a.pitchBendRangeSemitones = std::clamp(static_cast<int>(obj->getProperty("pitchBendRangeSemitones")), 1, 48);
        if (obj->hasProperty("midiOctaveOffset")) a.midiOctaveOffset = std::clamp(static_cast<int>(obj->getProperty("midiOctaveOffset")), -2, 2);
        if (obj->hasProperty("useVelocityArticulationRanges")) a.useVelocityArticulationRanges = static_cast<bool>(obj->getProperty("useVelocityArticulationRanges"));
        if (obj->hasProperty("nonLatchingKeyswitches")) a.nonLatchingKeyswitches = static_cast<bool>(obj->getProperty("nonLatchingKeyswitches"));
        if (obj->hasProperty("useNativeLegatoHopo")) a.useNativeLegatoHopo = static_cast<bool>(obj->getProperty("useNativeLegatoHopo"));
        if (obj->hasProperty("useNativeLegatoSlide")) a.useNativeLegatoSlide = static_cast<bool>(obj->getProperty("useNativeLegatoSlide"));
        if (obj->hasProperty("midiGuitarModePerString")) a.midiGuitarModePerString = static_cast<bool>(obj->getProperty("midiGuitarModePerString"));
        if (obj->hasProperty("mpeMode")) a.mpeMode = static_cast<bool>(obj->getProperty("mpeMode"));
        if (obj->hasProperty("sendPitchBendRangeRpn")) a.sendPitchBendRangeRpn = static_cast<bool>(obj->getProperty("sendPitchBendRangeRpn"));
        if (obj->hasProperty("useSustainPedalForLetRing")) a.useSustainPedalForLetRing = static_cast<bool>(obj->getProperty("useSustainPedalForLetRing"));
        if (obj->hasProperty("deadNoteVelMin")) a.deadNoteVelMin = static_cast<int>(obj->getProperty("deadNoteVelMin"));
        if (obj->hasProperty("deadNoteVelMax")) a.deadNoteVelMax = static_cast<int>(obj->getProperty("deadNoteVelMax"));
        if (obj->hasProperty("palmMuteVelMin")) a.palmMuteVelMin = static_cast<int>(obj->getProperty("palmMuteVelMin"));
        if (obj->hasProperty("palmMuteVelMax")) a.palmMuteVelMax = static_cast<int>(obj->getProperty("palmMuteVelMax"));
        if (obj->hasProperty("sustainVelMin")) a.sustainVelMin = static_cast<int>(obj->getProperty("sustainVelMin"));
        if (obj->hasProperty("sustainVelMax")) a.sustainVelMax = static_cast<int>(obj->getProperty("sustainVelMax"));
        if (obj->hasProperty("squealVelMin")) a.squealVelMin = static_cast<int>(obj->getProperty("squealVelMin"));
        if (obj->hasProperty("squealVelMax")) a.squealVelMax = static_cast<int>(obj->getProperty("squealVelMax"));
        if (obj->hasProperty("sustainKeyswitch")) a.sustainKeyswitch = static_cast<int>(obj->getProperty("sustainKeyswitch"));
        if (obj->hasProperty("palmMuteKeyswitch")) a.palmMuteKeyswitch = static_cast<int>(obj->getProperty("palmMuteKeyswitch"));
        if (obj->hasProperty("deadNoteKeyswitch")) a.deadNoteKeyswitch = static_cast<int>(obj->getProperty("deadNoteKeyswitch"));
        if (obj->hasProperty("hammerOnKeyswitch")) a.hammerOnKeyswitch = static_cast<int>(obj->getProperty("hammerOnKeyswitch"));
        if (obj->hasProperty("slideKeyswitch")) a.slideKeyswitch = static_cast<int>(obj->getProperty("slideKeyswitch"));
        if (obj->hasProperty("harmonicKeyswitch")) a.harmonicKeyswitch = static_cast<int>(obj->getProperty("harmonicKeyswitch"));
        if (obj->hasProperty("pinchHarmonicKeyswitch")) a.pinchHarmonicKeyswitch = static_cast<int>(obj->getProperty("pinchHarmonicKeyswitch"));
        if (obj->hasProperty("downstrokeKeyswitch")) a.downstrokeKeyswitch = static_cast<int>(obj->getProperty("downstrokeKeyswitch"));
        if (obj->hasProperty("upstrokeKeyswitch")) a.upstrokeKeyswitch = static_cast<int>(obj->getProperty("upstrokeKeyswitch"));
        if (obj->hasProperty("strumSpreadQuarters")) a.strumSpreadQuarters = static_cast<float>(obj->getProperty("strumSpreadQuarters"));
        if (obj->hasProperty("palmMuteGateFactor")) a.palmMuteGateFactor = static_cast<float>(obj->getProperty("palmMuteGateFactor"));
        if (obj->hasProperty("palmMuteVelocityScale")) a.palmMuteVelocityScale = static_cast<float>(obj->getProperty("palmMuteVelocityScale"));
        if (obj->hasProperty("deadNoteGateFactor")) a.deadNoteGateFactor = static_cast<float>(obj->getProperty("deadNoteGateFactor"));
        if (obj->hasProperty("deadNoteVelocityScale")) a.deadNoteVelocityScale = static_cast<float>(obj->getProperty("deadNoteVelocityScale"));
        if (obj->hasProperty("hammerVelocityScale")) a.hammerVelocityScale = static_cast<float>(obj->getProperty("hammerVelocityScale"));
        if (obj->hasProperty("vibratoCC")) a.vibratoCC = std::clamp(static_cast<int>(obj->getProperty("vibratoCC")), 0, 127);
        if (obj->hasProperty("vibratoDepth")) a.vibratoDepth = std::clamp(static_cast<int>(obj->getProperty("vibratoDepth")), 0, 127);
        if (obj->hasProperty("drumMapPresetName")) a.drumMapPresetName = obj->getProperty("drumMapPresetName").toString();
        if (obj->hasProperty("drumMidiOctaveOffset")) a.drumMidiOctaveOffset = std::clamp(static_cast<int>(obj->getProperty("drumMidiOctaveOffset")), -2, 2);
        if (auto* dmObj = obj->getProperty("drumNoteMap").getDynamicObject()) {
            a.drumNoteMap.clear();
            for (const auto& prop : dmObj->getProperties()) {
                int gm = prop.name.toString().getIntValue();
                int outN = std::clamp(static_cast<int>(prop.value), 0, 127);
                if (gm >= 0 && gm <= 127)
                    a.drumNoteMap[gm] = outN;
            }
        }
    }
    return a;
}

juce::var Song::toJson() const {
    auto* root = new juce::DynamicObject();
    root->setProperty("formatVersion", 1);
    root->setProperty("title", title);
    root->setProperty("artist", artist);
    root->setProperty("album", album);
    root->setProperty("tempo", tempo);
    root->setProperty("scaleEnabled", scaleEnabled);
    root->setProperty("scaleRootPc", scaleRootPc);
    root->setProperty("scaleIndex", scaleIndex);

    juce::Array<juce::var> tracksArr;
    for (const auto& t : tracks) {
        auto* to = new juce::DynamicObject();
        to->setProperty("id", t.id);
        to->setProperty("name", t.name);
        to->setProperty("colour", t.colour.toString());
        to->setProperty("isPercussion", t.isPercussion);
        to->setProperty("isOud", t.isOud);
        to->setProperty("midiChannel", t.midiChannel);
        to->setProperty("capo", t.capo);
        to->setProperty("fretCount", t.fretCount);
        to->setProperty("clef", static_cast<int>(t.clef));
        to->setProperty("volume", t.volume);
        to->setProperty("pan", t.pan);
        to->setProperty("muted", t.muted);
        to->setProperty("soloed", t.soloed);

        juce::Array<juce::var> tuningArr;
        for (int note : t.stringTuning)
            tuningArr.add(note);
        to->setProperty("stringTuning", tuningArr);

        to->setProperty("articulation", articulationToJson(t.articulation));
        to->setProperty("instrumentPlugin", pluginSlotToJson(t.instrumentPlugin));

        juce::Array<juce::var> fxArr;
        for (const auto& fx : t.fxPlugins)
            fxArr.add(pluginSlotToJson(fx));
        to->setProperty("fxPlugins", fxArr);

        juce::Array<juce::var> measuresArr;
        for (const auto& m : t.measures) {
            auto* mo = new juce::DynamicObject();
            mo->setProperty("timeSigNum", m.timeSigNumerator);
            mo->setProperty("timeSigDen", m.timeSigDenominator);
            mo->setProperty("tempoOverride", m.tempoOverride);
            mo->setProperty("repeatStart", m.repeatStart);
            mo->setProperty("repeatEnd", m.repeatEnd);
            mo->setProperty("repeatCount", m.repeatCount);
            mo->setProperty("markerText", m.markerText);
            if (m.swingSubdivision > 0 && m.swingRatioPct > 50.1f) {
                mo->setProperty("swingSubdivision", m.swingSubdivision);
                mo->setProperty("swingRatioPct", m.swingRatioPct);
            }

            juce::Array<juce::var> beatsArr;
            for (const auto& b : m.beats) {
                auto* bo = new juce::DynamicObject();
                bo->setProperty("duration", static_cast<int>(b.duration));
                bo->setProperty("isDotted", b.isDotted);
                bo->setProperty("isRest", b.isRest);
                bo->setProperty("tupletNum", b.tupletNumerator);
                bo->setProperty("tupletDen", b.tupletDenominator);
                bo->setProperty("downstroke", b.downstroke);
                bo->setProperty("upstroke", b.upstroke);
                bo->setProperty("strumDuration", b.strumDuration);
                bo->setProperty("chordName", b.chordName);
                if (!b.chordDiagramFrets.empty()) {
                    juce::Array<juce::var> cdArr;
                    for (int cf : b.chordDiagramFrets)
                        cdArr.add(cf);
                    bo->setProperty("chordDiagramFrets", cdArr);
                }
                bo->setProperty("textAnnotation", b.textAnnotation);

                juce::Array<juce::var> notesArr;
                for (const auto& n : b.notes) {
                    auto* no = new juce::DynamicObject();
                    no->setProperty("string", n.stringIndex);
                    no->setProperty("fret", n.fret);
                    no->setProperty("tied", n.isTied);
                    no->setProperty("dead", n.isDead);
                    no->setProperty("ghost", n.isGhost);
                    no->setProperty("accent", n.isAccent);
                    no->setProperty("heavyAccent", n.isHeavyAccent);
                    no->setProperty("palmMute", n.isPalmMute);
                    no->setProperty("letRing", n.isLetRing);
                    no->setProperty("vibrato", n.isVibrato);
                    no->setProperty("hopo", n.isHammerOnPullOff);
                    no->setProperty("staccato", n.isStaccato);
                    no->setProperty("bendType", static_cast<int>(n.bendType));
                    no->setProperty("bendSemitones", n.bendSemitones);
                    if (!n.bendPoints.empty()) {
                        juce::Array<juce::var> bpArr;
                        for (const auto& bp : n.bendPoints) {
                            auto* bpo = new juce::DynamicObject();
                            bpo->setProperty("p", bp.position);
                            bpo->setProperty("s", bp.semitones);
                            if (bp.vibrato) bpo->setProperty("v", true);
                            bpArr.add(juce::var(bpo));
                        }
                        no->setProperty("bendPoints", bpArr);
                    }
                    if (std::abs(n.bendCurveSmoothness - 0.65f) > 0.01f)
                        no->setProperty("bendCurveSmoothness", n.bendCurveSmoothness);
                    if (n.bendVibratoOnPeak)
                        no->setProperty("bendVibratoOnPeak", true);
                    no->setProperty("slideType", static_cast<int>(n.slideType));
                    no->setProperty("harmonicType", static_cast<int>(n.harmonicType));
                    no->setProperty("dynamic", static_cast<int>(n.dynamic));
                    no->setProperty("velocityOverride", n.velocityOverride);
                    if (std::abs(n.humanizeTimingMs) > 0.01f)
                        no->setProperty("humanizeTimingMs", n.humanizeTimingMs);
                    if (std::abs(n.humanizeDurationScale - 1.0f) > 0.005f)
                        no->setProperty("humanizeDurationScale", n.humanizeDurationScale);
                    if (std::abs(n.swingShiftQuarters) > 0.0005f)
                        no->setProperty("swingShiftQuarters", n.swingShiftQuarters);
                    if (std::abs(n.swingGateScale - 1.0f) > 0.005f)
                        no->setProperty("swingGateScale", n.swingGateScale);
                    if (n.swingVelocityDelta != 0)
                        no->setProperty("swingVelocityDelta", n.swingVelocityDelta);
                    notesArr.add(juce::var(no));
                }
                bo->setProperty("notes", notesArr);
                beatsArr.add(juce::var(bo));
            }
            mo->setProperty("beats", beatsArr);
            measuresArr.add(juce::var(mo));
        }
        to->setProperty("measures", measuresArr);
        tracksArr.add(juce::var(to));
    }
    root->setProperty("tracks", tracksArr);
    return juce::var(root);
}

bool Song::fromJson(const juce::var& v, Song& outSong) {
    auto* root = v.getDynamicObject();
    if (!root)
        return false;

    auto sanitizeDuration = [](int raw) -> Duration {
        switch (raw) {
            case 1: return Duration::Whole;
            case 2: return Duration::Half;
            case 4: return Duration::Quarter;
            case 8: return Duration::Eighth;
            case 16: return Duration::Sixteenth;
            case 32: return Duration::ThirtySecond;
            default: return Duration::Quarter;
        }
    };
    auto sanitizeTimeSigDen = [](int raw) -> int {
        switch (raw) {
            case 1: case 2: case 4: case 8: case 16: case 32: return raw;
            default: return 4;
        }
    };

    Song s;
    if (root->hasProperty("title"))  s.title  = root->getProperty("title").toString();
    if (root->hasProperty("artist")) s.artist = root->getProperty("artist").toString();
    if (root->hasProperty("album"))  s.album  = root->getProperty("album").toString();
    if (root->hasProperty("tempo"))
        s.tempo = std::clamp(static_cast<double>(root->getProperty("tempo")), 20.0, 360.0);
    if (root->hasProperty("scaleEnabled"))
        s.scaleEnabled = static_cast<bool>(root->getProperty("scaleEnabled"));
    if (root->hasProperty("scaleRootPc"))
        s.scaleRootPc = ((static_cast<int>(root->getProperty("scaleRootPc")) % 12) + 12) % 12;
    if (root->hasProperty("scaleIndex"))
        s.scaleIndex = std::max(0, static_cast<int>(root->getProperty("scaleIndex")));

    if (auto* tracksArr = root->getProperty("tracks").getArray()) {
        for (const auto& tv : *tracksArr) {
            auto* to = tv.getDynamicObject();
            if (!to) continue;

            Track t;
            t.id = to->getProperty("id").toString();
            if (t.id.isEmpty()) t.id = juce::Uuid().toString();
            if (to->hasProperty("name")) t.name = to->getProperty("name").toString();
            if (to->hasProperty("colour")) {
                auto colStr = to->getProperty("colour").toString();
                if (colStr.isNotEmpty()) t.colour = juce::Colour::fromString(colStr);
            }
            if (to->hasProperty("isPercussion")) t.isPercussion = static_cast<bool>(to->getProperty("isPercussion"));
            if (to->hasProperty("isOud")) t.isOud = static_cast<bool>(to->getProperty("isOud"));
            if (to->hasProperty("midiChannel"))
                t.midiChannel = std::clamp(static_cast<int>(to->getProperty("midiChannel")), 1, 16);
            if (to->hasProperty("capo"))
                t.capo = std::clamp(static_cast<int>(to->getProperty("capo")), 0, 12);
            if (t.isPercussion) {
                t.fretCount = 87;
            } else if (to->hasProperty("fretCount")) {
                t.fretCount = std::clamp(static_cast<int>(to->getProperty("fretCount")), 12, 30);
            } else {
                t.fretCount = t.isOud ? 15 : 24;
            }
            if (to->hasProperty("clef")) {
                int c = static_cast<int>(to->getProperty("clef"));
                t.clef = (c >= 0 && c <= 2) ? static_cast<ClefType>(c) : ClefType::TrebleGuitar;
            }
            if (to->hasProperty("volume")) t.volume = std::clamp(static_cast<float>(to->getProperty("volume")), 0.0f, 2.0f);
            if (to->hasProperty("pan"))    t.pan    = std::clamp(static_cast<float>(to->getProperty("pan")), -1.0f, 1.0f);
            if (to->hasProperty("muted"))  t.muted  = static_cast<bool>(to->getProperty("muted"));
            if (to->hasProperty("soloed")) t.soloed = static_cast<bool>(to->getProperty("soloed"));

            t.stringTuning.clear();
            if (auto* tuningArr = to->getProperty("stringTuning").getArray()) {
                for (const auto& sv : *tuningArr)
                    t.stringTuning.push_back(std::clamp(static_cast<int>(sv), 0, 127));
            }
            if (t.stringTuning.empty())
                t.stringTuning = { 64, 59, 55, 50, 45, 40 };

            t.articulation = articulationFromJson(to->getProperty("articulation"));
            // Older .tabio Oud files saved before midiOctaveOffset existed default to +1 octave for Kontakt Oud compatibility
            if (t.isOud) {
                auto* artObj = to->getProperty("articulation").getDynamicObject();
                if (!artObj || !artObj->hasProperty("midiOctaveOffset"))
                    t.articulation.midiOctaveOffset = 1;
            }
            t.instrumentPlugin = pluginSlotFromJson(to->getProperty("instrumentPlugin"));

            t.fxPlugins.clear();
            if (auto* fxArr = to->getProperty("fxPlugins").getArray()) {
                for (const auto& fv : *fxArr)
                    t.fxPlugins.push_back(pluginSlotFromJson(fv));
            }
            if (t.fxPlugins.size() < 4)
                t.fxPlugins.resize(4);

            const int numStrings = std::max(1, t.getStringCount());
            const int maxFret = t.isPercussion ? 127 : t.fretCount;

            if (auto* measuresArr = to->getProperty("measures").getArray()) {
                for (const auto& mv : *measuresArr) {
                    auto* mo = mv.getDynamicObject();
                    if (!mo) continue;
                    Measure m;
                    if (mo->hasProperty("timeSigNum"))
                        m.timeSigNumerator = std::clamp(static_cast<int>(mo->getProperty("timeSigNum")), 1, 32);
                    if (mo->hasProperty("timeSigDen"))
                        m.timeSigDenominator = sanitizeTimeSigDen(static_cast<int>(mo->getProperty("timeSigDen")));
                    if (mo->hasProperty("tempoOverride"))
                        m.tempoOverride = static_cast<double>(mo->getProperty("tempoOverride"));
                    if (mo->hasProperty("repeatStart")) m.repeatStart = static_cast<bool>(mo->getProperty("repeatStart"));
                    if (mo->hasProperty("repeatEnd"))   m.repeatEnd   = static_cast<bool>(mo->getProperty("repeatEnd"));
                    if (mo->hasProperty("repeatCount")) m.repeatCount = std::max(2, static_cast<int>(mo->getProperty("repeatCount")));
                    if (mo->hasProperty("markerText"))  m.markerText  = mo->getProperty("markerText").toString();
                    if (mo->hasProperty("swingSubdivision")) {
                        int swSub = static_cast<int>(mo->getProperty("swingSubdivision"));
                        m.swingSubdivision = (swSub == 8 || swSub == 16) ? swSub : 0;
                    }
                    if (mo->hasProperty("swingRatioPct"))
                        m.swingRatioPct = std::clamp(static_cast<float>(mo->getProperty("swingRatioPct")), 50.0f, 78.0f);

                    if (auto* beatsArr = mo->getProperty("beats").getArray()) {
                        for (const auto& bv : *beatsArr) {
                            auto* bo = bv.getDynamicObject();
                            if (!bo) continue;
                            Beat b;
                            if (bo->hasProperty("duration"))
                                b.duration = sanitizeDuration(static_cast<int>(bo->getProperty("duration")));
                            if (bo->hasProperty("isDotted"))   b.isDotted = static_cast<bool>(bo->getProperty("isDotted"));
                            if (bo->hasProperty("isRest"))     b.isRest   = static_cast<bool>(bo->getProperty("isRest"));
                            if (bo->hasProperty("tupletNum"))  b.tupletNumerator   = std::clamp(static_cast<int>(bo->getProperty("tupletNum")), 1, 16);
                            if (bo->hasProperty("tupletDen"))  b.tupletDenominator = std::clamp(static_cast<int>(bo->getProperty("tupletDen")), 1, 16);
                            if (bo->hasProperty("downstroke")) b.downstroke = static_cast<bool>(bo->getProperty("downstroke"));
                            if (bo->hasProperty("upstroke"))   b.upstroke   = static_cast<bool>(bo->getProperty("upstroke"));
                            if (bo->hasProperty("strumDuration"))
                                b.strumDuration = std::clamp(static_cast<int>(bo->getProperty("strumDuration")), 4, 128);
                            if (bo->hasProperty("chordName"))  b.chordName = bo->getProperty("chordName").toString();
                            if (auto* cdArr = bo->getProperty("chordDiagramFrets").getArray()) {
                                for (const auto& cv : *cdArr)
                                    b.chordDiagramFrets.push_back(static_cast<int>(cv));
                            }
                            if (bo->hasProperty("textAnnotation")) b.textAnnotation = bo->getProperty("textAnnotation").toString();

                            if (auto* notesArr = bo->getProperty("notes").getArray()) {
                                for (const auto& nv : *notesArr) {
                                    auto* no = nv.getDynamicObject();
                                    if (!no) continue;
                                    Note n;
                                    n.stringIndex = std::clamp(static_cast<int>(no->getProperty("string")), 0, numStrings - 1);
                                    n.fret = std::clamp(static_cast<int>(no->getProperty("fret")), 0, maxFret);
                                    n.isTied = static_cast<bool>(no->getProperty("tied"));
                                    n.isDead = static_cast<bool>(no->getProperty("dead"));
                                    n.isGhost = static_cast<bool>(no->getProperty("ghost"));
                                    n.isAccent = static_cast<bool>(no->getProperty("accent"));
                                    n.isHeavyAccent = static_cast<bool>(no->getProperty("heavyAccent"));
                                    n.isPalmMute = static_cast<bool>(no->getProperty("palmMute"));
                                    n.isLetRing = static_cast<bool>(no->getProperty("letRing"));
                                    n.isVibrato = static_cast<bool>(no->getProperty("vibrato"));
                                    n.isHammerOnPullOff = static_cast<bool>(no->getProperty("hopo"));
                                    n.isStaccato = static_cast<bool>(no->getProperty("staccato"));
                                    if (no->hasProperty("bendType")) {
                                        int bt = static_cast<int>(no->getProperty("bendType"));
                                        n.bendType = (bt >= 0 && bt <= 6) ? static_cast<BendType>(bt) : BendType::None;
                                    }
                                    if (no->hasProperty("bendSemitones"))
                                        n.bendSemitones = std::clamp(static_cast<float>(no->getProperty("bendSemitones")), 0.0f, 12.0f);
                                    if (auto* bpArr = no->getProperty("bendPoints").getArray()) {
                                        for (const auto& bpv : *bpArr) {
                                            if (auto* bpo = bpv.getDynamicObject()) {
                                                BendPoint bp;
                                                bp.position = std::clamp(static_cast<float>(bpo->getProperty("p")), 0.0f, 1.0f);
                                                bp.semitones = std::clamp(static_cast<float>(bpo->getProperty("s")), 0.0f, 6.0f);
                                                bp.vibrato = static_cast<bool>(bpo->getProperty("v"));
                                                n.bendPoints.push_back(bp);
                                            }
                                        }
                                    }
                                    if (no->hasProperty("bendCurveSmoothness"))
                                        n.bendCurveSmoothness = std::clamp(static_cast<float>(no->getProperty("bendCurveSmoothness")), 0.0f, 1.0f);
                                    if (no->hasProperty("bendVibratoOnPeak"))
                                        n.bendVibratoOnPeak = static_cast<bool>(no->getProperty("bendVibratoOnPeak"));
                                    if (no->hasProperty("slideType")) {
                                        int st = static_cast<int>(no->getProperty("slideType"));
                                        n.slideType = (st >= 0 && st <= 6) ? static_cast<SlideType>(st) : SlideType::None;
                                    }
                                    if (no->hasProperty("harmonicType")) {
                                        int ht = static_cast<int>(no->getProperty("harmonicType"));
                                        n.harmonicType = (ht >= 0 && ht <= 4) ? static_cast<HarmonicType>(ht) : HarmonicType::None;
                                    }
                                    if (no->hasProperty("dynamic")) {
                                        int dy = static_cast<int>(no->getProperty("dynamic"));
                                        n.dynamic = (dy >= 0 && dy <= 7) ? static_cast<Dynamic>(dy) : Dynamic::MF;
                                    }
                                    if (no->hasProperty("velocityOverride"))
                                        n.velocityOverride = std::clamp(static_cast<int>(no->getProperty("velocityOverride")), -1, 127);
                                    if (no->hasProperty("humanizeTimingMs"))
                                        n.humanizeTimingMs = std::clamp(static_cast<float>(no->getProperty("humanizeTimingMs")), -60.0f, 60.0f);
                                    if (no->hasProperty("humanizeDurationScale"))
                                        n.humanizeDurationScale = std::clamp(static_cast<float>(no->getProperty("humanizeDurationScale")), 0.4f, 1.5f);
                                    if (no->hasProperty("swingShiftQuarters"))
                                        n.swingShiftQuarters = std::clamp(static_cast<float>(no->getProperty("swingShiftQuarters")), -0.35f, 0.35f);
                                    if (no->hasProperty("swingGateScale"))
                                        n.swingGateScale = std::clamp(static_cast<float>(no->getProperty("swingGateScale")), 0.45f, 1.6f);
                                    if (no->hasProperty("swingVelocityDelta"))
                                        n.swingVelocityDelta = std::clamp(static_cast<int>(no->getProperty("swingVelocityDelta")), -32, 32);
                                    b.notes.push_back(n);
                                }
                            }
                            std::sort(b.notes.begin(), b.notes.end(), [](const Note& a, const Note& c) {
                                return a.stringIndex < c.stringIndex;
                            });
                            if (b.notes.empty())
                                b.isRest = true;
                            m.beats.push_back(b);
                        }
                    }
                    t.measures.push_back(m);
                }
            }
            s.tracks.push_back(t);
        }
    }

    if (s.tracks.empty())
        return false;

    s.ensureUniformMeasureCount();
    outSong = std::move(s);
    return true;
}

bool Song::saveToFile(const juce::File& file) const {
    auto jsonStr = juce::JSON::toString(toJson(), false);
    return file.replaceWithText(jsonStr);
}

bool Song::loadFromFile(const juce::File& file, Song& outSong) {
    auto text = file.loadFileAsString();
    if (text.isEmpty())
        return false;
    auto parsed = juce::JSON::parse(text);
    return fromJson(parsed, outSong);
}

Song Song::createDefaultSong() {
    Song song;
    song.title = "Untitled Tab";
    song.artist = "";
    song.tempo = 112.0;

    // Track 1: Lead / Rhythm Electric Guitar
    Track gtr = Track::createGuitar6String("Electric Guitar", juce::Colour(0xff4ea8de));
    gtr.midiChannel = 1;

    // Measure 1: E minor palm-muted groove + hammer-on
    {
        Measure m;
        m.markerText = "Intro Riff";
        auto addBeat = [&](Duration dur, std::initializer_list<std::pair<int, int>> pts,
                           bool pm = false, bool hopo = false, bool vib = false,
                           BendType bend = BendType::None, float bendSemi = 0.0f,
                           SlideType slide = SlideType::None, const char* chord = nullptr) {
            Beat b;
            b.duration = dur;
            if (chord) b.chordName = chord;
            for (auto [s, f] : pts) {
                auto& n = b.setNote(s, f);
                n.isPalmMute = pm;
                n.isHammerOnPullOff = hopo;
                n.isVibrato = vib;
                n.bendType = bend;
                n.bendSemitones = bendSemi;
                n.slideType = slide;
            }
            m.beats.push_back(b);
        };

        addBeat(Duration::Eighth, { {5, 0}, {4, 2}, {3, 2} }, false, false, false, BendType::None, 0.0f, SlideType::None, "Em5");
        addBeat(Duration::Eighth, { {5, 0} }, true);
        addBeat(Duration::Eighth, { {5, 0} }, true);
        addBeat(Duration::Eighth, { {4, 5} }, false, true);
        addBeat(Duration::Eighth, { {4, 7} }, false, false, true);
        addBeat(Duration::Eighth, { {5, 0} }, true);
        addBeat(Duration::Eighth, { {3, 5} }, false, false, false, BendType::None, 0.0f, SlideType::LegatoSlide);
        addBeat(Duration::Eighth, { {3, 7} }, false, false, true);
        gtr.measures.push_back(m);
    }

    // Measure 2: Expressive bend + release + vibrato
    {
        Measure m;
        auto addBeat = [&](Duration dur, std::initializer_list<std::pair<int, int>> pts,
                           bool pm = false, bool hopo = false, bool vib = false,
                           BendType bend = BendType::None, float bendSemi = 0.0f,
                           bool dead = false) {
            Beat b;
            b.duration = dur;
            for (auto [s, f] : pts) {
                auto& n = b.setNote(s, f);
                n.isPalmMute = pm;
                n.isHammerOnPullOff = hopo;
                n.isVibrato = vib;
                n.bendType = bend;
                n.bendSemitones = bendSemi;
                n.isDead = dead;
            }
            m.beats.push_back(b);
        };

        addBeat(Duration::Quarter, { {2, 7} }, false, false, false, BendType::BendRelease, 2.0f);
        addBeat(Duration::Eighth, { {2, 5} }, false, true);
        addBeat(Duration::Eighth, { {2, 7} });
        addBeat(Duration::Eighth, { {3, 7} }, false, false, false, BendType::None, 0.0f, true);
        addBeat(Duration::Eighth, { {3, 5} });
        addBeat(Duration::Quarter, { {4, 7} }, false, false, true);
        gtr.measures.push_back(m);
    }

    // Measure 3: C5 -> D5 power chords
    {
        Measure m;
        Beat b1; b1.duration = Duration::Quarter; b1.chordName = "C5"; b1.downstroke = true;
        b1.setNote(4, 3); b1.setNote(3, 5); b1.setNote(2, 5);
        Beat b2; b2.duration = Duration::Eighth;
        b2.setNote(4, 3).isPalmMute = true;
        Beat b3; b3.duration = Duration::Eighth;
        b3.setNote(4, 3).isPalmMute = true;
        Beat b4; b4.duration = Duration::Quarter; b4.chordName = "D5"; b4.upstroke = true;
        b4.setNote(4, 5); b4.setNote(3, 7); b4.setNote(2, 7);
        Beat b5; b5.duration = Duration::Quarter;
        auto& n5 = b5.setNote(1, 10);
        n5.bendType = BendType::Bend;
        n5.bendSemitones = 2.0f;
        m.beats = { b1, b2, b3, b4, b5 };
        gtr.measures.push_back(m);
    }

    // Measure 4: Resolution
    {
        Measure m;
        Beat b1; b1.duration = Duration::Half; b1.chordName = "Em"; b1.downstroke = true;
        b1.setNote(5, 0).isLetRing = true;
        b1.setNote(4, 2).isLetRing = true;
        b1.setNote(3, 2).isLetRing = true;
        b1.setNote(2, 0).isLetRing = true;
        b1.setNote(1, 0).isLetRing = true;
        b1.setNote(0, 0).isLetRing = true;

        Beat b2; b2.duration = Duration::Quarter;
        auto& harm = b2.setNote(0, 12);
        harm.harmonicType = HarmonicType::Natural;

        Beat b3; b3.duration = Duration::Quarter;
        b3.isRest = true;

        m.beats = { b1, b2, b3 };
        gtr.measures.push_back(m);
    }

    // Track 2: Bass Guitar
    Track bass = Track::createBass4String("Electric Bass", juce::Colour(0xff2a9d8f));
    bass.midiChannel = 2;
    {
        Measure m1;
        for (int i = 0; i < 4; ++i) {
            Beat b; b.duration = Duration::Quarter;
            b.setNote(3, i == 3 ? 3 : 0);
            m1.beats.push_back(b);
        }
        Measure m2;
        for (int f : { 0, 0, 5, 7 }) {
            Beat b; b.duration = Duration::Quarter;
            b.setNote(3, f);
            m2.beats.push_back(b);
        }
        Measure m3;
        for (int f : { 3, 3, 5, 5 }) {
            Beat b; b.duration = Duration::Quarter;
            b.setNote(2, f);
            m3.beats.push_back(b);
        }
        Measure m4;
        Beat b1; b1.duration = Duration::Half; b1.setNote(3, 0);
        Beat b2; b2.duration = Duration::Half; b2.isRest = true;
        m4.beats = { b1, b2 };
        bass.measures = { m1, m2, m3, m4 };
    }

    song.tracks.push_back(gtr);
    song.tracks.push_back(bass);
    song.ensureUniformMeasureCount();
    return song;
}

} // namespace notate
