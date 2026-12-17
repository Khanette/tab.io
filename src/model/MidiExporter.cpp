#include "MidiExporter.h"

namespace notate {

static int pitchBendValueFromSemitones(float semitones, int bendRange) {
    float range = static_cast<float>(std::max(1, bendRange));
    float norm = std::clamp(semitones / range, -1.0f, 1.0f);
    return std::clamp(static_cast<int>(std::round(8192.0f + norm * 8191.0f)), 0, 16383);
}

bool MidiExporter::exportSongToMidi(const Song& song, const juce::File& file) {
    constexpr int tpq = 480;
    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(tpq);

    // Track 0: Tempo & Time Signature map
    {
        juce::MidiMessageSequence metaSeq;
        double lastTempo = -1.0;
        int lastNum = -1, lastDen = -1;
        double tickPos = 0.0;

        int numMeasures = song.getMeasureCount();
        for (int m = 0; m < numMeasures; ++m) {
            double bpm = song.getMeasureTempo(m);
            if (std::abs(bpm - lastTempo) > 0.01) {
                int usPerQuarter = static_cast<int>(std::round(60000000.0 / std::max(20.0, bpm)));
                metaSeq.addEvent(juce::MidiMessage::tempoMetaEvent(usPerQuarter), tickPos);
                lastTempo = bpm;
            }
            if (!song.tracks.empty() && m < static_cast<int>(song.tracks.front().measures.size())) {
                const auto& meas = song.tracks.front().measures[static_cast<size_t>(m)];
                if (meas.timeSigNumerator != lastNum || meas.timeSigDenominator != lastDen) {
                    metaSeq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(meas.timeSigNumerator, meas.timeSigDenominator), tickPos);
                    lastNum = meas.timeSigNumerator;
                    lastDen = meas.timeSigDenominator;
                }
                tickPos += meas.getCapacityInQuarters() * tpq;
            } else {
                tickPos += 4.0 * tpq;
            }
        }
        metaSeq.sort();
        midiFile.addTrack(metaSeq);
    }

    // Unified per-measure start ticks & lengths so tracks never drift apart
    const int numMeasuresTotal = song.getMeasureCount();
    std::vector<double> measureStartTicks(static_cast<size_t>(std::max(1, numMeasuresTotal)), 0.0);
    {
        double acc = 0.0;
        for (int m = 0; m < numMeasuresTotal; ++m) {
            measureStartTicks[static_cast<size_t>(m)] = acc;
            double maxQ = 4.0;
            if (!song.tracks.empty() && m < static_cast<int>(song.tracks.front().measures.size())) {
                const auto& refM = song.tracks.front().measures[static_cast<size_t>(m)];
                maxQ = std::max(refM.getCapacityInQuarters(), refM.getUsedQuarters());
            }
            for (const auto& tr : song.tracks) {
                if (m < static_cast<int>(tr.measures.size()))
                    maxQ = std::max(maxQ, tr.measures[static_cast<size_t>(m)].getUsedQuarters());
            }
            acc += std::max(0.5, maxQ) * tpq;
        }
    }

    // Music tracks
    for (const auto& track : song.tracks) {
        juce::MidiMessageSequence seq;
        seq.addEvent(juce::MidiMessage::textMetaEvent(3, track.name), 0.0);

        const auto& art = track.articulation;
        int baseCh = std::clamp(track.midiChannel, 1, 16);
        std::array<int, 16> lastKeyswitchSent;
        lastKeyswitchSent.fill(-999);
        std::array<double, 16> mpeChFreeAtTick;
        mpeChFreeAtTick.fill(-1000.0);

        auto emitRpnRange = [&](int rCh, int rangeSemi) {
            int c = std::clamp(rCh, 1, 16);
            int r = std::clamp(rangeSemi, 1, 48);
            seq.addEvent(juce::MidiMessage::controllerEvent(c, 101, 0), 0.0);
            seq.addEvent(juce::MidiMessage::controllerEvent(c, 100, 0), 0.0);
            seq.addEvent(juce::MidiMessage::controllerEvent(c, 6, r), 0.0);
            seq.addEvent(juce::MidiMessage::controllerEvent(c, 38, 0), 0.0);
            seq.addEvent(juce::MidiMessage::controllerEvent(c, 101, 127), 0.0);
            seq.addEvent(juce::MidiMessage::controllerEvent(c, 100, 127), 0.0);
        };

        if (!track.isPercussion) {
            if (art.mpeMode) {
                seq.addEvent(juce::MidiMessage::controllerEvent(1, 101, 0), 0.0);
                seq.addEvent(juce::MidiMessage::controllerEvent(1, 100, 6), 0.0);
                seq.addEvent(juce::MidiMessage::controllerEvent(1, 6, 15), 0.0);
                seq.addEvent(juce::MidiMessage::controllerEvent(1, 38, 0), 0.0);
                seq.addEvent(juce::MidiMessage::controllerEvent(1, 101, 127), 0.0);
                seq.addEvent(juce::MidiMessage::controllerEvent(1, 100, 127), 0.0);
                emitRpnRange(1, 2);
                for (int mc = 2; mc <= 16; ++mc)
                    emitRpnRange(mc, art.pitchBendRangeSemitones);
            } else if (art.sendPitchBendRangeRpn) {
                if (art.midiGuitarModePerString) {
                    for (int sCh = 1; sCh <= std::clamp(track.getStringCount(), 1, 16); ++sCh)
                        emitRpnRange(sCh, art.pitchBendRangeSemitones);
                } else {
                    emitRpnRange(baseCh, art.pitchBendRangeSemitones);
                }
            }
        }

        for (size_t mIdx = 0; mIdx < track.measures.size(); ++mIdx) {
            const auto& meas = track.measures[mIdx];
            double beatTick = (mIdx < measureStartTicks.size()) ? measureStartTicks[mIdx] : 0.0;

            for (size_t bIdx = 0; bIdx < meas.beats.size(); ++bIdx) {
                const auto& beat = meas.beats[bIdx];
                double beatTicks = beat.getQuarterLength() * tpq;

                if (!beat.isRest) {
                    auto findPrevBeatBefore = [&](size_t m, size_t b) -> const Beat* {
                        int pm = static_cast<int>(m);
                        int pb = static_cast<int>(b) - 1;
                        while (pm >= 0) {
                            const auto& pMeas = track.measures[static_cast<size_t>(pm)];
                            if (pb >= 0 && pb < static_cast<int>(pMeas.beats.size()))
                                return &pMeas.beats[static_cast<size_t>(pb)];
                            --pm;
                            if (pm >= 0)
                                pb = static_cast<int>(track.measures[static_cast<size_t>(pm)].beats.size()) - 1;
                        }
                        return nullptr;
                    };
                    auto findNextBeatAfter = [&](size_t m, size_t b) -> const Beat* {
                        size_t nm = m;
                        size_t nb = b + 1;
                        while (nm < track.measures.size()) {
                            const auto& nMeas = track.measures[nm];
                            if (nb < nMeas.beats.size())
                                return &nMeas.beats[nb];
                            ++nm;
                            nb = 0;
                        }
                        return nullptr;
                    };
                    const Beat* prevBeat = findPrevBeatBefore(mIdx, bIdx);

                    int noteCount = static_cast<int>(beat.notes.size());
                    bool isExplicitStrum = (beat.downstroke || beat.upstroke);
                    bool sweepLowToHigh = !beat.upstroke;
                    double perStringTicks = 0.0;
                    if (noteCount > 1 && !track.isPercussion) {
                        if (isExplicitStrum) {
                            double desiredTotalTicks = beat.getStrumTotalQuarters() * tpq;
                            double maxTotalTicks = std::max(10.0, beatTicks * 0.88);
                            perStringTicks = std::min(desiredTotalTicks, maxTotalTicks) / static_cast<double>(noteCount - 1);
                        } else {
                            double maxSpread = std::max(7.0, beatTicks * 0.25);
                            perStringTicks = std::min(0.009 * tpq, maxSpread / static_cast<double>(noteCount - 1));
                        }
                    }

                    int strumDirKs = -1;
                    if (!track.isPercussion) {
                        if (beat.downstroke && art.downstrokeKeyswitch >= 0) strumDirKs = art.downstrokeKeyswitch;
                        else if (beat.upstroke && art.upstrokeKeyswitch >= 0) strumDirKs = art.upstrokeKeyswitch;
                    }
                    if (strumDirKs >= 0 && strumDirKs <= 127) {
                        double ksTick = std::max(0.0, beatTick - 8.0);
                        seq.addEvent(juce::MidiMessage::noteOn(baseCh, strumDirKs, static_cast<juce::uint8>(100)), ksTick);
                        seq.addEvent(juce::MidiMessage::noteOff(baseCh, strumDirKs), beatTick + std::min(beatTicks * 0.5, 64.0));
                    }

                    for (int nOrder = 0; nOrder < noteCount; ++nOrder) {
                        const auto& note = beat.notes[static_cast<size_t>(sweepLowToHigh ? (noteCount - 1 - nOrder) : nOrder)];
                        if (note.isTied)
                            continue;

                        double measBpm = std::clamp(song.getMeasureTempo(static_cast<int>(mIdx)), 20.0, 360.0);
                        double humanTimingTicks = static_cast<double>(note.humanizeTimingMs) * (measBpm / 60000.0) * tpq;
                        double swingShiftTicks = static_cast<double>(note.swingShiftQuarters) * tpq;
                        double noteStartTick = std::max(0.0, beatTick + nOrder * perStringTicks + humanTimingTicks + swingShiftTicks);

                        int ch = baseCh;
                        if (!track.isPercussion) {
                            if (art.mpeMode) {
                                int chosenCh = 2;
                                double earliest = 1e18;
                                for (int mc = 2; mc <= 16; ++mc) {
                                    double freeAt = mpeChFreeAtTick[static_cast<size_t>(mc - 1)];
                                    if (freeAt <= noteStartTick - 60.0) { chosenCh = mc; break; }
                                    if (freeAt < earliest) { earliest = freeAt; chosenCh = mc; }
                                }
                                ch = chosenCh;
                            } else if (art.midiGuitarModePerString) {
                                ch = std::clamp(note.stringIndex + 1, 1, 16);
                            }
                        }

                        int midiNote = track.isPercussion
                            ? art.resolveDrumMidiNote(note.fret)
                            : std::clamp(track.getMidiNoteFor(note.stringIndex, note.fret) + art.midiOctaveOffset * 12, 0, 127);

                        if (note.harmonicType == HarmonicType::Natural && !track.isPercussion && art.harmonicKeyswitch < 0) {
                            if (note.fret == 12) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 12) + art.midiOctaveOffset * 12, 0, 127);
                            else if (note.fret == 7) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 0) + 19 + art.midiOctaveOffset * 12, 0, 127);
                            else if (note.fret == 5) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 0) + 24 + art.midiOctaveOffset * 12, 0, 127);
                        } else if (note.harmonicType == HarmonicType::Pinch && !track.isPercussion
                                   && art.pinchHarmonicKeyswitch < 0 && !art.useVelocityArticulationRanges) {
                            midiNote = std::min(127, midiNote + 12);
                        }

                        const Note* prevSameStr = (prevBeat && !prevBeat->isRest) ? prevBeat->findNoteOnString(note.stringIndex) : nullptr;
                        bool isHopoTarget = prevSameStr && prevSameStr->isHammerOnPullOff;
                        bool isSlideTarget = prevSameStr && (prevSameStr->slideType == SlideType::LegatoSlide || prevSameStr->slideType == SlideType::ShiftSlide);

                        int vel = art.computeMidiVelocity(note, isHopoTarget, track.isPercussion);
                        if (note.swingVelocityDelta != 0) {
                            int minSafe = 1, maxSafe = 127;
                            if (art.useVelocityArticulationRanges && !track.isPercussion) {
                                if (note.isDead) { minSafe = art.deadNoteVelMin; maxSafe = art.deadNoteVelMax; }
                                else if (note.isPalmMute) { minSafe = art.palmMuteVelMin; maxSafe = art.palmMuteVelMax; }
                                else if (note.harmonicType == HarmonicType::Pinch) { minSafe = art.squealVelMin; maxSafe = art.squealVelMax; }
                                else { minSafe = art.sustainVelMin; maxSafe = art.sustainVelMax; }
                            }
                            vel = std::clamp(vel + note.swingVelocityDelta, std::min(minSafe, maxSafe), std::max(minSafe, maxSafe));
                        }
                        int keyswitch = art.resolveKeyswitch(note, isHopoTarget, isSlideTarget);

                        double gate = 0.94;
                        if (note.isDead) gate = art.deadNoteGateFactor;
                        else if (note.isPalmMute) gate = art.palmMuteGateFactor;
                        if (note.isStaccato) gate = std::min(gate, 0.45);
                        if (note.isLetRing) gate = 1.65;
                        if (std::abs(note.humanizeDurationScale - 1.0f) > 0.005f)
                            gate = std::clamp(gate * static_cast<double>(note.humanizeDurationScale), 0.12, 1.85);
                        if (std::abs(note.swingGateScale - 1.0f) > 0.005f)
                            gate = std::clamp(gate * static_cast<double>(note.swingGateScale), 0.12, 1.85);

                        // Calculate tied length across following beats AND measures on same string
                        double totalTicks = beatTicks;
                        const Note* tailNote = &note;
                        size_t tailM = mIdx;
                        size_t tailB = bIdx;
                        {
                            size_t cm = mIdx;
                            size_t cb = bIdx + 1;
                            while (cm < track.measures.size()) {
                                const auto& cMeas = track.measures[cm];
                                if (cb >= cMeas.beats.size()) {
                                    ++cm;
                                    cb = 0;
                                    continue;
                                }
                                const auto& cBeat = cMeas.beats[cb];
                                const auto* nextN = cBeat.isRest ? nullptr : cBeat.findNoteOnString(note.stringIndex);
                                if (nextN && nextN->isTied) {
                                    totalTicks += cBeat.getQuarterLength() * tpq;
                                    tailNote = nextN;
                                    tailM = cm;
                                    tailB = cb;
                                    ++cb;
                                } else {
                                    break;
                                }
                            }
                        }

                        const Beat* afterChainBeat = findNextBeatAfter(tailM, tailB);
                        const Note* afterChainNextSameStr = (afterChainBeat && !afterChainBeat->isRest)
                            ? afterChainBeat->findNoteOnString(note.stringIndex) : nullptr;
                        bool hasNextTargetOnString = (afterChainNextSameStr != nullptr && !afterChainNextSameStr->isTied);
                        bool effectiveHopoOut = tailNote->isHammerOnPullOff || note.isHammerOnPullOff;
                        SlideType effectiveSlideOut = (tailNote->slideType != SlideType::None) ? tailNote->slideType : note.slideType;

                        double noteLen = std::max(20.0, totalTicks * gate);
                        if (!note.isDead && !note.isPalmMute && !note.isStaccato && !note.isLetRing && totalTicks > beatTicks)
                            noteLen = std::max(noteLen, totalTicks - 24.0);

                        bool needsLegatoOverlap = !track.isPercussion && hasNextTargetOnString && (
                            (effectiveHopoOut && art.useNativeLegatoHopo) ||
                            ((effectiveSlideOut == SlideType::LegatoSlide || effectiveSlideOut == SlideType::ShiftSlide) && art.useNativeLegatoSlide));
                        if (needsLegatoOverlap)
                            noteLen = totalTicks + 28.0; // Guaranteed legato overlap

                        if (keyswitch >= 0 && keyswitch <= 127 && !track.isPercussion) {
                            size_t chSlot = static_cast<size_t>(std::clamp(ch - 1, 0, 15));
                            bool shouldEmitKs = art.nonLatchingKeyswitches
                                || (bIdx == 0 && nOrder == 0)
                                || (keyswitch != lastKeyswitchSent[chSlot]);
                            if (shouldEmitKs) {
                                double ksTick = noteStartTick - 8.0;
                                if (ksTick < 0.0) {
                                    ksTick = 0.0;
                                    if (noteStartTick < 6.0)
                                        noteStartTick = 6.0;
                                }
                                if (art.nonLatchingKeyswitches) {
                                    seq.addEvent(juce::MidiMessage::noteOn(ch, keyswitch, static_cast<juce::uint8>(100)), ksTick);
                                    seq.addEvent(juce::MidiMessage::noteOff(ch, keyswitch), noteStartTick + std::min(noteLen * 0.65, 64.0));
                                } else {
                                    seq.addEvent(juce::MidiMessage::noteOn(ch, keyswitch, static_cast<juce::uint8>(100)), ksTick);
                                    seq.addEvent(juce::MidiMessage::noteOff(ch, keyswitch), noteStartTick + std::min(noteLen * 0.45, 8.0));
                                    lastKeyswitchSent[chSlot] = keyswitch;
                                }
                            } else if (!art.nonLatchingKeyswitches && bIdx == 0 && noteStartTick < 6.0) {
                                noteStartTick = 6.0;
                            }
                        }

                        if (!track.isPercussion && note.isLetRing && art.useSustainPedalForLetRing) {
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, 64, 127), noteStartTick);
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, 64, 0), noteStartTick + noteLen);
                        }

                        if (!track.isPercussion && art.mpeMode)
                            mpeChFreeAtTick[static_cast<size_t>(std::clamp(ch - 1, 0, 15))] = noteStartTick + noteLen + 72.0;

                        float initSemi = 0.0f;
                        if (!track.isPercussion && note.hasBend()) {
                            auto pts = note.getEffectiveBendPoints();
                            if (!pts.empty()) initSemi = pts.front().semitones;
                        }
                        if (!track.isPercussion && !isSlideTarget) {
                            int initPb = pitchBendValueFromSemitones(initSemi, art.pitchBendRangeSemitones);
                            double preTick = std::max(0.0, noteStartTick - (initSemi > 0.02f ? 2.0 : 1.0));
                            seq.addEvent(juce::MidiMessage::pitchWheel(ch, initPb), preTick);
                            if (art.mpeMode) {
                                seq.addEvent(juce::MidiMessage::controllerEvent(ch, 74, 64), preTick);
                                seq.addEvent(juce::MidiMessage::channelPressureChange(ch, 0), preTick);
                            }
                        }

                        seq.addEvent(juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), noteStartTick);

                        if (!track.isPercussion && note.hasBend()) {
                            double durSec = (noteLen / tpq) * (60.0 / std::max(20.0, measBpm));
                            int steps = std::clamp(static_cast<int>(std::round(durSec * 90.0)), 24, 180);
                            int lastPb = pitchBendValueFromSemitones(initSemi, art.pitchBendRangeSemitones);
                            for (int s = 1; s <= steps; ++s) {
                                double frac = static_cast<double>(s) / static_cast<double>(steps);
                                float curSemi = note.evaluateBendSemitonesAt(static_cast<float>(frac), frac * durSec);
                                int pb = pitchBendValueFromSemitones(curSemi, art.pitchBendRangeSemitones);
                                double tTick = noteStartTick + frac * noteLen * 0.985;
                                if (pb != lastPb) {
                                    seq.addEvent(juce::MidiMessage::pitchWheel(ch, pb), tTick);
                                    lastPb = pb;
                                }
                                if (art.mpeMode && (s % 4 == 0 || s == steps)) {
                                    float tension = std::clamp(curSemi / 2.5f, 0.0f, 1.0f);
                                    seq.addEvent(juce::MidiMessage::controllerEvent(ch, 74, std::clamp(64 + static_cast<int>(std::round(tension * 26.0f)), 0, 127)), tTick);
                                    seq.addEvent(juce::MidiMessage::channelPressureChange(ch, std::clamp(static_cast<int>(std::round(tension * 54.0f)), 0, 127)), tTick);
                                }
                            }
                        }

                        bool useSyntheticSlide = !track.isPercussion && effectiveSlideOut != SlideType::None && (
                            effectiveSlideOut == SlideType::SlideOutDown || effectiveSlideOut == SlideType::SlideOutUp ||
                            !art.useNativeLegatoSlide || art.slideKeyswitch < 0);
                        if (useSyntheticSlide) {
                            float targetSemi = 0.0f;
                            if ((effectiveSlideOut == SlideType::LegatoSlide || effectiveSlideOut == SlideType::ShiftSlide) && afterChainNextSameStr)
                                targetSemi = static_cast<float>(afterChainNextSameStr->fret - note.fret);
                            else if (effectiveSlideOut == SlideType::SlideOutDown)
                                targetSemi = -4.0f;
                            else if (effectiveSlideOut == SlideType::SlideOutUp)
                                targetSemi = 4.0f;
                            if (std::abs(targetSemi) > 0.1f) {
                                double slideSpan = std::min(noteLen * 0.55, std::max(32.0, beatTicks * 0.55));
                                double slideStart = std::max(noteStartTick, noteStartTick + noteLen - slideSpan);
                                constexpr int steps = 10;
                                for (int s = 1; s <= steps; ++s) {
                                    double frac = static_cast<double>(s) / steps;
                                    int pb = pitchBendValueFromSemitones(targetSemi * static_cast<float>(frac), art.pitchBendRangeSemitones);
                                    seq.addEvent(juce::MidiMessage::pitchWheel(ch, pb), slideStart + slideSpan * 0.96 * frac);
                                }
                                seq.addEvent(juce::MidiMessage::pitchWheel(ch, 8192), noteStartTick + noteLen);
                            }
                        }

                        if ((note.isVibrato || (tailNote && tailNote->isVibrato)) && !track.isPercussion) {
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, art.vibratoCC, art.vibratoDepth), noteStartTick + 4.0);
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, art.vibratoCC, 0), noteStartTick + noteLen);
                        }

                        seq.addEvent(juce::MidiMessage::noteOff(ch, midiNote), noteStartTick + noteLen);
                    }
                }
                beatTick += beatTicks;
            }
        }

        seq.sort();
        midiFile.addTrack(seq);
    }

    juce::FileOutputStream out(file);
    if (!out.openedOk())
        return false;
    out.setPosition(0);
    out.truncate();
    return midiFile.writeTo(out);
}

static Duration quantizeQuartersToDuration(double quarters, bool& outDotted) {
    outDotted = false;
    struct Candidate { Duration d; bool dot; double q; };
    static const Candidate candidates[] = {
        { Duration::Whole, false, 4.0 },
        { Duration::Half, true, 3.0 },
        { Duration::Half, false, 2.0 },
        { Duration::Quarter, true, 1.5 },
        { Duration::Quarter, false, 1.0 },
        { Duration::Eighth, true, 0.75 },
        { Duration::Eighth, false, 0.5 },
        { Duration::Sixteenth, true, 0.375 },
        { Duration::Sixteenth, false, 0.25 },
        { Duration::ThirtySecond, false, 0.125 }
    };
    double bestErr = 1e9;
    Duration bestD = Duration::Quarter;
    for (const auto& c : candidates) {
        double err = std::abs(quarters - c.q);
        if (err < bestErr) {
            bestErr = err;
            bestD = c.d;
            outDotted = c.dot;
        }
    }
    return bestD;
}

static int mapGmDrumToLane(int midiNote, uint32_t usedMask, int numLanes) {
    // 6 drum lanes (top to bottom): 0=Cymbals, 1=Hi-Hat, 2=High Toms, 3=Snare, 4=Low Toms, 5=Kick
    int pref = 3;
    if (midiNote == 35 || midiNote == 36) pref = 5;
    else if (midiNote == 42 || midiNote == 44 || midiNote == 46) pref = 1;
    else if (midiNote == 37 || midiNote == 38 || midiNote == 39 || midiNote == 40) pref = 3;
    else if (midiNote == 41 || midiNote == 43 || midiNote == 45) pref = 4;
    else if (midiNote == 47 || midiNote == 48 || midiNote == 50) pref = 2;
    else if (midiNote >= 49) pref = 0;

    pref = std::clamp(pref, 0, std::max(0, numLanes - 1));
    if ((usedMask & (1u << pref)) == 0)
        return pref;
    for (int l = 0; l < numLanes; ++l)
        if ((usedMask & (1u << l)) == 0)
            return l;
    return pref;
}

static std::pair<int, int> mapMidiPitchToFret(const Track& track, int midiNote, uint32_t usedStringsMask) {
    int nStr = std::max(1, track.getStringCount());
    if (track.isPercussion) {
        int lane = mapGmDrumToLane(midiNote, usedStringsMask, nStr);
        return { lane, std::clamp(midiNote, 27, 87) };
    }
    int bestString = 0;
    int bestFret = 0;
    int bestScore = 100000;

    for (int s = 0; s < nStr; ++s) {
        int fret = midiNote - (track.stringTuning[static_cast<size_t>(s)] + track.capo);
        if (fret >= 0 && fret <= track.fretCount) {
            bool alreadyUsed = (usedStringsMask & (1u << s)) != 0;
            int score = fret + (fret > 12 ? 15 : 0) + (alreadyUsed ? 500 : 0);
            if (score < bestScore) {
                bestScore = score;
                bestString = s;
                bestFret = fret;
            }
        }
    }
    if (bestScore >= 100000) {
        int lowest = track.stringTuning.back();
        int highest = track.stringTuning.front() + track.fretCount;
        while (midiNote < lowest) midiNote += 12;
        while (midiNote > highest) midiNote -= 12;
        for (int s = 0; s < nStr; ++s) {
            int fret = midiNote - (track.stringTuning[static_cast<size_t>(s)] + track.capo);
            if (fret >= 0 && fret <= track.fretCount) {
                if ((usedStringsMask & (1u << s)) == 0)
                    return { s, fret };
                bestString = s;
                bestFret = fret;
            }
        }
    }
    return { bestString, bestFret };
}

bool MidiExporter::importMidiToSong(const juce::File& file, Song& outSong, juce::String& errorOut) {
    juce::FileInputStream in(file);
    if (!in.openedOk()) {
        errorOut = "MIDI dosyasi acilamadi.";
        return false;
    }

    juce::MidiFile midiFile;
    if (!midiFile.readFrom(in)) {
        errorOut = "Gecersiz MIDI dosyasi.";
        return false;
    }

    double tpq = static_cast<double>(midiFile.getTimeFormat());
    if (tpq <= 0.0) tpq = 480.0;

    Song song;
    song.title = file.getFileNameWithoutExtension();
    song.artist = "Imported MIDI";
    song.tempo = 120.0;

    int timeSigNum = 4;
    int timeSigDen = 4;

    // Extract initial global tempo & time sig from track 0 / all tracks
    bool foundTempo = false;
    bool foundTimeSig = false;
    for (int t = 0; t < midiFile.getNumTracks(); ++t) {
        if (const auto* seq = midiFile.getTrack(t)) {
            for (int i = 0; i < seq->getNumEvents(); ++i) {
                const auto& msg = seq->getEventPointer(i)->message;
                if (msg.isTempoMetaEvent() && !foundTempo) {
                    double spq = msg.getTempoSecondsPerQuarterNote();
                    if (spq > 0.0) {
                        song.tempo = std::clamp(60.0 / spq, 30.0, 300.0);
                        foundTempo = true;
                    }
                } else if (msg.isTimeSignatureMetaEvent() && !foundTimeSig) {
                    int n = 4, d = 4;
                    msg.getTimeSignatureInfo(n, d);
                    if (n >= 1 && n <= 32 && (d == 1 || d == 2 || d == 4 || d == 8 || d == 16 || d == 32)) {
                        timeSigNum = n;
                        timeSigDen = d;
                        foundTimeSig = true;
                    }
                }
            }
        }
    }

    double measureQuarters = std::max(0.25, static_cast<double>(timeSigNum) * (4.0 / static_cast<double>(std::max(1, timeSigDen))));

    static const juce::uint32 palette[] = { 0xff4ea8de, 0xff2a9d8f, 0xffe76f51, 0xfff4a261, 0xffe9c46a, 0xffb5838d };

    for (int t = 0; t < midiFile.getNumTracks(); ++t) {
        const auto* seqPtr = midiFile.getTrack(t);
        if (!seqPtr) continue;

        juce::MidiMessageSequence seq(*seqPtr);
        seq.updateMatchedPairs();

        struct MidiNoteEvent {
            double startQ;
            double durQ;
            int pitch;
            int vel;
            int channel;
        };

        std::vector<MidiNoteEvent> events;
        juce::String trackName;
        int avgPitchSum = 0;
        bool isDrumChannel = false;

        for (int i = 0; i < seq.getNumEvents(); ++i) {
            const auto* ev = seq.getEventPointer(i);
            const auto& msg = ev->message;
            if (msg.isTrackNameEvent()) {
                trackName = msg.getTextFromTextMetaEvent();
            } else if (msg.isNoteOn() && msg.getVelocity() > 0) {
                double startQ = ev->message.getTimeStamp() / tpq;
                double endQ = startQ + 0.5;
                if (ev->noteOffObject)
                    endQ = ev->noteOffObject->message.getTimeStamp() / tpq;
                double durQ = std::max(0.125, endQ - startQ);
                if (msg.getChannel() == 10) isDrumChannel = true;
                avgPitchSum += msg.getNoteNumber();
                events.push_back({ startQ, durQ, msg.getNoteNumber(), msg.getVelocity(), msg.getChannel() });
            }
        }

        if (events.empty())
            continue;

        int avgPitch = avgPitchSum / static_cast<int>(events.size());
        juce::Colour col(palette[song.tracks.size() % 6]);
        Track track = isDrumChannel
            ? Track::createDrums(trackName.isNotEmpty() ? trackName : "Drums", col)
            : (avgPitch < 47
                ? Track::createBass4String(trackName.isNotEmpty() ? trackName : "Bass", col)
                : Track::createGuitar6String(trackName.isNotEmpty() ? trackName : ("Guitar " + juce::String(song.tracks.size() + 1)), col));
        track.midiChannel = isDrumChannel ? 10 : std::clamp(static_cast<int>(song.tracks.size()) + 1, 1, 16);

        double maxEndQ = 0.0;
        for (const auto& e : events)
            maxEndQ = std::max(maxEndQ, e.startQ + e.durQ);
        int numMeasures = std::clamp(static_cast<int>(std::ceil(maxEndQ / measureQuarters)), 1, 2000);

        track.measures.clear();
        for (int m = 0; m < numMeasures; ++m) {
            Measure meas;
            meas.timeSigNumerator = timeSigNum;
            meas.timeSigDenominator = timeSigDen;

            double mStart = m * measureQuarters;
            double mEnd = mStart + measureQuarters;

            // Gather notes starting in this measure, quantized to 16th grid
            std::vector<MidiNoteEvent> mEvents;
            for (const auto& e : events) {
                double qStart = std::round(e.startQ * 4.0) / 4.0;
                if (qStart >= mStart - 0.01 && qStart < mEnd - 0.01) {
                    auto copy = e;
                    double maxLocalStart = std::max(0.0, measureQuarters - 0.125);
                    copy.startQ = std::clamp(qStart - mStart, 0.0, maxLocalStart);
                    mEvents.push_back(copy);
                }
            }

            if (mEvents.empty()) {
                meas.normalizeToCapacity();
                track.measures.push_back(meas);
                continue;
            }

            std::sort(mEvents.begin(), mEvents.end(), [](const auto& a, const auto& b) {
                return a.startQ < b.startQ;
            });

            // Group simultaneous notes into beats
            double cursorQ = 0.0;
            size_t idx = 0;
            while (idx < mEvents.size()) {
                double evStart = mEvents[idx].startQ;
                if (evStart > cursorQ + 0.06) {
                    double gap = evStart - cursorQ;
                    bool dot = false;
                    Beat rest;
                    rest.duration = quantizeQuartersToDuration(gap, dot);
                    rest.isDotted = dot;
                    rest.isRest = true;
                    meas.beats.push_back(rest);
                    cursorQ = evStart;
                }

                // Collect chord at evStart
                size_t groupEnd = idx + 1;
                while (groupEnd < mEvents.size() && std::abs(mEvents[groupEnd].startQ - evStart) < 0.05)
                    ++groupEnd;

                double nextStart = (groupEnd < mEvents.size()) ? mEvents[groupEnd].startQ : measureQuarters;
                double maxDurInGroup = mEvents[idx].durQ;
                for (size_t k = idx + 1; k < groupEnd; ++k)
                    maxDurInGroup = std::max(maxDurInGroup, mEvents[k].durQ);
                double availSpan = std::max(0.125, nextStart - evStart);
                double spanQ = track.isPercussion ? availSpan : std::min(availSpan, std::max(0.125, maxDurInGroup));

                bool dot = false;
                Beat beat;
                beat.duration = quantizeQuartersToDuration(spanQ, dot);
                beat.isDotted = dot;
                beat.isRest = false;

                uint32_t usedStringsMask = 0;
                for (size_t k = idx; k < groupEnd; ++k) {
                    auto [strIdx, fret] = mapMidiPitchToFret(track, mEvents[k].pitch, usedStringsMask);
                    usedStringsMask |= (1u << std::clamp(strIdx, 0, 31));
                    auto& note = beat.setNote(strIdx, fret);
                    note.velocityOverride = std::clamp(mEvents[k].vel, 1, 127);
                }
                meas.beats.push_back(beat);
                cursorQ = evStart + beat.getQuarterLength();
                idx = groupEnd;
            }
            meas.normalizeToCapacity();
            track.measures.push_back(meas);
        }

        song.tracks.push_back(std::move(track));
    }

    if (song.tracks.empty()) {
        errorOut = "MIDI dosyasinda nota verisi bulunamadi.";
        return false;
    }

    song.ensureUniformMeasureCount();
    outSong = std::move(song);
    return true;
}

} // namespace notate
