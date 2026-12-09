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

    // Music tracks
    for (const auto& track : song.tracks) {
        juce::MidiMessageSequence seq;
        seq.addEvent(juce::MidiMessage::textMetaEvent(3, track.name), 0.0);

        const auto& art = track.articulation;
        int baseCh = std::clamp(track.midiChannel, 1, 16);
        double measureStartTick = 0.0;
        int lastKeyswitchSent = -999;

        for (size_t mIdx = 0; mIdx < track.measures.size(); ++mIdx) {
            const auto& meas = track.measures[mIdx];
            double beatTick = measureStartTick;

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
                        double rawTicks = (isExplicitStrum ? static_cast<double>(std::clamp(art.strumSpreadQuarters, 0.008f, 0.09f)) : 0.009) * tpq;
                        perStringTicks = std::min(rawTicks, (beatTicks * 0.38) / static_cast<double>(noteCount - 1));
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
                        double noteStartTick = std::max(0.0, beatTick + nOrder * perStringTicks + humanTimingTicks);

                        int ch = (!track.isPercussion && art.midiGuitarModePerString)
                            ? std::clamp(note.stringIndex + 1, 1, 16)
                            : baseCh;

                        int midiNote = track.getMidiNoteFor(note.stringIndex, note.fret);
                        if (!track.isPercussion)
                            midiNote = std::clamp(midiNote + art.midiOctaveOffset * 12, 0, 127);

                        if (note.harmonicType == HarmonicType::Natural && !track.isPercussion && art.harmonicKeyswitch < 0) {
                            if (note.fret == 12) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 12) + art.midiOctaveOffset * 12, 0, 127);
                            else if (note.fret == 7) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 0) + 19 + art.midiOctaveOffset * 12, 0, 127);
                            else if (note.fret == 5) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 0) + 24 + art.midiOctaveOffset * 12, 0, 127);
                        }

                        const Note* prevSameStr = (prevBeat && !prevBeat->isRest) ? prevBeat->findNoteOnString(note.stringIndex) : nullptr;
                        bool isHopoTarget = prevSameStr && prevSameStr->isHammerOnPullOff;
                        bool isSlideTarget = prevSameStr && (prevSameStr->slideType == SlideType::LegatoSlide || prevSameStr->slideType == SlideType::ShiftSlide);

                        int vel = art.computeMidiVelocity(note, isHopoTarget, track.isPercussion);
                        int keyswitch = art.resolveKeyswitch(note, isHopoTarget, isSlideTarget);

                        double gate = 0.94;
                        if (note.isDead) gate = art.deadNoteGateFactor;
                        else if (note.isPalmMute) gate = art.palmMuteGateFactor;
                        if (note.isStaccato) gate = std::min(gate, 0.45);
                        if (note.isLetRing) gate = 1.65;
                        if (std::abs(note.humanizeDurationScale - 1.0f) > 0.005f)
                            gate = std::clamp(gate * static_cast<double>(note.humanizeDurationScale), 0.12, 1.85);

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
                            double ksTick = std::max(0.0, beatTick - 6.0);
                            if (art.nonLatchingKeyswitches) {
                                seq.addEvent(juce::MidiMessage::noteOn(ch, keyswitch, static_cast<juce::uint8>(100)), ksTick);
                                seq.addEvent(juce::MidiMessage::noteOff(ch, keyswitch), beatTick + std::min(noteLen * 0.65, 64.0));
                            } else if (keyswitch != lastKeyswitchSent) {
                                seq.addEvent(juce::MidiMessage::noteOn(ch, keyswitch, static_cast<juce::uint8>(100)), ksTick);
                                seq.addEvent(juce::MidiMessage::noteOff(ch, keyswitch), ksTick + 12.0);
                                lastKeyswitchSent = keyswitch;
                            }
                        }

                        if (!track.isPercussion && note.isLetRing && art.useSustainPedalForLetRing) {
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, 64, 127), beatTick);
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, 64, 0), beatTick + noteLen);
                        }

                        seq.addEvent(juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), noteStartTick);

                        if (note.bendType != BendType::None && note.bendSemitones > 0.01f && !track.isPercussion) {
                            constexpr int steps = 12;
                            for (int s = 0; s <= steps; ++s) {
                                double frac = static_cast<double>(s) / steps;
                                float curSemi = 0.0f;
                                switch (note.bendType) {
                                    case BendType::Bend:
                                        curSemi = note.bendSemitones * static_cast<float>(std::min(1.0, frac * 2.0));
                                        break;
                                    case BendType::BendRelease:
                                        curSemi = note.bendSemitones * static_cast<float>(frac < 0.5 ? frac * 2.0 : (1.0 - frac) * 2.0);
                                        break;
                                    case BendType::PreBend:
                                        curSemi = note.bendSemitones;
                                        break;
                                    case BendType::PreBendRelease:
                                        curSemi = note.bendSemitones * static_cast<float>(1.0 - frac);
                                        break;
                                    default: break;
                                }
                                int pb = pitchBendValueFromSemitones(curSemi, art.pitchBendRangeSemitones);
                                seq.addEvent(juce::MidiMessage::pitchWheel(ch, pb), noteStartTick + frac * noteLen);
                            }
                            seq.addEvent(juce::MidiMessage::pitchWheel(ch, 8192), noteStartTick + noteLen + 2.0);
                        }

                        if (note.isVibrato && !track.isPercussion) {
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, art.vibratoCC, art.vibratoDepth), noteStartTick + 4.0);
                            seq.addEvent(juce::MidiMessage::controllerEvent(ch, art.vibratoCC, 0), noteStartTick + noteLen);
                        }

                        seq.addEvent(juce::MidiMessage::noteOff(ch, midiNote), noteStartTick + noteLen);
                    }
                }
                beatTick += beatTicks;
            }

            measureStartTick += meas.getCapacityInQuarters() * tpq;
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

static std::pair<int, int> mapMidiPitchToFret(const Track& track, int midiNote) {
    if (track.isPercussion) {
        int lane = std::clamp(midiNote % std::max(1, track.getStringCount()), 0, track.getStringCount() - 1);
        return { lane, midiNote };
    }
    int bestString = 0;
    int bestFret = 0;
    int bestScore = 100000;

    for (int s = 0; s < track.getStringCount(); ++s) {
        int fret = midiNote - (track.stringTuning[static_cast<size_t>(s)] + track.capo);
        if (fret >= 0 && fret <= track.fretCount) {
            // Prefer comfortable frets 0..12
            int score = fret + (fret > 12 ? 15 : 0);
            if (score < bestScore) {
                bestScore = score;
                bestString = s;
                bestFret = fret;
            }
        }
    }
    if (bestScore >= 100000) {
        // Octave-fold into playable range
        int lowest = track.stringTuning.back();
        int highest = track.stringTuning.front() + track.fretCount;
        while (midiNote < lowest) midiNote += 12;
        while (midiNote > highest) midiNote -= 12;
        for (int s = 0; s < track.getStringCount(); ++s) {
            int fret = midiNote - track.stringTuning[static_cast<size_t>(s)];
            if (fret >= 0 && fret <= track.fretCount)
                return { s, fret };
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

    // Extract global tempo & time sig from track 0 / all tracks
    for (int t = 0; t < midiFile.getNumTracks(); ++t) {
        if (const auto* seq = midiFile.getTrack(t)) {
            for (int i = 0; i < seq->getNumEvents(); ++i) {
                const auto& msg = seq->getEventPointer(i)->message;
                if (msg.isTempoMetaEvent() && song.tempo == 120.0) {
                    double spq = msg.getTempoSecondsPerQuarterNote();
                    if (spq > 0.0)
                        song.tempo = std::clamp(60.0 / spq, 30.0, 300.0);
                } else if (msg.isTimeSignatureMetaEvent()) {
                    msg.getTimeSignatureInfo(timeSigNum, timeSigDen);
                }
            }
        }
    }

    double measureQuarters = static_cast<double>(timeSigNum) * (4.0 / static_cast<double>(std::max(1, timeSigDen)));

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
        int numMeasures = std::max(1, static_cast<int>(std::ceil(maxEndQ / measureQuarters)));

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
                    copy.startQ = std::clamp(qStart - mStart, 0.0, measureQuarters - 0.125);
                    mEvents.push_back(copy);
                }
            }

            if (mEvents.empty()) {
                Beat rest;
                rest.duration = (measureQuarters >= 3.5) ? Duration::Whole : Duration::Half;
                rest.isRest = true;
                meas.beats.push_back(rest);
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
                double spanQ = std::min(nextStart - evStart, mEvents[idx].durQ);
                if (nextStart > evStart) spanQ = nextStart - evStart;

                bool dot = false;
                Beat beat;
                beat.duration = quantizeQuartersToDuration(spanQ, dot);
                beat.isDotted = dot;
                beat.isRest = false;

                for (size_t k = idx; k < groupEnd; ++k) {
                    auto [strIdx, fret] = mapMidiPitchToFret(track, mEvents[k].pitch);
                    auto& note = beat.setNote(strIdx, fret);
                    note.velocityOverride = std::clamp(mEvents[k].vel, 1, 127);
                }
                meas.beats.push_back(beat);
                cursorQ = evStart + beat.getQuarterLength();
                idx = groupEnd;
            }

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
