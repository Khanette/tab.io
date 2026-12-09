#include "AudioEngine.h"
#include <cmath>
#include <algorithm>
#include <chrono>
#include <thread>

namespace notate {

static int semitonesToPitchWheel(float semitones, int bendRange) {
    float range = static_cast<float>(std::max(1, bendRange));
    float norm = std::clamp(semitones / range, -1.0f, 1.0f);
    return std::clamp(static_cast<int>(std::round(8192.0f + norm * 8191.0f)), 0, 16383);
}

AudioEngine::AudioEngine() {
    graph = std::make_unique<juce::AudioProcessorGraph>();
    graph->setPlayHead(this);

    auto outNode = std::make_unique<juce::AudioProcessorGraph::AudioGraphIOProcessor>(
        juce::AudioProcessorGraph::AudioGraphIOProcessor::audioOutputNode);
    audioOutputNode = graph->addNode(std::move(outNode));

    currentTimeline = std::make_shared<CompiledTimeline>();
}

AudioEngine::~AudioEngine() {
    shutdownAudio();
}

bool AudioEngine::initialiseAudio(juce::String& errorOut) {
    errorOut = deviceManager.initialiseWithDefaultDevices(0, 2);
    if (errorOut.isNotEmpty())
        return false;

    if (auto* dev = deviceManager.getCurrentAudioDevice()) {
        currentSampleRate = dev->getCurrentSampleRate();
        currentBlockSize = dev->getCurrentBufferSizeSamples();
    }
    graph->setPlayConfigDetails(0, 2, currentSampleRate, currentBlockSize);
    graph->prepareToPlay(currentSampleRate, currentBlockSize);
    deviceManager.addAudioCallback(this);
    return true;
}

void AudioEngine::shutdownAudio() {
    stop();
    deviceManager.removeAudioCallback(this);
    vstManager.closeAllPluginWindows();

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    trackChains.clear();
    if (graph)
        graph->clear();
    deviceManager.closeAudioDevice();
}

void AudioEngine::rebuildTrackConnections(TrackChain& chain) {
    if (!graph || !audioOutputNode || !chain.midiInjectorNode || !chain.mixerNode)
        return;

    auto removeAllConnectionsFor = [&](juce::AudioProcessorGraph::NodeID id) {
        auto conns = graph->getConnections();
        for (const auto& c : conns) {
            if (c.source.nodeID == id || c.destination.nodeID == id)
                graph->removeConnection(c);
        }
    };

    removeAllConnectionsFor(chain.midiInjectorNode->nodeID);
    if (chain.instrumentNode) removeAllConnectionsFor(chain.instrumentNode->nodeID);
    for (auto& fx : chain.fxNodes)
        if (fx) removeAllConnectionsFor(fx->nodeID);
    removeAllConnectionsFor(chain.mixerNode->nodeID);

    // Connect MIDI Injector -> Instrument -> FX0..3 -> Mixer -> AudioOutput
    juce::AudioProcessorGraph::Node::Ptr lastAudioNode = nullptr;

    if (chain.instrumentNode && !chain.instrumentBypassed) {
        graph->addConnection({
            { chain.midiInjectorNode->nodeID, juce::AudioProcessorGraph::midiChannelIndex },
            { chain.instrumentNode->nodeID,   juce::AudioProcessorGraph::midiChannelIndex }
        });
        lastAudioNode = chain.instrumentNode;
    }

    for (size_t i = 0; i < chain.fxNodes.size(); ++i) {
        auto& fx = chain.fxNodes[i];
        if (fx && !chain.fxBypassed[i] && lastAudioNode) {
            int srcOut = lastAudioNode->getProcessor()->getTotalNumOutputChannels();
            int dstIn = fx->getProcessor()->getTotalNumInputChannels();
            int chCount = std::min({ 2, srcOut, dstIn });
            if (chCount == 1 && dstIn >= 2) {
                graph->addConnection({ { lastAudioNode->nodeID, 0 }, { fx->nodeID, 0 } });
                graph->addConnection({ { lastAudioNode->nodeID, 0 }, { fx->nodeID, 1 } });
            } else {
                for (int ch = 0; ch < chCount; ++ch)
                    graph->addConnection({ { lastAudioNode->nodeID, ch }, { fx->nodeID, ch } });
            }
            lastAudioNode = fx;
        }
    }

    if (lastAudioNode) {
        int srcOut = lastAudioNode->getProcessor()->getTotalNumOutputChannels();
        if (srcOut == 1) {
            graph->addConnection({ { lastAudioNode->nodeID, 0 }, { chain.mixerNode->nodeID, 0 } });
            graph->addConnection({ { lastAudioNode->nodeID, 0 }, { chain.mixerNode->nodeID, 1 } });
        } else {
            for (int ch = 0; ch < std::min(2, srcOut); ++ch)
                graph->addConnection({ { lastAudioNode->nodeID, ch }, { chain.mixerNode->nodeID, ch } });
        }
    }

    // Mixer -> Master Audio Out
    graph->addConnection({ { chain.mixerNode->nodeID, 0 }, { audioOutputNode->nodeID, 0 } });
    graph->addConnection({ { chain.mixerNode->nodeID, 1 }, { audioOutputNode->nodeID, 1 } });
}

void AudioEngine::syncTracksWithSong(const Song& song) {
    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());

    // Remove excess tracks
    while (trackChains.size() > song.tracks.size()) {
        auto& chain = trackChains.back();
        if (chain.instrumentNode) {
            vstManager.closePluginWindow(chain.instrumentNode->getProcessor());
            graph->removeNode(chain.instrumentNode->nodeID);
        }
        for (auto& fx : chain.fxNodes) {
            if (fx) {
                vstManager.closePluginWindow(fx->getProcessor());
                graph->removeNode(fx->nodeID);
            }
        }
        if (chain.midiInjectorNode) graph->removeNode(chain.midiInjectorNode->nodeID);
        if (chain.mixerNode) graph->removeNode(chain.mixerNode->nodeID);
        trackChains.pop_back();
    }

    // Add missing track chains
    while (trackChains.size() < song.tracks.size()) {
        TrackChain chain;
        auto midiProc = std::make_unique<TrackMidiInjectorProcessor>();
        chain.midiInjector = midiProc.get();
        chain.midiInjectorNode = graph->addNode(std::move(midiProc));

        auto mixProc = std::make_unique<TrackMixerStripProcessor>();
        chain.mixer = mixProc.get();
        chain.mixerNode = graph->addNode(std::move(mixProc));

        rebuildTrackConnections(chain);
        trackChains.push_back(std::move(chain));
    }

    perTrackMidiBuffers.resize(trackChains.size());
    updateMixerParams(song);
    updateTimeline(song);
}

void AudioEngine::removeTrackChain(int trackIndex) {
    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;

    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    if (chain.instrumentNode) {
        vstManager.closePluginWindow(chain.instrumentNode->getProcessor());
        graph->removeNode(chain.instrumentNode->nodeID);
    }
    for (auto& fx : chain.fxNodes) {
        if (fx) {
            vstManager.closePluginWindow(fx->getProcessor());
            graph->removeNode(fx->nodeID);
        }
    }
    if (chain.midiInjectorNode) graph->removeNode(chain.midiInjectorNode->nodeID);
    if (chain.mixerNode) graph->removeNode(chain.mixerNode->nodeID);

    trackChains.erase(trackChains.begin() + trackIndex);
    perTrackMidiBuffers.resize(trackChains.size());
}

void AudioEngine::moveTrackChain(int fromIndex, int toIndex) {
    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    int n = static_cast<int>(trackChains.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex >= n || fromIndex == toIndex)
        return;
    auto moved = std::move(trackChains[static_cast<size_t>(fromIndex)]);
    trackChains.erase(trackChains.begin() + fromIndex);
    trackChains.insert(trackChains.begin() + toIndex, std::move(moved));
}

void AudioEngine::updateMixerParams(const Song& song) {
    bool anySolo = false;
    for (const auto& t : song.tracks)
        if (t.soloed) { anySolo = true; break; }

    size_t count = std::min(song.tracks.size(), trackChains.size());
    for (size_t i = 0; i < count; ++i) {
        const auto& t = song.tracks[i];
        auto* mix = trackChains[i].mixer;
        if (!mix) continue;
        bool audible = anySolo ? t.soloed : !t.muted;
        mix->setGain(t.volume);
        mix->setPan(t.pan);
        mix->setAudible(audible);
    }
}

void AudioEngine::updateTimeline(const Song& song) {
    if (!playing.load(std::memory_order_relaxed))
        currentBpmAtomic.store(std::clamp(song.tempo, 20.0, 350.0), std::memory_order_relaxed);
    auto compiled = compileSong(song);
    const juce::SpinLock::ScopedLockType sl(timelineLock);
    currentTimeline = std::move(compiled);
}

std::shared_ptr<AudioEngine::CompiledTimeline> AudioEngine::compileSong(const Song& song) const {
    auto tl = std::make_shared<CompiledTimeline>();
    int numMeasures = song.getMeasureCount();
    tl->trackEvents.resize(song.tracks.size());
    tl->trackMidiChannels.resize(song.tracks.size(), 1);

    // Build measure timing map
    double runningQ = 0.0;
    for (int m = 0; m < numMeasures; ++m) {
        MeasureSpan span;
        span.measureIndex = m;
        span.startQuarter = runningQ;
        span.tempo = song.getMeasureTempo(m);
        if (!song.tracks.empty() && m < static_cast<int>(song.tracks.front().measures.size())) {
            const auto& refM = song.tracks.front().measures[static_cast<size_t>(m)];
            span.timeSigNum = refM.timeSigNumerator;
            span.timeSigDen = refM.timeSigDenominator;
            span.lengthQuarters = std::max(0.5, std::max(refM.getCapacityInQuarters(), refM.getUsedQuarters()));
        } else {
            span.lengthQuarters = 4.0;
        }
        tl->measures.push_back(span);
        runningQ += span.lengthQuarters;
    }
    tl->totalQuarters = std::max(4.0, runningQ);

    // Compile each track's notes & guitar techniques into sample-accurate MIDI events
    for (size_t tIdx = 0; tIdx < song.tracks.size(); ++tIdx) {
        const auto& track = song.tracks[tIdx];
        int baseCh = std::clamp(track.midiChannel, 1, 16);
        tl->trackMidiChannels[tIdx] = baseCh;
        auto& events = tl->trackEvents[tIdx];
        const auto& art = track.articulation;

        int lastKeyswitchSent = -999;

        for (int mIdx = 0; mIdx < numMeasures && mIdx < static_cast<int>(track.measures.size()); ++mIdx) {
            const auto& meas = track.measures[static_cast<size_t>(mIdx)];
            double mStart = tl->measures[static_cast<size_t>(mIdx)].startQuarter;
            double beatQ = mStart;

            if (tIdx == 0)
                tl->measures[static_cast<size_t>(mIdx)].beatStarts.clear();

            for (size_t bIdx = 0; bIdx < meas.beats.size(); ++bIdx) {
                const auto& beat = meas.beats[bIdx];
                if (tIdx == 0)
                    tl->measures[static_cast<size_t>(mIdx)].beatStarts.push_back(beatQ);

                double beatLenQ = beat.getQuarterLength();

                if (!beat.isRest) {
                    // Helpers to navigate across measure boundaries (skipping empty measures safely)
                    auto findPrevBeatBefore = [&](int m, size_t b) -> const Beat* {
                        int pm = m;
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
                    auto findNextBeatAfter = [&](int m, size_t b) -> const Beat* {
                        int nm = m;
                        size_t nb = b + 1;
                        while (nm < static_cast<int>(track.measures.size())) {
                            const auto& nMeas = track.measures[static_cast<size_t>(nm)];
                            if (nb < nMeas.beats.size())
                                return &nMeas.beats[nb];
                            ++nm;
                            nb = 0;
                        }
                        return nullptr;
                    };

                    const Beat* prevBeat = findPrevBeatBefore(mIdx, bIdx);

                    int noteCount = static_cast<int>(beat.notes.size());
                    bool beatHasLetRing = false;

                    // beat.notes is sorted by stringIndex ascending (0 = high e, 5 = low E).
                    // Downstrum (downstroke): sweeps from LOWEST string (5 -> 0) down to high e.
                    // Upstrum (upstroke): sweeps from HIGHEST string (0 -> 5) up to low E.
                    bool isExplicitStrum = (beat.downstroke || beat.upstroke);
                    bool sweepLowToHigh = !beat.upstroke; // Downstroke & default strum sweep Low E -> High e
                    double perStringStepQ = 0.0;
                    if (noteCount > 1 && !track.isPercussion) {
                        if (isExplicitStrum) {
                            // Guitar Pro musical note-duration brush sweep (1/128, 1/64, 1/32, 1/16, 1/8, 1/4)
                            // Cap smoothly to 88% of beat length so a slow brush never overflows past the beat.
                            double desiredTotalQ = beat.getStrumTotalQuarters();
                            double maxTotalQ = std::max(0.02, beatLenQ * 0.88);
                            double actualTotalQ = std::min(desiredTotalQ, maxTotalQ);
                            perStringStepQ = actualTotalQ / static_cast<double>(noteCount - 1);
                        } else {
                            double maxTotalSpread = std::max(0.015, beatLenQ * 0.25);
                            perStringStepQ = std::min(0.009, maxTotalSpread / static_cast<double>(noteCount - 1));
                        }
                    }

                    // Optional Evolution pick-direction keyswitch (Downstroke / Upstroke)
                    int strumDirKs = -1;
                    if (!track.isPercussion) {
                        if (beat.downstroke && art.downstrokeKeyswitch >= 0) strumDirKs = art.downstrokeKeyswitch;
                        else if (beat.upstroke && art.upstrokeKeyswitch >= 0) strumDirKs = art.upstrokeKeyswitch;
                    }
                    if (strumDirKs >= 0 && strumDirKs <= 127) {
                        double ksOnQ = std::max(0.0, beatQ - 0.018);
                        double ksOffQ = std::min(tl->totalQuarters, beatQ + std::min(beatLenQ * 0.5, 0.14));
                        events.push_back({ ksOnQ, juce::MidiMessage::noteOn(baseCh, strumDirKs, static_cast<juce::uint8>(100)), 0 });
                        events.push_back({ ksOffQ, juce::MidiMessage::noteOff(baseCh, strumDirKs), 4 });
                    }

                    for (int nOrder = 0; nOrder < noteCount; ++nOrder) {
                        size_t noteIdx = static_cast<size_t>(sweepLowToHigh ? (noteCount - 1 - nOrder) : nOrder);
                        const auto& note = beat.notes[noteIdx];
                        if (note.isTied)
                            continue;

                        // Per-string channel routing for Orange Tree Samples MIDI Guitar Mode (Ch 1 = string 0 .. Ch 6 = string 5)
                        int ch = (!track.isPercussion && art.midiGuitarModePerString)
                            ? std::clamp(note.stringIndex + 1, 1, 16)
                            : baseCh;

                        double strumOffset = (noteCount > 1 && !track.isPercussion) ? (nOrder * perStringStepQ) : 0.0;
                        double measBpm = std::clamp(song.getMeasureTempo(mIdx), 20.0, 360.0);
                        double humanTimingQ = static_cast<double>(note.humanizeTimingMs) * (measBpm / 60000.0);
                        double noteStartQ = std::clamp(beatQ + strumOffset + humanTimingQ, 0.0, std::max(0.0, tl->totalQuarters - 0.02));

                        int midiNote = track.getMidiNoteFor(note.stringIndex, note.fret);
                        if (!track.isPercussion)
                            midiNote = std::clamp(midiNote + art.midiOctaveOffset * 12, 0, 127);

                        if (note.harmonicType == HarmonicType::Natural && !track.isPercussion && art.harmonicKeyswitch < 0) {
                            if (note.fret == 12) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 12) + art.midiOctaveOffset * 12, 0, 127);
                            else if (note.fret == 7) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 0) + 19 + art.midiOctaveOffset * 12, 0, 127);
                            else if (note.fret == 5) midiNote = std::clamp(track.getMidiNoteFor(note.stringIndex, 0) + 24 + art.midiOctaveOffset * 12, 0, 127);
                        } else if (note.harmonicType == HarmonicType::Pinch && !track.isPercussion
                                   && !art.useVelocityArticulationRanges && art.pinchHarmonicKeyswitch < 0) {
                            midiNote = std::min(127, midiNote + 12);
                        }

                        const Note* prevSameStr = (prevBeat && !prevBeat->isRest) ? prevBeat->findNoteOnString(note.stringIndex) : nullptr;

                        bool isHopoTarget = prevSameStr && prevSameStr->isHammerOnPullOff;
                        bool isSlideTarget = prevSameStr && (prevSameStr->slideType == SlideType::LegatoSlide || prevSameStr->slideType == SlideType::ShiftSlide);

                        // Velocity computation (respects Orange Tree Evolution velocity articulation ranges!)
                        int vel = art.computeMidiVelocity(note, isHopoTarget, track.isPercussion);
                        // Subtle upstrum humanization without ever crossing out of the active velocity articulation band
                        if (beat.upstroke && !track.isPercussion && noteCount > 1) {
                            int minSafe = note.isDead ? art.deadNoteVelMin
                                : (note.isPalmMute ? art.palmMuteVelMin
                                : (note.harmonicType == HarmonicType::Pinch ? art.squealVelMin : art.sustainVelMin));
                            if (!art.useVelocityArticulationRanges) minSafe = 1;
                            vel = std::max(minSafe, vel - 6 - nOrder);
                        }
                        int desiredKs = art.resolveKeyswitch(note, isHopoTarget, isSlideTarget);

                        double gate = 0.94;
                        if (note.isDead) gate = art.deadNoteGateFactor;
                        else if (note.isPalmMute) gate = art.palmMuteGateFactor;
                        if (note.isStaccato) gate = std::min(gate, 0.42);
                        if (note.isLetRing) {
                            gate = 1.65;
                            beatHasLetRing = true;
                        }
                        if (std::abs(note.humanizeDurationScale - 1.0f) > 0.005f)
                            gate = std::clamp(gate * static_cast<double>(note.humanizeDurationScale), 0.12, 1.85);

                        // Accumulate tied notes on the same string across beat AND measure boundaries
                        double totalLenQ = beatLenQ;
                        double tailBeatLenQ = beatLenQ;
                        const Note* tailNote = &note;
                        int tailM = mIdx;
                        size_t tailB = bIdx;
                        bool anyVibratoInChain = note.isVibrato;

                        {
                            int cm = mIdx;
                            size_t cb = bIdx + 1;
                            while (cm < static_cast<int>(track.measures.size())) {
                                const auto& cMeas = track.measures[static_cast<size_t>(cm)];
                                if (cb >= cMeas.beats.size()) {
                                    ++cm;
                                    cb = 0;
                                    continue;
                                }
                                const auto& cBeat = cMeas.beats[cb];
                                const auto* tiedNext = cBeat.isRest ? nullptr : cBeat.findNoteOnString(note.stringIndex);
                                if (tiedNext && tiedNext->isTied) {
                                    double cLen = cBeat.getQuarterLength();
                                    totalLenQ += cLen;
                                    tailBeatLenQ = cLen;
                                    tailNote = tiedNext;
                                    tailM = cm;
                                    tailB = cb;
                                    if (tiedNext->isVibrato) anyVibratoInChain = true;
                                    ++cb;
                                } else {
                                    break;
                                }
                            }
                        }

                        // Resolve target note immediately after the note (or after its cross-measure tie chain)
                        const Beat* afterChainBeat = findNextBeatAfter(tailM, tailB);
                        const Note* afterChainNextSameStr = (afterChainBeat && !afterChainBeat->isRest)
                            ? afterChainBeat->findNoteOnString(note.stringIndex) : nullptr;
                        bool hasNextTargetOnString = (afterChainNextSameStr != nullptr && !afterChainNextSameStr->isTied);
                        bool effectiveHopoOut = tailNote->isHammerOnPullOff || note.isHammerOnPullOff;
                        SlideType effectiveSlideOut = (tailNote->slideType != SlideType::None) ? tailNote->slideType : note.slideType;

                        double targetEndQ = beatQ + totalLenQ * gate;
                        if (!note.isDead && !note.isPalmMute && !note.isStaccato && !note.isLetRing && totalLenQ > beatLenQ) {
                            // Keep multi-beat / cross-measure ties sustaining cleanly right up to the end of the tie chain
                            targetEndQ = beatQ + std::max(totalLenQ * gate, totalLenQ - 0.06);
                        }
                        double noteEndQ = std::min(tl->totalQuarters, std::max(noteStartQ + 0.05, targetEndQ));
                        double noteDurQ = std::max(0.05, noteEndQ - noteStartQ);

                        // Guaranteed Legato Overlap for HO/PO & Legato Slide (works seamlessly across barlines & after tie chains!)
                        bool needsLegatoOverlap = !track.isPercussion && hasNextTargetOnString && (
                            (effectiveHopoOut && art.useNativeLegatoHopo) ||
                            ((effectiveSlideOut == SlideType::LegatoSlide || effectiveSlideOut == SlideType::ShiftSlide) && art.useNativeLegatoSlide));
                        if (needsLegatoOverlap) {
                            // Overlap origin note strictly past the next beat's NoteOn (~30ms at 120 BPM)
                            noteEndQ = std::min(tl->totalQuarters, beatQ + totalLenQ + 0.06);
                            noteDurQ = std::max(0.05, noteEndQ - noteStartQ);
                        }

                        // Keyswitch emission: Non-Latching (held across NoteOn — Evolution default) vs Latching
                        if (!track.isPercussion && desiredKs >= 0 && desiredKs <= 127) {
                            if (art.nonLatchingKeyswitches) {
                                double ksOnQ = std::max(0.0, noteStartQ - 0.015);
                                double ksOffQ = std::min(tl->totalQuarters, noteStartQ + std::min(noteDurQ * 0.65, 0.14));
                                events.push_back({ ksOnQ, juce::MidiMessage::noteOn(ch, desiredKs, static_cast<juce::uint8>(100)), 0 });
                                events.push_back({ ksOffQ, juce::MidiMessage::noteOff(ch, desiredKs), 4 });
                            } else if (desiredKs != lastKeyswitchSent) {
                                double ksOnQ = std::max(0.0, noteStartQ - 0.015);
                                events.push_back({ ksOnQ, juce::MidiMessage::noteOn(ch, desiredKs, static_cast<juce::uint8>(100)), 0 });
                                events.push_back({ ksOnQ + 0.02, juce::MidiMessage::noteOff(ch, desiredKs), 1 });
                                lastKeyswitchSent = desiredKs;
                            }
                        }

                        // Sustain Pedal CC#64 for Let Ring
                        if (!track.isPercussion && note.isLetRing && art.useSustainPedalForLetRing) {
                            events.push_back({ noteStartQ, juce::MidiMessage::controllerEvent(ch, 64, 127), 1 });
                            events.push_back({ noteEndQ, juce::MidiMessage::controllerEvent(ch, 64, 0), 4 });
                        }

                        // Reset pitch bend cleanly if no bend/slide active
                        if (!track.isPercussion && note.bendType == BendType::None && effectiveSlideOut == SlideType::None && !isSlideTarget) {
                            events.push_back({ noteStartQ, juce::MidiMessage::pitchWheel(ch, 8192), 1 });
                        }

                        // Pre-bend sets pitch wheel right before Note On
                        if (!track.isPercussion && (note.bendType == BendType::PreBend || note.bendType == BendType::PreBendRelease)) {
                            int pb = semitonesToPitchWheel(note.bendSemitones, art.pitchBendRangeSemitones);
                            events.push_back({ noteStartQ, juce::MidiMessage::pitchWheel(ch, pb), 1 });
                        }

                        // Note On
                        events.push_back({ noteStartQ, juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), 2 });

                        // Expressive Pitch Bend curve
                        if (!track.isPercussion && note.bendType != BendType::None && note.bendSemitones > 0.05f) {
                            constexpr int steps = 16;
                            for (int s = 0; s <= steps; ++s) {
                                double frac = static_cast<double>(s) / steps;
                                float semi = 0.0f;
                                switch (note.bendType) {
                                    case BendType::Bend:
                                        semi = note.bendSemitones * static_cast<float>(std::min(1.0, frac * 2.2));
                                        break;
                                    case BendType::BendRelease:
                                        semi = note.bendSemitones * static_cast<float>(frac < 0.5 ? (frac * 2.0) : ((1.0 - frac) * 2.0));
                                        break;
                                    case BendType::PreBend:
                                        semi = note.bendSemitones;
                                        break;
                                    case BendType::PreBendRelease:
                                        semi = note.bendSemitones * static_cast<float>(1.0 - frac);
                                        break;
                                    default: break;
                                }
                                int pb = semitonesToPitchWheel(semi, art.pitchBendRangeSemitones);
                                events.push_back({ noteStartQ + frac * noteDurQ * 0.92, juce::MidiMessage::pitchWheel(ch, pb), 3 });
                            }
                            events.push_back({ noteEndQ, juce::MidiMessage::pitchWheel(ch, 8192), 4 });
                        }

                        // Synthetic Pitch-Bend Slide fallback (used when native legato slide KS isn't handling it, or for slide-out)
                        bool useSyntheticSlide = !track.isPercussion && effectiveSlideOut != SlideType::None && (
                            effectiveSlideOut == SlideType::SlideOutDown || effectiveSlideOut == SlideType::SlideOutUp ||
                            !art.useNativeLegatoSlide || art.slideKeyswitch < 0);
                        if (useSyntheticSlide) {
                            float targetSemi = 0.0f;
                            if ((effectiveSlideOut == SlideType::LegatoSlide || effectiveSlideOut == SlideType::ShiftSlide) && afterChainNextSameStr) {
                                targetSemi = static_cast<float>(afterChainNextSameStr->fret - note.fret);
                            } else if (effectiveSlideOut == SlideType::SlideOutDown) {
                                targetSemi = -4.0f;
                            } else if (effectiveSlideOut == SlideType::SlideOutUp) {
                                targetSemi = 4.0f;
                            }
                            if (std::abs(targetSemi) > 0.1f) {
                                // Glide smoothly across the latter half of the tail beat (works across barlines & tie chains!)
                                double slideSpanQ = std::min(noteDurQ * 0.55, std::max(0.08, tailBeatLenQ * 0.55));
                                double slideStartQ = std::max(noteStartQ, noteEndQ - slideSpanQ);
                                constexpr int steps = 10;
                                for (int s = 1; s <= steps; ++s) {
                                    double frac = static_cast<double>(s) / steps;
                                    double tQ = slideStartQ + slideSpanQ * 0.96 * frac;
                                    int pb = semitonesToPitchWheel(targetSemi * static_cast<float>(frac), art.pitchBendRangeSemitones);
                                    events.push_back({ tQ, juce::MidiMessage::pitchWheel(ch, pb), 3 });
                                }
                                events.push_back({ noteEndQ, juce::MidiMessage::pitchWheel(ch, 8192), 4 });
                            }
                        }

                        // Vibrato via Mod Wheel (CC#1)
                        if (!track.isPercussion && anyVibratoInChain) {
                            events.push_back({ noteStartQ + 0.02, juce::MidiMessage::controllerEvent(ch, art.vibratoCC, art.vibratoDepth), 3 });
                            events.push_back({ noteEndQ, juce::MidiMessage::controllerEvent(ch, art.vibratoCC, 0), 4 });
                        }

                        // Note Off
                        events.push_back({ noteEndQ, juce::MidiMessage::noteOff(ch, midiNote), 5 });
                    }
                    (void)beatHasLetRing;
                }

                beatQ += beatLenQ;
            }
        }

        std::stable_sort(events.begin(), events.end(), [](const TimedMidiEvent& a, const TimedMidiEvent& b) {
            if (std::abs(a.quarterPos - b.quarterPos) > 1e-6)
                return a.quarterPos < b.quarterPos;
            return a.priority < b.priority;
        });
    }

    return tl;
}

bool AudioEngine::loadTrackInstrument(int trackIndex, const juce::PluginDescription& desc, juce::String& errorOut) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size())) {
        errorOut = "Gecersiz kanal indeksi.";
        return false;
    }

    auto instance = vstManager.createPluginInstance(desc, currentSampleRate, currentBlockSize, errorOut);
    if (!instance)
        return false;

    instance->prepareToPlay(currentSampleRate, currentBlockSize);
    instance->setPlayHead(this);

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    if (chain.instrumentNode) {
        vstManager.closePluginWindow(chain.instrumentNode->getProcessor());
        graph->removeNode(chain.instrumentNode->nodeID);
    }

    chain.instrumentName = desc.name;
    chain.instrumentBypassed = false;
    chain.instrumentNode = graph->addNode(std::move(instance));
    rebuildTrackConnections(chain);
    return true;
}

bool AudioEngine::loadTrackInstrumentById(int trackIndex, const juce::String& fileOrId, const juce::String& stateBase64, juce::String& errorOut) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return false;

    auto instance = vstManager.createPluginByIdentifier(fileOrId, currentSampleRate, currentBlockSize, errorOut);
    if (!instance)
        return false;

    if (stateBase64.isNotEmpty()) {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding(stateBase64))
            instance->setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    }
    instance->prepareToPlay(currentSampleRate, currentBlockSize);
    instance->setPlayHead(this);

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    if (chain.instrumentNode) {
        vstManager.closePluginWindow(chain.instrumentNode->getProcessor());
        graph->removeNode(chain.instrumentNode->nodeID);
    }

    chain.instrumentName = instance->getName();
    chain.instrumentBypassed = false;
    chain.instrumentNode = graph->addNode(std::move(instance));
    rebuildTrackConnections(chain);
    return true;
}

void AudioEngine::removeTrackInstrument(int trackIndex) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    if (chain.instrumentNode) {
        vstManager.closePluginWindow(chain.instrumentNode->getProcessor());
        graph->removeNode(chain.instrumentNode->nodeID);
        chain.instrumentNode = nullptr;
        chain.instrumentName.clear();
        rebuildTrackConnections(chain);
    }
}

void AudioEngine::setTrackInstrumentBypassed(int trackIndex, bool bypassed) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    chain.instrumentBypassed = bypassed;
    rebuildTrackConnections(chain);
}

void AudioEngine::openTrackInstrumentEditor(int trackIndex) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    if (chain.instrumentNode)
        vstManager.openPluginWindow(chain.instrumentNode->getProcessor(), "VST3 Instrument: " + chain.instrumentName);
}

bool AudioEngine::hasTrackInstrument(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return false;
    return trackChains[static_cast<size_t>(trackIndex)].instrumentNode != nullptr;
}

bool AudioEngine::hasAnyTrackInstrument() const {
    for (const auto& chain : trackChains) {
        if (chain.instrumentNode != nullptr && !chain.instrumentBypassed)
            return true;
    }
    return false;
}

juce::String AudioEngine::getTrackInstrumentName(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return {};
    return trackChains[static_cast<size_t>(trackIndex)].instrumentName;
}

bool AudioEngine::loadTrackFx(int trackIndex, int fxSlot, const juce::PluginDescription& desc, juce::String& errorOut) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4) {
        errorOut = "Gecersiz kanal veya FX slotu.";
        return false;
    }

    auto instance = vstManager.createPluginInstance(desc, currentSampleRate, currentBlockSize, errorOut);
    if (!instance)
        return false;

    instance->prepareToPlay(currentSampleRate, currentBlockSize);
    instance->setPlayHead(this);

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    auto slotIdx = static_cast<size_t>(fxSlot);
    if (chain.fxNodes[slotIdx]) {
        vstManager.closePluginWindow(chain.fxNodes[slotIdx]->getProcessor());
        graph->removeNode(chain.fxNodes[slotIdx]->nodeID);
    }

    chain.fxNames[slotIdx] = desc.name;
    chain.fxBypassed[slotIdx] = false;
    chain.fxNodes[slotIdx] = graph->addNode(std::move(instance));
    rebuildTrackConnections(chain);
    return true;
}

bool AudioEngine::loadTrackFxById(int trackIndex, int fxSlot, const juce::String& fileOrId, const juce::String& stateBase64, juce::String& errorOut) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4)
        return false;

    auto instance = vstManager.createPluginByIdentifier(fileOrId, currentSampleRate, currentBlockSize, errorOut);
    if (!instance)
        return false;

    if (stateBase64.isNotEmpty()) {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding(stateBase64))
            instance->setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    }
    instance->prepareToPlay(currentSampleRate, currentBlockSize);
    instance->setPlayHead(this);

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    auto slotIdx = static_cast<size_t>(fxSlot);
    if (chain.fxNodes[slotIdx]) {
        vstManager.closePluginWindow(chain.fxNodes[slotIdx]->getProcessor());
        graph->removeNode(chain.fxNodes[slotIdx]->nodeID);
    }

    chain.fxNames[slotIdx] = instance->getName();
    chain.fxBypassed[slotIdx] = false;
    chain.fxNodes[slotIdx] = graph->addNode(std::move(instance));
    rebuildTrackConnections(chain);
    return true;
}

void AudioEngine::removeTrackFx(int trackIndex, int fxSlot) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4)
        return;

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    auto slotIdx = static_cast<size_t>(fxSlot);
    if (chain.fxNodes[slotIdx]) {
        vstManager.closePluginWindow(chain.fxNodes[slotIdx]->getProcessor());
        graph->removeNode(chain.fxNodes[slotIdx]->nodeID);
        chain.fxNodes[slotIdx] = nullptr;
        chain.fxNames[slotIdx].clear();
        rebuildTrackConnections(chain);
    }
}

void AudioEngine::setTrackFxBypassed(int trackIndex, int fxSlot, bool bypassed) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4)
        return;

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    chain.fxBypassed[static_cast<size_t>(fxSlot)] = bypassed;
    rebuildTrackConnections(chain);
}

void AudioEngine::openTrackFxEditor(int trackIndex, int fxSlot) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4)
        return;
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    auto slotIdx = static_cast<size_t>(fxSlot);
    if (chain.fxNodes[slotIdx])
        vstManager.openPluginWindow(chain.fxNodes[slotIdx]->getProcessor(), "VST3 FX: " + chain.fxNames[slotIdx]);
}

juce::String AudioEngine::getTrackFxName(int trackIndex, int fxSlot) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4)
        return {};
    return trackChains[static_cast<size_t>(trackIndex)].fxNames[static_cast<size_t>(fxSlot)];
}

void AudioEngine::capturePluginStatesIntoSong(Song& song) {
    size_t count = std::min(song.tracks.size(), trackChains.size());
    for (size_t i = 0; i < count; ++i) {
        auto& t = song.tracks[i];
        auto& chain = trackChains[i];

        if (chain.instrumentNode) {
            if (auto* inst = dynamic_cast<juce::AudioPluginInstance*>(chain.instrumentNode->getProcessor())) {
                juce::MemoryBlock mb;
                inst->getStateInformation(mb);
                t.instrumentPlugin.pluginName = chain.instrumentName;
                t.instrumentPlugin.pluginIdentifier = inst->getPluginDescription().createIdentifierString();
                t.instrumentPlugin.fileOrIdentifier = inst->getPluginDescription().fileOrIdentifier;
                t.instrumentPlugin.bypassed = chain.instrumentBypassed;
                t.instrumentPlugin.stateBase64 = mb.toBase64Encoding();
            }
        } else {
            t.instrumentPlugin.clear();
        }

        t.fxPlugins.resize(4);
        for (size_t s = 0; s < 4; ++s) {
            if (chain.fxNodes[s]) {
                if (auto* fx = dynamic_cast<juce::AudioPluginInstance*>(chain.fxNodes[s]->getProcessor())) {
                    juce::MemoryBlock mb;
                    fx->getStateInformation(mb);
                    t.fxPlugins[s].pluginName = chain.fxNames[s];
                    t.fxPlugins[s].pluginIdentifier = fx->getPluginDescription().createIdentifierString();
                    t.fxPlugins[s].fileOrIdentifier = fx->getPluginDescription().fileOrIdentifier;
                    t.fxPlugins[s].bypassed = chain.fxBypassed[s];
                    t.fxPlugins[s].stateBase64 = mb.toBase64Encoding();
                }
            } else {
                t.fxPlugins[s].clear();
            }
        }
    }
}

void AudioEngine::restorePluginsFromSong(const Song& song) {
    syncTracksWithSong(song);
    for (size_t i = 0; i < song.tracks.size(); ++i) {
        const auto& t = song.tracks[i];
        juce::String err;
        if (!t.instrumentPlugin.isEmpty()) {
            juce::String id = t.instrumentPlugin.pluginIdentifier.isNotEmpty()
                ? t.instrumentPlugin.pluginIdentifier
                : t.instrumentPlugin.fileOrIdentifier;
            if (loadTrackInstrumentById(static_cast<int>(i), id, t.instrumentPlugin.stateBase64, err))
                setTrackInstrumentBypassed(static_cast<int>(i), t.instrumentPlugin.bypassed);
        }
        for (size_t s = 0; s < std::min<size_t>(4, t.fxPlugins.size()); ++s) {
            if (!t.fxPlugins[s].isEmpty()) {
                juce::String id = t.fxPlugins[s].pluginIdentifier.isNotEmpty()
                    ? t.fxPlugins[s].pluginIdentifier
                    : t.fxPlugins[s].fileOrIdentifier;
                if (loadTrackFxById(static_cast<int>(i), static_cast<int>(s), id, t.fxPlugins[s].stateBase64, err))
                    setTrackFxBypassed(static_cast<int>(i), static_cast<int>(s), t.fxPlugins[s].bypassed);
            }
        }
    }
}

void AudioEngine::play() {
    if (exportSessionActive.load(std::memory_order_acquire))
        return;
    lastMetronomeBeatIndex = -1;
    playing.store(true, std::memory_order_relaxed);
}

void AudioEngine::pause() {
    playing.store(false, std::memory_order_relaxed);
    panicAllNotesOff();
}

void AudioEngine::stop() {
    playing.store(false, std::memory_order_relaxed);
    playheadQuarter.store(0.0, std::memory_order_relaxed);
    currentMeasureAtomic.store(0, std::memory_order_relaxed);
    currentBeatAtomic.store(0, std::memory_order_relaxed);
    panicAllNotesOff();
}

void AudioEngine::setLoopMeasures(int startMeasure, int endMeasure) {
    int a = std::min(startMeasure, endMeasure);
    int b = std::max(startMeasure, endMeasure);
    loopStartMeasure.store(std::max(0, a), std::memory_order_relaxed);
    loopEndMeasure.store(std::max(0, b), std::memory_order_relaxed);
}

void AudioEngine::setPlayheadPosition(int measureIndex, int beatIndex) {
    std::shared_ptr<CompiledTimeline> tl;
    {
        const juce::SpinLock::ScopedLockType sl(timelineLock);
        tl = currentTimeline;
    }
    if (!tl || tl->measures.empty())
        return;

    int mClamped = std::clamp(measureIndex, 0, static_cast<int>(tl->measures.size()) - 1);
    const auto& mSpan = tl->measures[static_cast<size_t>(mClamped)];
    double q = mSpan.startQuarter;
    if (beatIndex >= 0 && beatIndex < static_cast<int>(mSpan.beatStarts.size()))
        q = mSpan.beatStarts[static_cast<size_t>(beatIndex)];

    playheadQuarter.store(q, std::memory_order_relaxed);
    currentMeasureAtomic.store(mClamped, std::memory_order_relaxed);
    currentBeatAtomic.store(std::max(0, beatIndex), std::memory_order_relaxed);
    lastMetronomeBeatIndex = -1;
}

void AudioEngine::getPlayheadPosition(int& measureIndex, int& beatIndex, double& currentQuarter) const {
    measureIndex = currentMeasureAtomic.load(std::memory_order_relaxed);
    beatIndex = currentBeatAtomic.load(std::memory_order_relaxed);
    currentQuarter = playheadQuarter.load(std::memory_order_relaxed);
}

void AudioEngine::auditionNote(int trackIndex, const Track& track, const Note& note, double durationSec) {
    if (exportSessionActive.load(std::memory_order_acquire))
        return;
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;
    if (!hasTrackInstrument(trackIndex))
        return;

    const auto& art = track.articulation;
    int ch = (!track.isPercussion && art.midiGuitarModePerString)
        ? std::clamp(note.stringIndex + 1, 1, 16)
        : std::clamp(track.midiChannel, 1, 16);

    int midiNote = track.getMidiNoteFor(note.stringIndex, note.fret);
    if (!track.isPercussion)
        midiNote = std::clamp(midiNote + art.midiOctaveOffset * 12, 0, 127);

    int vel = art.computeMidiVelocity(note, false, track.isPercussion);
    int ks = art.resolveKeyswitch(note, false, false);

    int64_t nowSample = totalSamplesProcessed;
    int64_t durSamples = static_cast<int64_t>(std::max(0.08, durationSec) * currentSampleRate);

    const juce::SpinLock::ScopedLockType sl(auditionLock);
    if (!track.isPercussion && ks >= 0 && ks <= 127) {
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, ks, static_cast<juce::uint8>(100)), nowSample });
        int64_t ksHold = art.nonLatchingKeyswitches ? std::min<int64_t>(durSamples / 2, static_cast<int64_t>(0.12 * currentSampleRate)) : 256;
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, ks), nowSample + std::max<int64_t>(256, ksHold) });
    }
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, 8192), nowSample });
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), nowSample + 48 });
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, midiNote), nowSample + durSamples });
}

void AudioEngine::auditionBeat(int trackIndex, const Track& track, const Beat& beat) {
    if (exportSessionActive.load(std::memory_order_acquire)) return;
    if (beat.isRest || beat.notes.empty()) return;
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size())) return;
    if (!hasTrackInstrument(trackIndex)) return;

    const auto& art = track.articulation;
    int noteCount = static_cast<int>(beat.notes.size());
    bool sweepLowToHigh = !beat.upstroke;
    bool isExplicitStrum = (beat.downstroke || beat.upstroke);
    double bpm = std::clamp(currentBpmAtomic.load(std::memory_order_relaxed), 30.0, 300.0);
    double stepSec = 0.0;
    if (noteCount > 1 && !track.isPercussion) {
        if (isExplicitStrum) {
            double beatQ = beat.getQuarterLength();
            double totalStrumQ = std::min(beat.getStrumTotalQuarters(), std::max(0.04, beatQ * 0.88));
            double totalStrumSec = totalStrumQ * (60.0 / bpm);
            stepSec = totalStrumSec / static_cast<double>(noteCount - 1);
        } else {
            stepSec = 0.006;
        }
    }

    int64_t baseSample = totalSamplesProcessed;
    double totalSweepSec = stepSec * static_cast<double>(std::max(0, noteCount - 1));
    int64_t durSamples = static_cast<int64_t>(std::max(0.55, totalSweepSec + 0.40) * currentSampleRate);

    const juce::SpinLock::ScopedLockType sl(auditionLock);
    for (int nOrder = 0; nOrder < noteCount; ++nOrder) {
        const auto& note = beat.notes[static_cast<size_t>(sweepLowToHigh ? (noteCount - 1 - nOrder) : nOrder)];
        int ch = (!track.isPercussion && art.midiGuitarModePerString)
            ? std::clamp(note.stringIndex + 1, 1, 16)
            : std::clamp(track.midiChannel, 1, 16);

        int midiNote = track.getMidiNoteFor(note.stringIndex, note.fret);
        if (!track.isPercussion)
            midiNote = std::clamp(midiNote + art.midiOctaveOffset * 12, 0, 127);

        int vel = art.computeMidiVelocity(note, false, track.isPercussion);
        if (beat.upstroke && !track.isPercussion && noteCount > 1) {
            int minSafe = art.useVelocityArticulationRanges
                ? (note.isDead ? art.deadNoteVelMin : (note.isPalmMute ? art.palmMuteVelMin : art.sustainVelMin))
                : 1;
            vel = std::max(minSafe, vel - 6 - nOrder);
        }

        int64_t offsetSamples = static_cast<int64_t>(nOrder * stepSec * currentSampleRate);
        int64_t startSmp = baseSample + offsetSamples;

        int ks = art.resolveKeyswitch(note, false, false);
        if (!track.isPercussion && ks >= 0 && ks <= 127) {
            pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, ks, static_cast<juce::uint8>(100)), startSmp });
            pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, ks), startSmp + 2048 });
        }
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, 8192), startSmp });
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), startSmp + 48 });
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, midiNote), startSmp + durSamples });
    }
}

void AudioEngine::panicAllNotesOff() {
    pendingAllNotesOff.store(true, std::memory_order_relaxed);
}

void AudioEngine::getTrackLevels(int trackIndex, float& outL, float& outR) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || !trackChains[static_cast<size_t>(trackIndex)].mixer) {
        outL = outR = 0.0f;
        return;
    }
    outL = trackChains[static_cast<size_t>(trackIndex)].mixer->getPeakLeft();
    outR = trackChains[static_cast<size_t>(trackIndex)].mixer->getPeakRight();
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device) {
    currentSampleRate = device->getCurrentSampleRate();
    currentBlockSize = device->getCurrentBufferSizeSamples();
    scratchAudioBuffer.setSize(2, currentBlockSize);
    if (graph) {
        graph->setPlayConfigDetails(0, 2, currentSampleRate, currentBlockSize);
        graph->prepareToPlay(currentSampleRate, currentBlockSize);
    }
}

void AudioEngine::audioDeviceStopped() {
    if (graph)
        graph->releaseResources();
}

void AudioEngine::audioDeviceIOCallbackWithContext(const float* const*,
                                                   int,
                                                   float* const* outputChannelData,
                                                   int numOutputChannels,
                                                   int numSamples,
                                                   const juce::AudioIODeviceCallbackContext&) {
    if (scratchAudioBuffer.getNumSamples() < numSamples)
        scratchAudioBuffer.setSize(2, numSamples, false, false, true);

    scratchAudioBuffer.clear();
    if (perTrackMidiBuffers.size() < trackChains.size())
        perTrackMidiBuffers.resize(trackChains.size());

    for (auto& mb : perTrackMidiBuffers)
        mb.clear();

    // Handle Panic / All Notes Off
    if (pendingAllNotesOff.exchange(false, std::memory_order_relaxed)) {
        for (size_t t = 0; t < trackChains.size(); ++t) {
            for (int ch = 1; ch <= 16; ++ch) {
                perTrackMidiBuffers[t].addEvent(juce::MidiMessage::controllerEvent(ch, 64, 0), 0);
                perTrackMidiBuffers[t].addEvent(juce::MidiMessage::allNotesOff(ch), 0);
                perTrackMidiBuffers[t].addEvent(juce::MidiMessage::pitchWheel(ch, 8192), 0);
            }
        }
    }

    // Drain Live Audition MIDI events scheduled for this block
    {
        const juce::SpinLock::ScopedLockType sl(auditionLock);
        int64_t blockStartSmp = totalSamplesProcessed;
        int64_t blockEndSmp = blockStartSmp + numSamples;

        auto it = pendingAudition.begin();
        while (it != pendingAudition.end()) {
            if (it->triggerSample < blockEndSmp) {
                int offset = static_cast<int>(std::clamp<int64_t>(it->triggerSample - blockStartSmp, 0, numSamples - 1));
                if (it->trackIndex >= 0 && it->trackIndex < static_cast<int>(perTrackMidiBuffers.size()))
                    perTrackMidiBuffers[static_cast<size_t>(it->trackIndex)].addEvent(it->message, offset);
                it = pendingAudition.erase(it);
            } else {
                ++it;
            }
        }
    }

    // Sequencer playback block
    if (playing.load(std::memory_order_relaxed)) {
        std::shared_ptr<CompiledTimeline> tl;
        {
            const juce::SpinLock::ScopedLockType sl(timelineLock);
            tl = currentTimeline;
        }

        if (tl && !tl->measures.empty()) {
            double qStart = playheadQuarter.load(std::memory_order_relaxed);

            // Locate current measure
            int mIdx = 0;
            for (size_t i = 0; i < tl->measures.size(); ++i) {
                if (qStart >= tl->measures[i].startQuarter - 1e-6)
                    mIdx = static_cast<int>(i);
                else
                    break;
            }

            const auto& mSpan = tl->measures[static_cast<size_t>(mIdx)];
            double bpm = std::clamp(mSpan.tempo, 20.0, 350.0);
            currentBpmAtomic.store(bpm, std::memory_order_relaxed);
            currentTimeSigNumAtomic.store(mSpan.timeSigNum, std::memory_order_relaxed);
            currentTimeSigDenAtomic.store(mSpan.timeSigDen, std::memory_order_relaxed);

            double quartersPerSample = (bpm / 60.0) / std::max(8000.0, currentSampleRate);
            double blockQuarters = quartersPerSample * numSamples;
            double qEnd = qStart + blockQuarters;

            // Loop boundary check
            double endBoundaryQ = tl->totalQuarters;
            double loopStartQ = 0.0;
            bool doLoop = loopEnabled.load(std::memory_order_relaxed);
            if (doLoop) {
                int ls = std::clamp(loopStartMeasure.load(std::memory_order_relaxed), 0, static_cast<int>(tl->measures.size()) - 1);
                int le = std::clamp(loopEndMeasure.load(std::memory_order_relaxed), ls, static_cast<int>(tl->measures.size()) - 1);
                loopStartQ = tl->measures[static_cast<size_t>(ls)].startQuarter;
                endBoundaryQ = tl->measures[static_cast<size_t>(le)].startQuarter + tl->measures[static_cast<size_t>(le)].lengthQuarters;
                if (qStart < loopStartQ - 1e-5 || qStart >= endBoundaryQ) {
                    qStart = loopStartQ;
                    qEnd = qStart + blockQuarters;
                }
            }

            auto collectEventsInRange = [&](double rangeStart, double rangeEnd, int sampleOffsetBase) {
                size_t trackCount = std::min(tl->trackEvents.size(), perTrackMidiBuffers.size());
                for (size_t t = 0; t < trackCount; ++t) {
                    const auto& evs = tl->trackEvents[t];
                    auto it = std::lower_bound(evs.begin(), evs.end(), rangeStart,
                        [](const TimedMidiEvent& e, double val) { return e.quarterPos < val; });
                    for (; it != evs.end() && it->quarterPos < rangeEnd; ++it) {
                        int smp = sampleOffsetBase + static_cast<int>(std::round((it->quarterPos - rangeStart) / quartersPerSample));
                        smp = std::clamp(smp, 0, numSamples - 1);
                        perTrackMidiBuffers[t].addEvent(it->message, smp);
                    }
                }
            };

            if (qEnd <= endBoundaryQ) {
                collectEventsInRange(qStart, qEnd, 0);
                playheadQuarter.store(qEnd, std::memory_order_relaxed);
            } else {
                // Reached end of song or loop end
                collectEventsInRange(qStart, endBoundaryQ, 0);
                int splitSample = std::clamp(static_cast<int>(std::round((endBoundaryQ - qStart) / quartersPerSample)), 0, numSamples - 1);

                // Cleanly cut hanging notes & sustain pedal across channels at boundary
                for (size_t t = 0; t < perTrackMidiBuffers.size() && t < tl->trackMidiChannels.size(); ++t) {
                    for (int c = 1; c <= 8; ++c) {
                        perTrackMidiBuffers[t].addEvent(juce::MidiMessage::controllerEvent(c, 64, 0), splitSample);
                        perTrackMidiBuffers[t].addEvent(juce::MidiMessage::allNotesOff(c), splitSample);
                        perTrackMidiBuffers[t].addEvent(juce::MidiMessage::pitchWheel(c, 8192), splitSample);
                    }
                    int tc = tl->trackMidiChannels[t];
                    if (tc > 8) {
                        perTrackMidiBuffers[t].addEvent(juce::MidiMessage::controllerEvent(tc, 64, 0), splitSample);
                        perTrackMidiBuffers[t].addEvent(juce::MidiMessage::allNotesOff(tc), splitSample);
                        perTrackMidiBuffers[t].addEvent(juce::MidiMessage::pitchWheel(tc, 8192), splitSample);
                    }
                }

                if (doLoop) {
                    double remainderQ = qEnd - endBoundaryQ;
                    collectEventsInRange(loopStartQ, loopStartQ + remainderQ, splitSample);
                    playheadQuarter.store(loopStartQ + remainderQ, std::memory_order_relaxed);
                } else {
                    playing.store(false, std::memory_order_relaxed);
                    playheadQuarter.store(0.0, std::memory_order_relaxed);
                    currentMeasureAtomic.store(0, std::memory_order_relaxed);
                    currentBeatAtomic.store(0, std::memory_order_relaxed);
                }
            }

            // Update visual measure/beat trackers
            double curQ = playheadQuarter.load(std::memory_order_relaxed);
            currentMeasureAtomic.store(mIdx, std::memory_order_relaxed);
            int curBeat = 0;
            for (size_t b = 0; b < mSpan.beatStarts.size(); ++b) {
                if (curQ >= mSpan.beatStarts[b] - 1e-4)
                    curBeat = static_cast<int>(b);
            }
            currentBeatAtomic.store(curBeat, std::memory_order_relaxed);

            // Metronome trigger check
            if (metronomeEnabled.load(std::memory_order_relaxed)) {
                double relQ = curQ - mSpan.startQuarter;
                double beatUnit = 4.0 / static_cast<double>(std::max(1, mSpan.timeSigDen));
                int beatInBar = static_cast<int>(std::floor(relQ / beatUnit));
                int globalBeatKey = mIdx * 100 + beatInBar;
                if (globalBeatKey != lastMetronomeBeatIndex && beatInBar >= 0) {
                    lastMetronomeBeatIndex = globalBeatKey;
                    clickEnv = 0.28;
                    clickFreq = (beatInBar == 0) ? 1480.0 : 960.0;
                    clickPhase = 0.0;
                }
            }
        }
    }

    // Feed MIDI to each track's injector node
    for (size_t t = 0; t < trackChains.size(); ++t) {
        if (trackChains[t].midiInjector)
            trackChains[t].midiInjector->setBlockMidi(perTrackMidiBuffers[t]);
    }

    // Process full AudioProcessorGraph (all VST3 Instruments + FX chains + Mixers)
    scratchMidiBuffer.clear();
    if (graph)
        graph->processBlock(scratchAudioBuffer, scratchMidiBuffer);

    // Mix Metronome click if active
    if (clickEnv > 0.0005) {
        double phaseInc = juce::MathConstants<double>::twoPi * clickFreq / std::max(8000.0, currentSampleRate);
        double decay = std::exp(-1.0 / (0.018 * std::max(8000.0, currentSampleRate)));
        auto* outL = scratchAudioBuffer.getWritePointer(0);
        auto* outR = scratchAudioBuffer.getWritePointer(1);
        for (int s = 0; s < numSamples; ++s) {
            float sample = static_cast<float>(std::sin(clickPhase) * clickEnv);
            outL[s] += sample;
            outR[s] += sample;
            clickPhase += phaseInc;
            clickEnv *= decay;
        }
    }

    // Soft-clip protection & copy to hardware outputs
    float peak = 0.0f;
    for (int ch = 0; ch < numOutputChannels; ++ch) {
        float* dst = outputChannelData[ch];
        if (!dst) continue;
        const float* src = scratchAudioBuffer.getReadPointer(std::min(ch, scratchAudioBuffer.getNumChannels() - 1));
        for (int s = 0; s < numSamples; ++s) {
            float v = std::tanh(src[s]);
            dst[s] = v;
            peak = std::max(peak, std::abs(v));
        }
    }
    masterPeak.store(std::max(peak, masterPeak.load(std::memory_order_relaxed) * 0.85f), std::memory_order_relaxed);
    totalSamplesProcessed += numSamples;
}

juce::Optional<juce::AudioPlayHead::PositionInfo> AudioEngine::getPosition() const {
    juce::AudioPlayHead::PositionInfo info;
    if (exportSessionActive.load(std::memory_order_acquire)) {
        info.setIsPlaying(exportIsPlaying.load(std::memory_order_relaxed));
        info.setIsLooping(false);
        info.setBpm(exportBpm.load(std::memory_order_relaxed));
        info.setPpqPosition(exportPlayheadQuarter.load(std::memory_order_relaxed));
        int64_t tSmp = exportTimeSamples.load(std::memory_order_relaxed);
        info.setTimeInSamples(tSmp);
        info.setTimeInSeconds(static_cast<double>(tSmp) / std::max(8000.0, exportSampleRate));
        juce::AudioPlayHead::TimeSignature ts;
        ts.numerator = exportTimeSigNum.load(std::memory_order_relaxed);
        ts.denominator = exportTimeSigDen.load(std::memory_order_relaxed);
        info.setTimeSignature(ts);
        return info;
    }

    info.setIsPlaying(playing.load(std::memory_order_relaxed));
    info.setIsLooping(loopEnabled.load(std::memory_order_relaxed));
    info.setBpm(currentBpmAtomic.load(std::memory_order_relaxed));
    info.setPpqPosition(playheadQuarter.load(std::memory_order_relaxed));
    info.setTimeInSamples(totalSamplesProcessed);
    info.setTimeInSeconds(static_cast<double>(totalSamplesProcessed) / std::max(8000.0, currentSampleRate));
    juce::AudioPlayHead::TimeSignature ts;
    ts.numerator = currentTimeSigNumAtomic.load(std::memory_order_relaxed);
    ts.denominator = currentTimeSigDenAtomic.load(std::memory_order_relaxed);
    info.setTimeSignature(ts);
    return info;
}

bool AudioEngine::beginWavExportSession(const Song& song, const WavExportOptions& opts, juce::String& errorOut) {
    if (exportSessionActive.load(std::memory_order_acquire)) {
        errorOut = "Baska bir WAV disa aktarma islemi zaten devam ediyor.";
        return false;
    }
    if (opts.outputFile == juce::File()) {
        errorOut = "Gecerli bir cikti WAV dosya yolu secilmedi.";
        return false;
    }

    stop();
    updateMixerParams(song);
    exportTimeline = compileSong(song);
    if (!exportTimeline || exportTimeline->measures.empty()) {
        errorOut = "Disa aktarilacak olcu bulunamadi.";
        return false;
    }

    auto parentDir = opts.outputFile.getParentDirectory();
    if (!parentDir.exists() && !parentDir.createDirectory()) {
        errorOut = "Hedef klasor olusturulamadi: " + parentDir.getFullPathName();
        return false;
    }

    exportSongTitle = song.title;
    exportSongArtist = song.artist;
    exportSampleRate = std::clamp(opts.sampleRate, 22050.0, 192000.0);
    exportBlockSize = std::clamp(opts.blockSize, 64, 4096);

    // Detach live hardware callback cleanly (waits for any active audio block & calls releaseResources)
    deviceManager.removeAudioCallback(this);

    const bool nonRealtime = !opts.realtimePacing;
    if (graph) {
        graph->setNonRealtime(nonRealtime);
        for (auto& chain : trackChains) {
            if (chain.instrumentNode && chain.instrumentNode->getProcessor())
                chain.instrumentNode->getProcessor()->setNonRealtime(nonRealtime);
            for (auto& fx : chain.fxNodes) {
                if (fx && fx->getProcessor())
                    fx->getProcessor()->setNonRealtime(nonRealtime);
            }
        }
        graph->setPlayConfigDetails(0, 2, exportSampleRate, exportBlockSize);
        graph->prepareToPlay(exportSampleRate, exportBlockSize);
    }

    int startM = 0;
    if (opts.useMeasureRange)
        startM = std::clamp(opts.startMeasure, 0, static_cast<int>(exportTimeline->measures.size()) - 1);
    const auto& firstSpan = exportTimeline->measures[static_cast<size_t>(startM)];

    exportPlayheadQuarter.store(firstSpan.startQuarter, std::memory_order_relaxed);
    exportBpm.store(std::clamp(firstSpan.tempo, 20.0, 350.0), std::memory_order_relaxed);
    exportTimeSigNum.store(firstSpan.timeSigNum, std::memory_order_relaxed);
    exportTimeSigDen.store(firstSpan.timeSigDen, std::memory_order_relaxed);
    exportTimeSamples.store(0, std::memory_order_relaxed);
    exportIsPlaying.store(true, std::memory_order_relaxed);
    exportSessionActive.store(true, std::memory_order_release);
    return true;
}

WavExportResult AudioEngine::runWavExportWorker(
    const WavExportOptions& opts,
    const std::function<void(double progress, const juce::String& phase)>& onProgress,
    const std::atomic<bool>& cancelFlag) {

    WavExportResult res;
    if (!exportSessionActive.load(std::memory_order_acquire) || !exportTimeline || !graph) {
        res.errorMessage = "WAV disa aktarma oturumu baslatilamadi.";
        return res;
    }

    const auto& tl = *exportTimeline;
    const int numMeasures = static_cast<int>(tl.measures.size());
    int startM = 0;
    int endM = numMeasures - 1;
    if (opts.useMeasureRange) {
        startM = std::clamp(opts.startMeasure, 0, numMeasures - 1);
        endM = std::clamp(opts.endMeasure, startM, numMeasures - 1);
    }

    const double startQ = tl.measures[static_cast<size_t>(startM)].startQuarter;
    const double endQ = tl.measures[static_cast<size_t>(endM)].startQuarter +
                        tl.measures[static_cast<size_t>(endM)].lengthQuarters;

    double estimatedSongSec = 0.0;
    for (int m = startM; m <= endM; ++m) {
        const auto& sp = tl.measures[static_cast<size_t>(m)];
        double bpm = std::clamp(sp.tempo, 20.0, 350.0);
        estimatedSongSec += sp.lengthQuarters * (60.0 / bpm);
    }
    const double tailSec = std::clamp(opts.tailSeconds, 0.0, 15.0);
    const double totalEstimatedSec = std::max(0.25, estimatedSongSec + tailSec);

    const int bitDepth = (opts.bitDepth == 16 || opts.bitDepth == 24 || opts.bitDepth == 32) ? opts.bitDepth : 24;
    const int writerBitDepth = opts.normalizePeak ? 32 : bitDepth;

    juce::File tempFile = opts.outputFile.getParentDirectory().getChildFile(
        ".tabio_wav_tmp_" + juce::Uuid().toString() + ".wav");
    if (tempFile.existsAsFile())
        tempFile.deleteFile();

    juce::StringPairArray meta;
    if (exportSongTitle.isNotEmpty())
        meta.set(juce::WavAudioFormat::riffInfoTitle, exportSongTitle);
    if (exportSongArtist.isNotEmpty())
        meta.set(juce::WavAudioFormat::riffInfoArtist, exportSongArtist);
    meta.set(juce::WavAudioFormat::riffInfoSoftware, "tab.io");

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatWriter> writer;
    {
        auto outStream = std::make_unique<juce::FileOutputStream>(tempFile);
        if (!outStream->openedOk()) {
            res.errorMessage = "Gecici WAV dosyasi yazilamadi: " + tempFile.getFullPathName();
            return res;
        }
        writer.reset(wavFormat.createWriterFor(outStream.get(), exportSampleRate, 2, writerBitDepth, meta, 0));
        if (!writer) {
            res.errorMessage = "WAV kodlayici baslatilamadi.";
            tempFile.deleteFile();
            return res;
        }
        outStream.release(); // Owned by writer now
    }

    const int blockSz = exportBlockSize;
    juce::AudioBuffer<float> audioBuf(2, blockSz);
    juce::MidiBuffer emptyMidi;
    std::vector<juce::MidiBuffer> trackMidis(trackChains.size());

    // Flush residual reverb/delay/voices across 4 silent pre-roll blocks
    for (int pre = 0; pre < 4; ++pre) {
        audioBuf.clear();
        for (size_t t = 0; t < trackChains.size(); ++t) {
            trackMidis[t].clear();
            if (pre == 0) {
                for (int ch = 1; ch <= 16; ++ch) {
                    trackMidis[t].addEvent(juce::MidiMessage::controllerEvent(ch, 64, 0), 0);
                    trackMidis[t].addEvent(juce::MidiMessage::allNotesOff(ch), 0);
                    trackMidis[t].addEvent(juce::MidiMessage::pitchWheel(ch, 8192), 0);
                }
            }
            if (trackChains[t].midiInjector)
                trackChains[t].midiInjector->setBlockMidi(trackMidis[t]);
        }
        emptyMidi.clear();
        graph->processBlock(audioBuf, emptyMidi);
    }

    double curQ = startQ;
    bool finishedSong = false;
    int64_t tailSamplesRemaining = static_cast<int64_t>(std::llround(tailSec * exportSampleRate));
    int64_t writtenSamples = 0;
    const int64_t maxSafetySamples = static_cast<int64_t>(std::ceil((totalEstimatedSec * 2.5 + 30.0) * exportSampleRate));

    double metroPhase = 0.0;
    double metroEnv = 0.0;
    double metroFreq = 1200.0;
    int lastMetroKey = -1;

    float maxAbsPeak = 0.0f;
    const double renderProgressShare = opts.normalizePeak ? 0.88 : 0.99;
    int blocksSinceProgress = 0;

    auto sendAllNotesOffToAll = [&](int sampleOffset) {
        for (size_t t = 0; t < trackMidis.size() && t < tl.trackMidiChannels.size(); ++t) {
            for (int c = 1; c <= 16; ++c) {
                trackMidis[t].addEvent(juce::MidiMessage::controllerEvent(c, 64, 0), sampleOffset);
                trackMidis[t].addEvent(juce::MidiMessage::allNotesOff(c), sampleOffset);
                trackMidis[t].addEvent(juce::MidiMessage::pitchWheel(c, 8192), sampleOffset);
            }
        }
    };

    const auto blockWallDur = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(static_cast<double>(blockSz) / exportSampleRate));
    auto nextRealTimeDeadline = std::chrono::steady_clock::now();

    while ((!finishedSong || tailSamplesRemaining > 0) && writtenSamples < maxSafetySamples) {
        if (cancelFlag.load(std::memory_order_relaxed)) {
            res.cancelled = true;
            writer.reset();
            tempFile.deleteFile();
            return res;
        }

        const int numSamples = finishedSong
            ? static_cast<int>(std::min<int64_t>(blockSz, tailSamplesRemaining))
            : blockSz;

        audioBuf.clear();
        for (auto& mb : trackMidis)
            mb.clear();

        if (!finishedSong) {
            int mIdx = startM;
            for (int i = startM; i <= endM; ++i) {
                if (curQ >= tl.measures[static_cast<size_t>(i)].startQuarter - 1e-6)
                    mIdx = i;
                else
                    break;
            }

            const auto& mSpan = tl.measures[static_cast<size_t>(mIdx)];
            double bpm = std::clamp(mSpan.tempo, 20.0, 350.0);
            exportBpm.store(bpm, std::memory_order_relaxed);
            exportTimeSigNum.store(mSpan.timeSigNum, std::memory_order_relaxed);
            exportTimeSigDen.store(mSpan.timeSigDen, std::memory_order_relaxed);
            exportPlayheadQuarter.store(curQ, std::memory_order_relaxed);
            exportTimeSamples.store(writtenSamples, std::memory_order_relaxed);
            exportIsPlaying.store(true, std::memory_order_relaxed);

            double quartersPerSample = (bpm / 60.0) / exportSampleRate;
            double blockQuarters = quartersPerSample * numSamples;
            double qEnd = curQ + blockQuarters;

            auto collectRange = [&](double rStart, double rEnd, bool inclusiveEnd) {
                size_t trackCount = std::min(tl.trackEvents.size(), trackMidis.size());
                for (size_t t = 0; t < trackCount; ++t) {
                    const auto& evs = tl.trackEvents[t];
                    auto it = std::lower_bound(evs.begin(), evs.end(), rStart,
                        [](const TimedMidiEvent& e, double val) { return e.quarterPos < val; });
                    for (; it != evs.end(); ++it) {
                        if (inclusiveEnd ? (it->quarterPos > rEnd + 1e-6) : (it->quarterPos >= rEnd))
                            break;
                        int smp = static_cast<int>(std::round((it->quarterPos - rStart) / quartersPerSample));
                        smp = std::clamp(smp, 0, numSamples - 1);
                        trackMidis[t].addEvent(it->message, smp);
                    }
                }
            };

            if (qEnd < endQ) {
                collectRange(curQ, qEnd, false);
                curQ = qEnd;
            } else {
                collectRange(curQ, endQ, true);
                int splitSample = std::clamp(static_cast<int>(std::round((endQ - curQ) / quartersPerSample)), 0, numSamples - 1);
                sendAllNotesOffToAll(splitSample);
                curQ = endQ;
                finishedSong = true;
            }

            if (opts.includeMetronome) {
                double relQ = curQ - mSpan.startQuarter;
                double beatUnit = 4.0 / static_cast<double>(std::max(1, mSpan.timeSigDen));
                int beatInBar = static_cast<int>(std::floor(relQ / beatUnit));
                int globalBeatKey = mIdx * 100 + beatInBar;
                if (globalBeatKey != lastMetroKey && beatInBar >= 0) {
                    lastMetroKey = globalBeatKey;
                    metroEnv = 0.28;
                    metroFreq = (beatInBar == 0) ? 1480.0 : 960.0;
                    metroPhase = 0.0;
                }
            }
        } else {
            exportTimeSamples.store(writtenSamples, std::memory_order_relaxed);
            exportIsPlaying.store(true, std::memory_order_relaxed);
            tailSamplesRemaining -= numSamples;
        }

        for (size_t t = 0; t < trackChains.size(); ++t) {
            if (trackChains[t].midiInjector)
                trackChains[t].midiInjector->setBlockMidi(trackMidis[t]);
        }

        emptyMidi.clear();
        graph->processBlock(audioBuf, emptyMidi);

        if (opts.includeMetronome && metroEnv > 0.0005) {
            double phaseInc = juce::MathConstants<double>::twoPi * metroFreq / exportSampleRate;
            double decay = std::exp(-1.0 / (0.018 * exportSampleRate));
            auto* outL = audioBuf.getWritePointer(0);
            auto* outR = audioBuf.getWritePointer(1);
            for (int s = 0; s < numSamples; ++s) {
                float sample = static_cast<float>(std::sin(metroPhase) * metroEnv);
                outL[s] += sample;
                outR[s] += sample;
                metroPhase += phaseInc;
                metroEnv *= decay;
            }
        }

        for (int ch = 0; ch < 2; ++ch) {
            float* ptr = audioBuf.getWritePointer(ch);
            for (int s = 0; s < numSamples; ++s) {
                float v = ptr[s];
                if (!std::isfinite(v)) v = 0.0f;
                if (!opts.normalizePeak)
                    v = std::tanh(v);
                ptr[s] = v;
                maxAbsPeak = std::max(maxAbsPeak, std::abs(v));
            }
        }

        if (!writer->writeFromAudioSampleBuffer(audioBuf, 0, numSamples)) {
            res.errorMessage = "WAV verisi diske yazilirken hata olustu.";
            writer.reset();
            tempFile.deleteFile();
            return res;
        }

        writtenSamples += numSamples;

        if (++blocksSinceProgress >= 12) {
            blocksSinceProgress = 0;
            if (onProgress) {
                double elapsedSec = static_cast<double>(writtenSamples) / exportSampleRate;
                double frac = std::clamp(elapsedSec / totalEstimatedSec, 0.0, 1.0);
                juce::String phase = finishedSong
                    ? "Reverb / kuyruk (tail) kaydediliyor..."
                    : ("VST sesleri isleniyor... (" + juce::String(elapsedSec, 1) + " / " + juce::String(totalEstimatedSec, 1) + " sn)");
                onProgress(frac * renderProgressShare, phase);
            }
        }

        if (opts.realtimePacing) {
            nextRealTimeDeadline += blockWallDur;
            auto now = std::chrono::steady_clock::now();
            if (nextRealTimeDeadline > now)
                std::this_thread::sleep_until(nextRealTimeDeadline);
            else
                nextRealTimeDeadline = now;
        }
    }

    // Flush WAV headers cleanly before moving or normalizing
    writer.reset();

    if (opts.normalizePeak) {
        if (onProgress)
            onProgress(0.90, "Ses seviyesi normalize ediliyor (-0.5 dB)...");

        std::unique_ptr<juce::AudioFormatReader> reader(wavFormat.createReaderFor(tempFile.createInputStream().release(), true));
        if (!reader) {
            res.errorMessage = "Normalize asamasinda gecici WAV okunamadi.";
            tempFile.deleteFile();
            return res;
        }

        juce::File finalTemp = opts.outputFile.getParentDirectory().getChildFile(
            ".tabio_wav_norm_" + juce::Uuid().toString() + ".wav");
        auto finalStream = std::make_unique<juce::FileOutputStream>(finalTemp);
        if (!finalStream->openedOk()) {
            res.errorMessage = "Hedef WAV dosyasi acilamadi.";
            reader.reset();
            tempFile.deleteFile();
            return res;
        }

        std::unique_ptr<juce::AudioFormatWriter> finalWriter(
            wavFormat.createWriterFor(finalStream.get(), exportSampleRate, 2, bitDepth, meta, 0));
        if (!finalWriter) {
            res.errorMessage = "Normalize WAV yazicisi baslatilamadi.";
            reader.reset();
            tempFile.deleteFile();
            finalTemp.deleteFile();
            return res;
        }
        finalStream.release();

        // Normalize target: -0.5 dBFS (~0.94406), cap boost at +24 dB (16x) so silence stays silent
        const float targetLinear = 0.94406088f;
        const float gain = (maxAbsPeak > 1e-5f) ? std::min(16.0f, targetLinear / maxAbsPeak) : 1.0f;
        float finalPeak = 0.0f;

        constexpr int chunk = 4096;
        juce::AudioBuffer<float> copyBuf(2, chunk);
        int64_t pos = 0;
        const int64_t totalLen = reader->lengthInSamples;

        while (pos < totalLen) {
            if (cancelFlag.load(std::memory_order_relaxed)) {
                res.cancelled = true;
                finalWriter.reset();
                reader.reset();
                tempFile.deleteFile();
                finalTemp.deleteFile();
                return res;
            }

            int toRead = static_cast<int>(std::min<int64_t>(chunk, totalLen - pos));
            reader->read(&copyBuf, 0, toRead, pos, true, true);
            for (int ch = 0; ch < 2; ++ch) {
                float* p = copyBuf.getWritePointer(ch);
                for (int s = 0; s < toRead; ++s) {
                    float v = std::clamp(p[s] * gain, -1.0f, 1.0f);
                    p[s] = v;
                    finalPeak = std::max(finalPeak, std::abs(v));
                }
            }
            if (!finalWriter->writeFromAudioSampleBuffer(copyBuf, 0, toRead)) {
                res.errorMessage = "Normalize edilmis WAV yazilamadi.";
                finalWriter.reset();
                reader.reset();
                tempFile.deleteFile();
                finalTemp.deleteFile();
                return res;
            }
            pos += toRead;
            if (onProgress && totalLen > 0)
                onProgress(0.90 + 0.09 * (static_cast<double>(pos) / static_cast<double>(totalLen)),
                           "Ses seviyesi normalize ediliyor (-0.5 dB)...");
        }

        finalWriter.reset();
        reader.reset();
        tempFile.deleteFile();
        maxAbsPeak = finalPeak;

        if (!finalTemp.moveFileTo(opts.outputFile)) {
            res.errorMessage = "WAV dosyasi hedef konuma kaydedilemedi (dosya baska bir programda acik olabilir): " +
                               opts.outputFile.getFullPathName();
            finalTemp.deleteFile();
            return res;
        }
    } else {
        if (!tempFile.moveFileTo(opts.outputFile)) {
            res.errorMessage = "WAV dosyasi hedef konuma kaydedilemedi (dosya baska bir programda acik olabilir): " +
                               opts.outputFile.getFullPathName();
            tempFile.deleteFile();
            return res;
        }
    }

    if (onProgress)
        onProgress(1.0, "Tamamlandi!");

    res.success = true;
    res.totalSamplesWritten = writtenSamples;
    res.renderedSeconds = static_cast<double>(writtenSamples) / exportSampleRate;
    res.peakLevelDb = (maxAbsPeak > 1e-6f) ? (20.0f * std::log10(maxAbsPeak)) : -100.0f;
    return res;
}

void AudioEngine::endWavExportSession() {
    if (!exportSessionActive.load(std::memory_order_acquire))
        return;

    exportIsPlaying.store(false, std::memory_order_relaxed);
    if (graph) {
        graph->releaseResources();
        graph->setNonRealtime(false);
        for (auto& chain : trackChains) {
            if (chain.instrumentNode && chain.instrumentNode->getProcessor())
                chain.instrumentNode->getProcessor()->setNonRealtime(false);
            for (auto& fx : chain.fxNodes) {
                if (fx && fx->getProcessor())
                    fx->getProcessor()->setNonRealtime(false);
            }
        }
    }
    exportTimeline.reset();
    exportSessionActive.store(false, std::memory_order_release);

    // Re-attach live hardware audio callback (calls audioDeviceAboutToStart -> restores live sample rate & block size)
    deviceManager.addAudioCallback(this);
    panicAllNotesOff();
}

} // namespace notate
