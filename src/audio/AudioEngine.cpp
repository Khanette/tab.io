#include "AudioEngine.h"
#include "BuiltInFx.h"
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

// Emits standard MIDI RPN 0,0 (Pitch Bend Sensitivity) so RPN-aware VSTs & MPE synths lock to exact bend range
template <typename EmitFn>
static void emitPitchBendRangeRpn(EmitFn&& emit, int ch, int bendRangeSemitones) {
    int c = std::clamp(ch, 1, 16);
    int r = std::clamp(bendRangeSemitones, 1, 48);
    emit(juce::MidiMessage::controllerEvent(c, 101, 0));   // RPN MSB = 0
    emit(juce::MidiMessage::controllerEvent(c, 100, 0));   // RPN LSB = 0 (Pitch Bend Range)
    emit(juce::MidiMessage::controllerEvent(c, 6, r));     // Data Entry MSB = semitones
    emit(juce::MidiMessage::controllerEvent(c, 38, 0));    // Data Entry LSB = 0 cents
    emit(juce::MidiMessage::controllerEvent(c, 101, 127)); // RPN Null MSB
    emit(juce::MidiMessage::controllerEvent(c, 100, 127)); // RPN Null LSB
}

// Emits MPE Configuration Message (MCM: RPN 0,6 on Master Ch 1) for Lower Zone (Member Ch 2..16)
template <typename EmitFn>
static void emitMpeLowerZoneInit(EmitFn&& emit, int memberCount, int memberBendRange) {
    int nMembers = std::clamp(memberCount, 1, 15);
    // MCM on Master Channel 1: RPN 0,6 with MSB = number of member channels
    emit(juce::MidiMessage::controllerEvent(1, 101, 0));
    emit(juce::MidiMessage::controllerEvent(1, 100, 6));
    emit(juce::MidiMessage::controllerEvent(1, 6, nMembers));
    emit(juce::MidiMessage::controllerEvent(1, 38, 0));
    emit(juce::MidiMessage::controllerEvent(1, 101, 127));
    emit(juce::MidiMessage::controllerEvent(1, 100, 127));
    // Master Ch 1 bend range = 2 semitones; Member Channels 2..16 = configured bend range
    emitPitchBendRangeRpn(emit, 1, 2);
    for (int mc = 2; mc <= 1 + nMembers; ++mc)
        emitPitchBendRangeRpn(emit, mc, memberBendRange);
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
    {
        const juce::SpinLock::ScopedLockType asl(auditionLock);
        pendingAudition.clear();
    }

    auto destroyChain = [&](TrackChain& chain) {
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
    };

    auto createChain = [&](const juce::String& id) {
        TrackChain chain;
        chain.trackId = id;
        auto midiProc = std::make_unique<TrackMidiInjectorProcessor>();
        chain.midiInjector = midiProc.get();
        chain.midiInjectorNode = graph->addNode(std::move(midiProc));

        auto mixProc = std::make_unique<TrackMixerStripProcessor>();
        chain.mixer = mixProc.get();
        chain.mixerNode = graph->addNode(std::move(mixProc));

        rebuildTrackConnections(chain);
        return chain;
    };

    // Match existing live chains by Track::id first so reorder / undo / duplicate / delete preserve VSTs!
    std::vector<bool> usedOld(trackChains.size(), false);
    std::vector<TrackChain> nextChains;
    nextChains.reserve(song.tracks.size());

    // First pass: exact Track::id matches
    std::vector<int> matchedOldIdx(song.tracks.size(), -1);
    for (size_t i = 0; i < song.tracks.size(); ++i) {
        const auto& tid = song.tracks[i].id;
        if (tid.isEmpty()) continue;
        for (size_t j = 0; j < trackChains.size(); ++j) {
            if (!usedOld[j] && trackChains[j].trackId == tid) {
                matchedOldIdx[i] = static_cast<int>(j);
                usedOld[j] = true;
                break;
            }
        }
    }

    // Second pass: if an existing chain had no trackId yet (fresh boot), match by index
    for (size_t i = 0; i < song.tracks.size(); ++i) {
        if (matchedOldIdx[i] >= 0) continue;
        if (i < trackChains.size() && !usedOld[i] && trackChains[i].trackId.isEmpty()) {
            matchedOldIdx[i] = static_cast<int>(i);
            usedOld[i] = true;
        }
    }

    for (size_t i = 0; i < song.tracks.size(); ++i) {
        if (matchedOldIdx[i] >= 0) {
            auto ch = std::move(trackChains[static_cast<size_t>(matchedOldIdx[i])]);
            ch.trackId = song.tracks[i].id;
            nextChains.push_back(std::move(ch));
        } else {
            nextChains.push_back(createChain(song.tracks[i].id));
        }
    }

    for (size_t j = 0; j < trackChains.size(); ++j) {
        if (!usedOld[j])
            destroyChain(trackChains[j]);
    }

    trackChains = std::move(nextChains);
    perTrackMidiBuffers.resize(trackChains.size());
    updateMixerParams(song);
    updateTimeline(song);
}

void AudioEngine::removeTrackChain(int trackIndex) {
    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    {
        const juce::SpinLock::ScopedLockType asl(auditionLock);
        pendingAudition.clear();
    }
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
    pendingAllNotesOff.store(true, std::memory_order_relaxed);
}

void AudioEngine::moveTrackChain(int fromIndex, int toIndex) {
    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    {
        const juce::SpinLock::ScopedLockType asl(auditionLock);
        pendingAudition.clear();
    }
    int n = static_cast<int>(trackChains.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex >= n || fromIndex == toIndex)
        return;
    auto moved = std::move(trackChains[static_cast<size_t>(fromIndex)]);
    trackChains.erase(trackChains.begin() + fromIndex);
    trackChains.insert(trackChains.begin() + toIndex, std::move(moved));
    pendingAllNotesOff.store(true, std::memory_order_relaxed);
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
            double maxLen = std::max(refM.getCapacityInQuarters(), refM.getUsedQuarters());
            for (const auto& tr : song.tracks) {
                if (m < static_cast<int>(tr.measures.size()))
                    maxLen = std::max(maxLen, tr.measures[static_cast<size_t>(m)].getUsedQuarters());
            }
            span.lengthQuarters = std::max(0.5, maxLen);
        } else {
            span.lengthQuarters = 4.0;
        }
        span.perTrackBeatSpans.resize(song.tracks.size());
        tl->measures.push_back(std::move(span));
        runningQ += tl->measures.back().lengthQuarters;
    }
    tl->totalQuarters = std::max(4.0, runningQ);

    // Compile each track's notes & guitar techniques into sample-accurate MIDI events
    for (size_t tIdx = 0; tIdx < song.tracks.size(); ++tIdx) {
        const auto& track = song.tracks[tIdx];
        int baseCh = std::clamp(track.midiChannel, 1, 16);
        tl->trackMidiChannels[tIdx] = baseCh;
        auto& events = tl->trackEvents[tIdx];
        const auto& art = track.articulation;

        std::array<int, 16> lastKeyswitchSent;
        lastKeyswitchSent.fill(-999);
        std::array<double, 16> mpeChFreeAtQ;
        mpeChFreeAtQ.fill(-10.0);

        // Emit MPE Lower Zone Configuration (MCM) & Pitch Bend Sensitivity (RPN 0,0) at timeline start
        if (!track.isPercussion) {
            if (art.mpeMode) {
                emitMpeLowerZoneInit([&](const juce::MidiMessage& msg) {
                    events.push_back({ 0.0, msg, -10 });
                }, 15, art.pitchBendRangeSemitones);
            } else if (art.sendPitchBendRangeRpn) {
                if (art.midiGuitarModePerString) {
                    int nStr = std::clamp(track.getStringCount(), 1, 16);
                    for (int sCh = 1; sCh <= nStr; ++sCh) {
                        emitPitchBendRangeRpn([&](const juce::MidiMessage& msg) {
                            events.push_back({ 0.0, msg, -9 });
                        }, sCh, art.pitchBendRangeSemitones);
                    }
                } else {
                    emitPitchBendRangeRpn([&](const juce::MidiMessage& msg) {
                        events.push_back({ 0.0, msg, -9 });
                    }, baseCh, art.pitchBendRangeSemitones);
                }
            }
        }

        for (int mIdx = 0; mIdx < numMeasures && mIdx < static_cast<int>(track.measures.size()); ++mIdx) {
            const auto& meas = track.measures[static_cast<size_t>(mIdx)];
            double mStart = tl->measures[static_cast<size_t>(mIdx)].startQuarter;
            double beatQ = mStart;

            if (tIdx == 0)
                tl->measures[static_cast<size_t>(mIdx)].beatStarts.clear();
            auto& trackSpans = tl->measures[static_cast<size_t>(mIdx)].perTrackBeatSpans[tIdx];
            trackSpans.clear();
            trackSpans.reserve(meas.beats.size());

            for (size_t bIdx = 0; bIdx < meas.beats.size(); ++bIdx) {
                const auto& beat = meas.beats[bIdx];
                double beatLenQ = beat.getQuarterLength();
                if (tIdx == 0)
                    tl->measures[static_cast<size_t>(mIdx)].beatStarts.push_back(beatQ);
                trackSpans.push_back({ beatQ, beatQ + beatLenQ });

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

                        double strumOffset = (noteCount > 1 && !track.isPercussion) ? (nOrder * perStringStepQ) : 0.0;
                        double measBpm = std::clamp(song.getMeasureTempo(mIdx), 20.0, 360.0);
                        double humanTimingQ = static_cast<double>(note.humanizeTimingMs) * (measBpm / 60000.0);
                        double swingShiftQ = static_cast<double>(note.swingShiftQuarters);
                        double noteStartQ = std::clamp(beatQ + strumOffset + humanTimingQ + swingShiftQ, 0.0, std::max(0.0, tl->totalQuarters - 0.02));

                        // Channel routing:
                        // 1) Full MPE Mode: dynamically allocate isolated Member Channel 2..16 per active note
                        // 2) Per-String MIDI Guitar Mode: Ch 1..6 (Kontakt Omni / Orange Tree Evolution)
                        // 3) Standard Mode: track's base MIDI channel
                        int ch = baseCh;
                        if (!track.isPercussion) {
                            if (art.mpeMode) {
                                int chosenCh = 2;
                                double earliestFree = 1e18;
                                for (int mc = 2; mc <= 16; ++mc) {
                                    double freeAt = mpeChFreeAtQ[static_cast<size_t>(mc - 1)];
                                    if (freeAt <= noteStartQ - 0.15) {
                                        chosenCh = mc;
                                        break;
                                    }
                                    if (freeAt < earliestFree) {
                                        earliestFree = freeAt;
                                        chosenCh = mc;
                                    }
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
                                   && !art.useVelocityArticulationRanges && art.pinchHarmonicKeyswitch < 0) {
                            midiNote = std::min(127, midiNote + 12);
                        }

                        const Note* prevSameStr = (prevBeat && !prevBeat->isRest) ? prevBeat->findNoteOnString(note.stringIndex) : nullptr;

                        bool isHopoTarget = prevSameStr && prevSameStr->isHammerOnPullOff;
                        bool isSlideTarget = prevSameStr && (prevSameStr->slideType == SlideType::LegatoSlide || prevSameStr->slideType == SlideType::ShiftSlide);

                        // Velocity computation (respects Orange Tree Evolution velocity articulation ranges!)
                        int vel = art.computeMidiVelocity(note, isHopoTarget, track.isPercussion);
                        // Apply optional Swing groove velocity accent without crossing out of the active velocity articulation band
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
                        if (std::abs(note.swingGateScale - 1.0f) > 0.005f)
                            gate = std::clamp(gate * static_cast<double>(note.swingGateScale), 0.12, 1.85);

                        // Accumulate tied notes on the same string across beat AND measure boundaries
                        struct TiedBendSegment {
                            const Note* segNote = nullptr;
                            double startQ = 0.0;
                            double lenQ = 0.0;
                        };
                        std::vector<TiedBendSegment> tieSegments;
                        tieSegments.push_back({ &note, beatQ, beatLenQ });

                        double totalLenQ = beatLenQ;
                        double tailBeatLenQ = beatLenQ;
                        const Note* tailNote = &note;
                        int tailM = mIdx;
                        size_t tailB = bIdx;
                        bool anyVibratoInChain = note.isVibrato;
                        bool anyBendInChain = note.hasBend();

                        {
                            int cm = mIdx;
                            size_t cb = bIdx + 1;
                            double segCursorQ = beatQ + beatLenQ;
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
                                    tieSegments.push_back({ tiedNext, segCursorQ, cLen });
                                    segCursorQ += cLen;
                                    totalLenQ += cLen;
                                    tailBeatLenQ = cLen;
                                    tailNote = tiedNext;
                                    tailM = cm;
                                    tailB = cb;
                                    if (tiedNext->isVibrato) anyVibratoInChain = true;
                                    if (tiedNext->hasBend()) anyBendInChain = true;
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

                        double swingAnchorQ = beatQ + swingShiftQ;
                        double targetEndQ = swingAnchorQ + totalLenQ * gate;
                        if (!note.isDead && !note.isPalmMute && !note.isStaccato && !note.isLetRing && totalLenQ > beatLenQ) {
                            // Keep multi-beat / cross-measure ties sustaining cleanly right up to the end of the tie chain
                            targetEndQ = beatQ + std::max(totalLenQ * gate, totalLenQ - 0.06);
                        }
                        double noteEndQ = std::min(tl->totalQuarters, std::max(noteStartQ + 0.05, targetEndQ));
                        double noteDurQ = std::max(0.05, noteEndQ - noteStartQ);

                        // Guaranteed Legato Overlap for HO/PO & Legato Slide (works seamlessly across barlines, tie chains & swung notes!)
                        bool needsLegatoOverlap = !track.isPercussion && hasNextTargetOnString && (
                            (effectiveHopoOut && art.useNativeLegatoHopo) ||
                            ((effectiveSlideOut == SlideType::LegatoSlide || effectiveSlideOut == SlideType::ShiftSlide) && art.useNativeLegatoSlide));
                        if (needsLegatoOverlap) {
                            double nextSwingQ = afterChainNextSameStr ? static_cast<double>(afterChainNextSameStr->swingShiftQuarters) : 0.0;
                            noteEndQ = std::min(tl->totalQuarters, beatQ + totalLenQ + nextSwingQ + 0.06);
                            noteDurQ = std::max(0.05, noteEndQ - noteStartQ);
                        }

                        // Keyswitch emission: Non-Latching (held across NoteOn — Evolution) vs Latching (Shreddage 3.5 / Ample Sound)
                        // Tempo-independent ~10 ms lead so Kontakt KSP / TACT & Ample Sound ALWAYS process KS before NoteOn,
                        // even at Measure 1 Beat 1, high BPMs (200+), or on any measure boundary when seeking/looping!
                        if (!track.isPercussion && desiredKs >= 0 && desiredKs <= 127) {
                            const size_t chSlot = static_cast<size_t>(std::clamp(ch - 1, 0, 15));
                            const double ksLeadQ   = std::clamp(0.010 * (measBpm / 60.0), 0.016, 0.060); // ~10 ms before NoteOn
                            const double barMinGapQ = std::clamp(0.008 * (measBpm / 60.0), 0.010, 0.040); // ~8 ms at barline
                            bool forceBarlineRefresh = (!art.nonLatchingKeyswitches && bIdx == 0 && nOrder == 0);
                            bool shouldEmitKs = art.nonLatchingKeyswitches
                                || forceBarlineRefresh
                                || (desiredKs != lastKeyswitchSent[chSlot]);

                            if (shouldEmitKs) {
                                double ksFloorQ = (bIdx == 0) ? mStart : 0.0;
                                double ksOnQ = noteStartQ - ksLeadQ;
                                if (ksOnQ < ksFloorQ) {
                                    ksOnQ = ksFloorQ;
                                    if (noteStartQ < ksOnQ + barMinGapQ) {
                                        noteStartQ = std::min(tl->totalQuarters - 0.01, ksOnQ + barMinGapQ);
                                        noteEndQ = std::min(tl->totalQuarters, std::max(noteStartQ + 0.04, noteEndQ));
                                        noteDurQ = std::max(0.04, noteEndQ - noteStartQ);
                                    }
                                }

                                if (art.nonLatchingKeyswitches) {
                                    double ksOffQ = std::min(tl->totalQuarters, noteStartQ + std::min(noteDurQ * 0.65, 0.14));
                                    events.push_back({ ksOnQ, juce::MidiMessage::noteOn(ch, desiredKs, static_cast<juce::uint8>(100)), 0 });
                                    events.push_back({ ksOffQ, juce::MidiMessage::noteOff(ch, desiredKs), 4 });
                                } else {
                                    // Crisp latching pulse held cleanly past NoteOn, released before any next note's KS
                                    double ksHoldAfterQ = std::clamp(0.008 * (measBpm / 60.0), 0.010, 0.030);
                                    double ksOffQ = std::min(tl->totalQuarters, noteStartQ + std::min(noteDurQ * 0.45, ksHoldAfterQ));
                                    events.push_back({ ksOnQ, juce::MidiMessage::noteOn(ch, desiredKs, static_cast<juce::uint8>(100)), 0 });
                                    events.push_back({ ksOffQ, juce::MidiMessage::noteOff(ch, desiredKs), 3 });
                                    lastKeyswitchSent[chSlot] = desiredKs;
                                }
                            } else if (!art.nonLatchingKeyswitches && bIdx == 0 && noteStartQ < mStart + barMinGapQ) {
                                // Keep subsequent chord tones in Measure Beat 1 aligned after the barline keyswitch
                                noteStartQ = std::min(tl->totalQuarters - 0.01, mStart + barMinGapQ);
                                noteEndQ = std::min(tl->totalQuarters, std::max(noteStartQ + 0.04, noteEndQ));
                                noteDurQ = std::max(0.04, noteEndQ - noteStartQ);
                            }
                        }

                        // Sustain Pedal CC#64 for Let Ring
                        if (!track.isPercussion && note.isLetRing && art.useSustainPedalForLetRing) {
                            events.push_back({ noteStartQ, juce::MidiMessage::controllerEvent(ch, 64, 127), 1 });
                            events.push_back({ noteEndQ, juce::MidiMessage::controllerEvent(ch, 64, 0), 4 });
                        }

                        if (!track.isPercussion && art.mpeMode) {
                            // Reserve MPE member channel through noteOff + natural release margin
                            mpeChFreeAtQ[static_cast<size_t>(std::clamp(ch - 1, 0, 15))] = noteEndQ + 0.18;
                        }

                        // Evaluate initial pitch bend state before NoteOn (clean 8192 for unbent notes, or exact pre-bend value!)
                        float initialBendSemi = 0.0f;
                        if (!track.isPercussion && anyBendInChain && note.hasBend()) {
                            auto pts = note.getEffectiveBendPoints();
                            if (!pts.empty())
                                initialBendSemi = pts.front().semitones;
                        }

                        if (!track.isPercussion && !isSlideTarget) {
                            int initPb = semitonesToPitchWheel(initialBendSemi, art.pitchBendRangeSemitones);
                            double prePbQ = (initialBendSemi > 0.02f) ? std::max(0.0, noteStartQ - 0.004) : noteStartQ;
                            events.push_back({ prePbQ, juce::MidiMessage::pitchWheel(ch, initPb), 1 });
                            if (art.mpeMode) {
                                // Initialize MPE per-note Timbre (CC#74) & Channel Pressure cleanly before NoteOn
                                events.push_back({ prePbQ, juce::MidiMessage::controllerEvent(ch, 74, 64), 1 });
                                events.push_back({ prePbQ, juce::MidiMessage::channelPressureChange(ch, 0), 1 });
                            }
                        }

                        // Note On
                        events.push_back({ noteStartQ, juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), 2 });

                        // High-Resolution Smooth Pitch Bend Curve (supports custom GP8 points, S-curve feel, peak vibrato, tied holds & MPE!)
                        if (!track.isPercussion && anyBendInChain) {
                            double noteDurSec = noteDurQ * (60.0 / std::max(20.0, measBpm));
                            int steps = std::clamp(static_cast<int>(std::round(noteDurSec * 100.0)), 28, 240);
                            int lastSentPb = semitonesToPitchWheel(initialBendSemi, art.pitchBendRangeSemitones);
                            int lastSentTimbre = 64;
                            int lastSentPressure = 0;

                            // Pre-compute stitched bend value across the tie chain at any time tQ in [noteStartQ, noteEndQ]
                            auto evalChainBend = [&](double tQ) -> float {
                                float heldSemi = 0.0f;
                                for (size_t si = 0; si < tieSegments.size(); ++si) {
                                    const auto& seg = tieSegments[si];
                                    double sStart = (si == 0) ? noteStartQ : seg.startQ;
                                    double sEnd = (si + 1 < tieSegments.size()) ? tieSegments[si + 1].startQ : noteEndQ;
                                    double sLen = std::max(0.001, sEnd - sStart);
                                    if (tQ <= sEnd || si + 1 == tieSegments.size()) {
                                        float norm = static_cast<float>(std::clamp((tQ - sStart) / sLen, 0.0, 1.0));
                                        double elapsedSec = std::max(0.0, tQ - noteStartQ) * (60.0 / std::max(20.0, measBpm));
                                        if (seg.segNote && seg.segNote->hasBend())
                                            return seg.segNote->evaluateBendSemitonesAt(norm, elapsedSec);
                                        return heldSemi;
                                    }
                                    if (seg.segNote && seg.segNote->hasBend())
                                        heldSemi = seg.segNote->evaluateBendSemitonesAt(1.0f, 0.0);
                                }
                                return heldSemi;
                            };

                            for (int s = 1; s <= steps; ++s) {
                                double frac = static_cast<double>(s) / static_cast<double>(steps);
                                double tQ = noteStartQ + frac * (noteDurQ * 0.985);
                                float semi = evalChainBend(tQ);
                                int pb = semitonesToPitchWheel(semi, art.pitchBendRangeSemitones);
                                if (pb != lastSentPb) {
                                    events.push_back({ tQ, juce::MidiMessage::pitchWheel(ch, pb), 3 });
                                    lastSentPb = pb;
                                }
                                // In MPE mode, also subtly modulate per-note Timbre (CC#74) & Pressure with string bend tension
                                if (art.mpeMode && (s % 3 == 0 || s == steps)) {
                                    float tension = std::clamp(semi / 2.5f, 0.0f, 1.0f);
                                    int timbre = std::clamp(64 + static_cast<int>(std::round(tension * 26.0f)), 0, 127);
                                    int press  = std::clamp(static_cast<int>(std::round(tension * 54.0f)), 0, 127);
                                    if (timbre != lastSentTimbre) {
                                        events.push_back({ tQ, juce::MidiMessage::controllerEvent(ch, 74, timbre), 3 });
                                        lastSentTimbre = timbre;
                                    }
                                    if (press != lastSentPressure) {
                                        events.push_back({ tQ, juce::MidiMessage::channelPressureChange(ch, press), 3 });
                                        lastSentPressure = press;
                                    }
                                }
                            }
                            // IMPORTANT: Do NOT snap pitchWheel back to 8192 before NoteOff — let the VST's natural release tail ring in tune!
                            // The next unbent NoteOn on this channel cleanly resets pitchWheel to 8192 right before triggering.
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

        // Quantize quarterPos to integer micro-quarters for a strict weak ordering comparator
        // that is also consistent with std::lower_bound on quarterPos.
        for (auto& ev : events)
            ev.quarterPos = std::round(ev.quarterPos * 1e6) * 1e-6;
        std::stable_sort(events.begin(), events.end(), [](const TimedMidiEvent& a, const TimedMidiEvent& b) {
            const int64_t ka = std::llround(a.quarterPos * 1e6);
            const int64_t kb = std::llround(b.quarterPos * 1e6);
            if (ka != kb)
                return ka < kb;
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

bool AudioEngine::isTrackInstrumentBypassed(int trackIndex) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return false;
    return trackChains[static_cast<size_t>(trackIndex)].instrumentBypassed;
}

void AudioEngine::openTrackInstrumentEditor(int trackIndex) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    if (chain.instrumentNode) {
        bool isBuiltIn = false;
        if (auto* inst = dynamic_cast<juce::AudioPluginInstance*>(chain.instrumentNode->getProcessor()))
            isBuiltIn = BuiltInFxRegistry::isBuiltInDescription(inst->getPluginDescription());
        juce::String prefix = isBuiltIn ? "Built-in Instrument: " : "VST3 Instrument: ";
        vstManager.openPluginWindow(chain.instrumentNode->getProcessor(), prefix + chain.instrumentName);
    }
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

void AudioEngine::moveTrackFx(int trackIndex, int fromSlot, int toSlot) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;
    if (fromSlot < 0 || fromSlot >= 4 || toSlot < 0 || toSlot >= 4 || fromSlot == toSlot)
        return;

    const juce::ScopedLock sl(deviceManager.getAudioCallbackLock());
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    auto reorder = [fromSlot, toSlot](auto& arr) {
        auto moved = std::move(arr[static_cast<size_t>(fromSlot)]);
        if (fromSlot < toSlot) {
            for (int i = fromSlot; i < toSlot; ++i)
                arr[static_cast<size_t>(i)] = std::move(arr[static_cast<size_t>(i + 1)]);
        } else {
            for (int i = fromSlot; i > toSlot; --i)
                arr[static_cast<size_t>(i)] = std::move(arr[static_cast<size_t>(i - 1)]);
        }
        arr[static_cast<size_t>(toSlot)] = std::move(moved);
    };
    reorder(chain.fxNodes);
    reorder(chain.fxNames);
    reorder(chain.fxBypassed);
    rebuildTrackConnections(chain);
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

bool AudioEngine::isTrackFxBypassed(int trackIndex, int fxSlot) const {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4)
        return false;
    return trackChains[static_cast<size_t>(trackIndex)].fxBypassed[static_cast<size_t>(fxSlot)];
}

void AudioEngine::openTrackFxEditor(int trackIndex, int fxSlot) {
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()) || fxSlot < 0 || fxSlot >= 4)
        return;
    auto& chain = trackChains[static_cast<size_t>(trackIndex)];
    auto slotIdx = static_cast<size_t>(fxSlot);
    if (chain.fxNodes[slotIdx]) {
        bool isBuiltIn = false;
        if (auto* inst = dynamic_cast<juce::AudioPluginInstance*>(chain.fxNodes[slotIdx]->getProcessor()))
            isBuiltIn = BuiltInFxRegistry::isBuiltInDescription(inst->getPluginDescription());
        juce::String prefix = isBuiltIn ? "Built-in FX: " : "VST3 FX: ";
        vstManager.openPluginWindow(chain.fxNodes[slotIdx]->getProcessor(), prefix + chain.fxNames[slotIdx]);
    }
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
            bool loaded = false;
            if (t.instrumentPlugin.pluginIdentifier.isNotEmpty())
                loaded = loadTrackInstrumentById(static_cast<int>(i), t.instrumentPlugin.pluginIdentifier, t.instrumentPlugin.stateBase64, err);
            if (!loaded && t.instrumentPlugin.fileOrIdentifier.isNotEmpty()
                && t.instrumentPlugin.fileOrIdentifier != t.instrumentPlugin.pluginIdentifier)
                loaded = loadTrackInstrumentById(static_cast<int>(i), t.instrumentPlugin.fileOrIdentifier, t.instrumentPlugin.stateBase64, err);
            if (loaded)
                setTrackInstrumentBypassed(static_cast<int>(i), t.instrumentPlugin.bypassed);
            else
                removeTrackInstrument(static_cast<int>(i));
        } else {
            removeTrackInstrument(static_cast<int>(i));
        }
        for (size_t s = 0; s < std::min<size_t>(4, t.fxPlugins.size()); ++s) {
            if (!t.fxPlugins[s].isEmpty()) {
                bool loaded = false;
                if (t.fxPlugins[s].pluginIdentifier.isNotEmpty())
                    loaded = loadTrackFxById(static_cast<int>(i), static_cast<int>(s), t.fxPlugins[s].pluginIdentifier, t.fxPlugins[s].stateBase64, err);
                if (!loaded && t.fxPlugins[s].fileOrIdentifier.isNotEmpty()
                    && t.fxPlugins[s].fileOrIdentifier != t.fxPlugins[s].pluginIdentifier)
                    loaded = loadTrackFxById(static_cast<int>(i), static_cast<int>(s), t.fxPlugins[s].fileOrIdentifier, t.fxPlugins[s].stateBase64, err);
                if (loaded)
                    setTrackFxBypassed(static_cast<int>(i), static_cast<int>(s), t.fxPlugins[s].bypassed);
                else
                    removeTrackFx(static_cast<int>(i), static_cast<int>(s));
            } else {
                removeTrackFx(static_cast<int>(i), static_cast<int>(s));
            }
        }
    }
}

void AudioEngine::play() {
    if (exportSessionActive.load(std::memory_order_acquire))
        return;

    // Prime each track's active latching keyswitch when starting mid-song (e.g., Measure 3 Beat 2)
    double startQ = playheadQuarter.load(std::memory_order_relaxed);
    if (startQ > 1e-4) {
        std::shared_ptr<CompiledTimeline> tl;
        {
            const juce::SpinLock::ScopedLockType sl(timelineLock);
            tl = currentTimeline;
        }
        if (tl) {
            double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
            int64_t nowSample = totalSamplesProcessed.load(std::memory_order_relaxed);
            int64_t ksLen = static_cast<int64_t>(0.014 * sr);
            const juce::SpinLock::ScopedLockType sl(auditionLock);
            for (size_t t = 0; t < tl->trackEvents.size() && t < trackChains.size(); ++t) {
                const auto& evs = tl->trackEvents[t];
                const TimedMidiEvent* lastKs = nullptr;
                for (const auto& ev : evs) {
                    if (ev.quarterPos > startQ + 1e-6)
                        break;
                    if (ev.priority == 0 && ev.message.isNoteOn())
                        lastKs = &ev;
                }
                if (lastKs != nullptr) {
                    int ch = lastKs->message.getChannel();
                    int ksNote = lastKs->message.getNoteNumber();
                    pendingAudition.push_back({ static_cast<int>(t), juce::MidiMessage::noteOn(ch, ksNote, static_cast<juce::uint8>(100)), nowSample });
                    pendingAudition.push_back({ static_cast<int>(t), juce::MidiMessage::noteOff(ch, ksNote), nowSample + ksLen });
                }
            }
        }
    }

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

void AudioEngine::setPlayheadPosition(int measureIndex, int beatIndex, int trackIndex) {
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
    if (trackIndex >= 0 && trackIndex < static_cast<int>(mSpan.perTrackBeatSpans.size())) {
        const auto& spans = mSpan.perTrackBeatSpans[static_cast<size_t>(trackIndex)];
        if (beatIndex >= 0 && beatIndex < static_cast<int>(spans.size()))
            q = spans[static_cast<size_t>(beatIndex)].startQuarter;
    } else if (beatIndex >= 0 && beatIndex < static_cast<int>(mSpan.beatStarts.size())) {
        q = mSpan.beatStarts[static_cast<size_t>(beatIndex)];
    }

    playheadQuarter.store(q, std::memory_order_relaxed);
    currentMeasureAtomic.store(mClamped, std::memory_order_relaxed);
    currentBeatAtomic.store(std::max(0, beatIndex), std::memory_order_relaxed);
    lastMetronomeBeatIndex.store(-1, std::memory_order_relaxed);
}

void AudioEngine::getPlayheadPosition(int& measureIndex, int& beatIndex, double& currentQuarter) const {
    measureIndex = currentMeasureAtomic.load(std::memory_order_relaxed);
    beatIndex = currentBeatAtomic.load(std::memory_order_relaxed);
    currentQuarter = playheadQuarter.load(std::memory_order_relaxed);
}

void AudioEngine::getPlayheadPositionForTrack(int trackIndex, int& measureIndex, int& beatIndex, double& currentQuarter) const {
    double curQ = playheadQuarter.load(std::memory_order_relaxed);
    currentQuarter = curQ;

    std::shared_ptr<CompiledTimeline> tl;
    {
        const juce::SpinLock::ScopedLockType sl(timelineLock);
        tl = currentTimeline;
    }
    if (!tl || tl->measures.empty()) {
        measureIndex = 0;
        beatIndex = -1;
        return;
    }

    int mIdx = 0;
    for (size_t i = 0; i < tl->measures.size(); ++i) {
        if (curQ >= tl->measures[i].startQuarter - 1e-5)
            mIdx = static_cast<int>(i);
        else
            break;
    }
    measureIndex = mIdx;
    beatIndex = -1;

    const auto& mSpan = tl->measures[static_cast<size_t>(mIdx)];
    if (trackIndex >= 0 && trackIndex < static_cast<int>(mSpan.perTrackBeatSpans.size())) {
        const auto& spans = mSpan.perTrackBeatSpans[static_cast<size_t>(trackIndex)];
        for (size_t b = 0; b < spans.size(); ++b) {
            if (curQ >= spans[b].startQuarter - 1e-4 && curQ < spans[b].endQuarter - 1e-5) {
                beatIndex = static_cast<int>(b);
                break;
            }
        }
        // Handle exact boundary at the start of the first beat or end of the last beat in full measures
        if (beatIndex < 0 && !spans.empty() && curQ < spans.front().startQuarter)
            beatIndex = 0;
    } else {
        for (size_t b = 0; b < mSpan.beatStarts.size(); ++b) {
            if (curQ >= mSpan.beatStarts[b] - 1e-4)
                beatIndex = static_cast<int>(b);
        }
    }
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

    int midiNote = track.isPercussion
        ? art.resolveDrumMidiNote(note.fret)
        : std::clamp(track.getMidiNoteFor(note.stringIndex, note.fret) + art.midiOctaveOffset * 12, 0, 127);
    if (!track.isPercussion) {
        if (note.harmonicType == HarmonicType::Natural && art.harmonicKeyswitch < 0) {
            if (note.fret == 12) midiNote = std::min(127, midiNote + 12);
            else if (note.fret == 7) midiNote = std::min(127, midiNote + 19);
            else if (note.fret == 5) midiNote = std::min(127, midiNote + 24);
        } else if (note.harmonicType == HarmonicType::Pinch && art.pinchHarmonicKeyswitch < 0 && !art.useVelocityArticulationRanges) {
            midiNote = std::min(127, midiNote + 12);
        }
    }

    int vel = art.computeMidiVelocity(note, false, track.isPercussion);
    int ks = art.resolveKeyswitch(note, false, false);

    double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
    int64_t nowSample = totalSamplesProcessed.load(std::memory_order_relaxed);
    int64_t durSamples = static_cast<int64_t>(std::max(0.08, durationSec) * sr);

    const juce::SpinLock::ScopedLockType sl(auditionLock);
    int64_t ksLeadSamples = static_cast<int64_t>(0.006 * sr); // ~6 ms lead so Kontakt TACT & Ample register KS reliably
    int64_t noteOnSmp = nowSample + ((!track.isPercussion && ks >= 0 && ks <= 127) ? ksLeadSamples : 48);
    if (!track.isPercussion && ks >= 0 && ks <= 127) {
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, ks, static_cast<juce::uint8>(100)), nowSample });
        int64_t ksHold = art.nonLatchingKeyswitches
            ? std::min<int64_t>(durSamples / 2, static_cast<int64_t>(0.12 * sr))
            : static_cast<int64_t>(0.018 * sr);
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, ks), nowSample + std::max<int64_t>(ksLeadSamples + 256, ksHold) });
    }
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, 8192), nowSample });
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), noteOnSmp });
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, midiNote), noteOnSmp + durSamples });
}

void AudioEngine::auditionBendNote(int trackIndex, const Track& track, const Note& note, double durationSec) {
    if (exportSessionActive.load(std::memory_order_acquire))
        return;
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size()))
        return;
    if (!hasTrackInstrument(trackIndex))
        return;

    const auto& art = track.articulation;
    int ch = std::clamp(track.midiChannel, 1, 16);
    if (!track.isPercussion) {
        if (art.mpeMode)
            ch = std::clamp(note.stringIndex + 2, 2, 16); // Member channel in Lower Zone
        else if (art.midiGuitarModePerString)
            ch = std::clamp(note.stringIndex + 1, 1, 16);
    }

    int midiNote = track.isPercussion
        ? art.resolveDrumMidiNote(note.fret)
        : std::clamp(track.getMidiNoteFor(note.stringIndex, note.fret) + art.midiOctaveOffset * 12, 0, 127);

    int vel = art.computeMidiVelocity(note, false, track.isPercussion);
    int ks = art.resolveKeyswitch(note, false, false);

    double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
    double durSec = std::clamp(durationSec, 0.25, 4.0);
    int64_t nowSample = totalSamplesProcessed.load(std::memory_order_relaxed);
    int64_t durSamples = static_cast<int64_t>(durSec * sr);

    float initSemi = 0.0f;
    if (note.hasBend()) {
        auto pts = note.getEffectiveBendPoints();
        if (!pts.empty()) initSemi = pts.front().semitones;
    }
    int initPb = semitonesToPitchWheel(initSemi, art.pitchBendRangeSemitones);

    const juce::SpinLock::ScopedLockType sl(auditionLock);
    // Clear any stale audition messages on this track so repeated Preview clicks stay crisp
    pendingAudition.erase(std::remove_if(pendingAudition.begin(), pendingAudition.end(),
        [trackIndex](const LiveAuditionEvent& ev) { return ev.trackIndex == trackIndex; }),
        pendingAudition.end());

    // Emit MPE / RPN 0,0 setup cleanly before NoteOn
    if (!track.isPercussion) {
        if (art.mpeMode) {
            emitMpeLowerZoneInit([&](const juce::MidiMessage& msg) {
                pendingAudition.push_back({ trackIndex, msg, nowSample });
            }, 15, art.pitchBendRangeSemitones);
        } else if (art.sendPitchBendRangeRpn) {
            emitPitchBendRangeRpn([&](const juce::MidiMessage& msg) {
                pendingAudition.push_back({ trackIndex, msg, nowSample });
            }, ch, art.pitchBendRangeSemitones);
        }
    }

    if (!track.isPercussion && ks >= 0 && ks <= 127) {
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, ks, static_cast<juce::uint8>(100)), nowSample + 16 });
        int64_t ksHold = art.nonLatchingKeyswitches ? std::min<int64_t>(durSamples / 2, static_cast<int64_t>(0.12 * sr)) : 256;
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, ks), nowSample + 16 + std::max<int64_t>(256, ksHold) });
    }

    int64_t noteOnSample = nowSample + static_cast<int64_t>(0.004 * sr);
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, initPb), nowSample + 32 });
    if (!track.isPercussion && art.mpeMode) {
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::controllerEvent(ch, 74, 64), nowSample + 32 });
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::channelPressureChange(ch, 0), nowSample + 32 });
    }
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), noteOnSample });

    if (!track.isPercussion && note.hasBend()) {
        int steps = std::clamp(static_cast<int>(std::round(durSec * 100.0)), 32, 240);
        int lastPb = initPb;
        for (int s = 1; s <= steps; ++s) {
            double frac = static_cast<double>(s) / static_cast<double>(steps);
            float semi = note.evaluateBendSemitonesAt(static_cast<float>(frac), frac * durSec);
            int pb = semitonesToPitchWheel(semi, art.pitchBendRangeSemitones);
            int64_t smp = noteOnSample + static_cast<int64_t>(frac * static_cast<double>(durSamples) * 0.985);
            if (pb != lastPb) {
                pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, pb), smp });
                lastPb = pb;
            }
            if (art.mpeMode && (s % 4 == 0 || s == steps)) {
                float tension = std::clamp(semi / 2.5f, 0.0f, 1.0f);
                int timbre = std::clamp(64 + static_cast<int>(std::round(tension * 26.0f)), 0, 127);
                int press  = std::clamp(static_cast<int>(std::round(tension * 54.0f)), 0, 127);
                pendingAudition.push_back({ trackIndex, juce::MidiMessage::controllerEvent(ch, 74, timbre), smp });
                pendingAudition.push_back({ trackIndex, juce::MidiMessage::channelPressureChange(ch, press), smp });
            }
        }
    }

    int64_t noteOffSample = noteOnSample + durSamples;
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, midiNote), noteOffSample });
    // Reset pitch wheel cleanly AFTER natural release tail has faded (~380ms)
    int64_t resetSample = noteOffSample + static_cast<int64_t>(0.38 * sr);
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, 8192), resetSample });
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

    double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
    int64_t baseSample = totalSamplesProcessed.load(std::memory_order_relaxed);
    double totalSweepSec = stepSec * static_cast<double>(std::max(0, noteCount - 1));
    int64_t durSamples = static_cast<int64_t>(std::max(0.55, totalSweepSec + 0.40) * sr);

    const juce::SpinLock::ScopedLockType sl(auditionLock);
    std::array<int, 16> lastAuditionKs;
    lastAuditionKs.fill(-999);
    for (int nOrder = 0; nOrder < noteCount; ++nOrder) {
        const auto& note = beat.notes[static_cast<size_t>(sweepLowToHigh ? (noteCount - 1 - nOrder) : nOrder)];
        int ch = (!track.isPercussion && art.midiGuitarModePerString)
            ? std::clamp(note.stringIndex + 1, 1, 16)
            : std::clamp(track.midiChannel, 1, 16);

        int midiNote = track.isPercussion
            ? art.resolveDrumMidiNote(note.fret)
            : std::clamp(track.getMidiNoteFor(note.stringIndex, note.fret) + art.midiOctaveOffset * 12, 0, 127);
        if (!track.isPercussion) {
            if (note.harmonicType == HarmonicType::Natural && art.harmonicKeyswitch < 0) {
                if (note.fret == 12) midiNote = std::min(127, midiNote + 12);
                else if (note.fret == 7) midiNote = std::min(127, midiNote + 19);
                else if (note.fret == 5) midiNote = std::min(127, midiNote + 24);
            } else if (note.harmonicType == HarmonicType::Pinch && art.pinchHarmonicKeyswitch < 0 && !art.useVelocityArticulationRanges) {
                midiNote = std::min(127, midiNote + 12);
            }
        }

        int vel = art.computeMidiVelocity(note, false, track.isPercussion);
        if (beat.upstroke && !track.isPercussion && noteCount > 1) {
            int minSafe = art.useVelocityArticulationRanges
                ? (note.isDead ? art.deadNoteVelMin
                   : (note.isPalmMute ? art.palmMuteVelMin
                      : (note.harmonicType == HarmonicType::Pinch ? art.squealVelMin : art.sustainVelMin)))
                : 1;
            vel = std::max(minSafe, vel - 6 - nOrder);
        }

        int64_t offsetSamples = static_cast<int64_t>(nOrder * stepSec * sr);
        int64_t startSmp = baseSample + offsetSamples;

        int ks = art.resolveKeyswitch(note, false, false);
        int64_t ksLeadSamples = static_cast<int64_t>(0.006 * sr);
        int64_t noteOnSmp = startSmp + ((!track.isPercussion && ks >= 0 && ks <= 127) ? ksLeadSamples : 48);
        if (!track.isPercussion && ks >= 0 && ks <= 127) {
            const size_t chSlot = static_cast<size_t>(std::clamp(ch - 1, 0, 15));
            if (art.nonLatchingKeyswitches || ks != lastAuditionKs[chSlot]) {
                pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, ks, static_cast<juce::uint8>(100)), startSmp });
                int64_t ksHold = art.nonLatchingKeyswitches
                    ? std::min<int64_t>(durSamples / 2, static_cast<int64_t>(0.12 * sr))
                    : static_cast<int64_t>(0.018 * sr);
                pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, ks), startSmp + std::max<int64_t>(ksLeadSamples + 256, ksHold) });
                lastAuditionKs[chSlot] = ks;
            }
        }
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, 8192), startSmp });
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, midiNote, static_cast<juce::uint8>(vel)), noteOnSmp });
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, midiNote), noteOnSmp + durSamples });
    }
}

void AudioEngine::auditionRawMidiNote(int trackIndex, int midiChannel, int midiNote, int velocity, double durationSec) {
    if (exportSessionActive.load(std::memory_order_acquire)) return;
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size())) return;
    if (!hasTrackInstrument(trackIndex)) return;

    int ch = std::clamp(midiChannel, 1, 16);
    int mn = std::clamp(midiNote, 0, 127);
    int vel = std::clamp(velocity, 1, 127);
    double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
    int64_t nowSample = totalSamplesProcessed.load(std::memory_order_relaxed);
    int64_t durSamples = static_cast<int64_t>(std::max(0.08, durationSec) * sr);

    const juce::SpinLock::ScopedLockType sl(auditionLock);
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, mn, static_cast<juce::uint8>(vel)), nowSample + 16 });
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, mn), nowSample + durSamples });
}

void AudioEngine::auditionKeyswitchTest(int trackIndex, int midiChannel, int ksMidiNote, int testPlayMidiNote, int testVelocity, bool nonLatching) {
    if (exportSessionActive.load(std::memory_order_acquire)) return;
    if (trackIndex < 0 || trackIndex >= static_cast<int>(trackChains.size())) return;
    if (!hasTrackInstrument(trackIndex)) return;

    int ch = std::clamp(midiChannel, 1, 16);
    int playNote = std::clamp(testPlayMidiNote, 0, 127);
    int vel = std::clamp(testVelocity, 1, 127);
    double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
    int64_t nowSample = totalSamplesProcessed.load(std::memory_order_relaxed);
    int64_t ksLeadSamples = static_cast<int64_t>(0.012 * sr); // 12 ms lead before test note
    int64_t noteDurSamples = static_cast<int64_t>(0.42 * sr);

    const juce::SpinLock::ScopedLockType sl(auditionLock);
    if (ksMidiNote >= 0 && ksMidiNote <= 127) {
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, ksMidiNote, static_cast<juce::uint8>(100)), nowSample });
        int64_t ksHold = nonLatching ? static_cast<int64_t>(0.18 * sr) : static_cast<int64_t>(0.028 * sr);
        pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, ksMidiNote), nowSample + ksHold });
    }
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::pitchWheel(ch, 8192), nowSample });
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOn(ch, playNote, static_cast<juce::uint8>(vel)), nowSample + ksLeadSamples });
    pendingAudition.push_back({ trackIndex, juce::MidiMessage::noteOff(ch, playNote), nowSample + ksLeadSamples + noteDurSamples });
}

void AudioEngine::panicAllNotesOff() {
    {
        const juce::SpinLock::ScopedLockType sl(auditionLock);
        pendingAudition.clear();
    }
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
    double sr = device->getCurrentSampleRate();
    currentSampleRate.store(sr, std::memory_order_relaxed);
    currentBlockSize = device->getCurrentBufferSizeSamples();
    scratchAudioBuffer.setSize(2, currentBlockSize);
    if (graph) {
        graph->setPlayConfigDetails(0, 2, sr, currentBlockSize);
        graph->prepareToPlay(sr, currentBlockSize);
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

            // Loop boundary check BEFORE resolving measure/BPM so jumps use target measure's tempo
            double endBoundaryQ = tl->totalQuarters;
            double loopStartQ = 0.0;
            bool doLoop = loopEnabled.load(std::memory_order_relaxed);
            if (doLoop) {
                int ls = std::clamp(loopStartMeasure.load(std::memory_order_relaxed), 0, static_cast<int>(tl->measures.size()) - 1);
                int le = std::clamp(loopEndMeasure.load(std::memory_order_relaxed), ls, static_cast<int>(tl->measures.size()) - 1);
                loopStartQ = tl->measures[static_cast<size_t>(ls)].startQuarter;
                endBoundaryQ = tl->measures[static_cast<size_t>(le)].startQuarter + tl->measures[static_cast<size_t>(le)].lengthQuarters;
                if (qStart < loopStartQ - 1e-5 || qStart >= endBoundaryQ - 1e-6) {
                    qStart = loopStartQ;
                    for (size_t t = 0; t < perTrackMidiBuffers.size() && t < tl->trackMidiChannels.size(); ++t) {
                        for (int c = 1; c <= 8; ++c) {
                            perTrackMidiBuffers[t].addEvent(juce::MidiMessage::controllerEvent(c, 64, 0), 0);
                            perTrackMidiBuffers[t].addEvent(juce::MidiMessage::allNotesOff(c), 0);
                            perTrackMidiBuffers[t].addEvent(juce::MidiMessage::pitchWheel(c, 8192), 0);
                        }
                        int tc = tl->trackMidiChannels[t];
                        if (tc > 8) {
                            perTrackMidiBuffers[t].addEvent(juce::MidiMessage::controllerEvent(tc, 64, 0), 0);
                            perTrackMidiBuffers[t].addEvent(juce::MidiMessage::allNotesOff(tc), 0);
                            perTrackMidiBuffers[t].addEvent(juce::MidiMessage::pitchWheel(tc, 8192), 0);
                        }
                    }
                }
            }

            auto findMeasureForQuarter = [&](double q) -> int {
                int idx = 0;
                for (size_t i = 0; i < tl->measures.size(); ++i) {
                    if (q >= tl->measures[i].startQuarter - 1e-6)
                        idx = static_cast<int>(i);
                    else
                        break;
                }
                return idx;
            };

            int mIdx = findMeasureForQuarter(qStart);
            const auto& mSpan = tl->measures[static_cast<size_t>(mIdx)];
            double bpm = std::clamp(mSpan.tempo, 20.0, 350.0);
            currentBpmAtomic.store(bpm, std::memory_order_relaxed);
            currentTimeSigNumAtomic.store(mSpan.timeSigNum, std::memory_order_relaxed);
            currentTimeSigDenAtomic.store(mSpan.timeSigDen, std::memory_order_relaxed);

            double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
            double quartersPerSample = (bpm / 60.0) / sr;
            double blockQuarters = quartersPerSample * numSamples;
            double qEnd = qStart + blockQuarters;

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

            bool stoppedAtSongEnd = false;
            if (qEnd < endBoundaryQ) {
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
                    double remainderQ = std::max(0.0, qEnd - endBoundaryQ);
                    collectEventsInRange(loopStartQ, loopStartQ + remainderQ, splitSample);
                    playheadQuarter.store(loopStartQ + remainderQ, std::memory_order_relaxed);
                } else {
                    playing.store(false, std::memory_order_relaxed);
                    playheadQuarter.store(0.0, std::memory_order_relaxed);
                    currentMeasureAtomic.store(0, std::memory_order_relaxed);
                    currentBeatAtomic.store(0, std::memory_order_relaxed);
                    stoppedAtSongEnd = true;
                }
            }

            if (!stoppedAtSongEnd) {
                // Update visual measure/beat trackers using re-resolved measure after advance/loop wrap
                double curQ = playheadQuarter.load(std::memory_order_relaxed);
                int curMIdx = findMeasureForQuarter(curQ);
                const auto& curSpan = tl->measures[static_cast<size_t>(curMIdx)];
                currentMeasureAtomic.store(curMIdx, std::memory_order_relaxed);
                int curBeat = 0;
                for (size_t b = 0; b < curSpan.beatStarts.size(); ++b) {
                    if (curQ >= curSpan.beatStarts[b] - 1e-4)
                        curBeat = static_cast<int>(b);
                }
                currentBeatAtomic.store(curBeat, std::memory_order_relaxed);

                // Metronome trigger check (re-resolved & clamped to [0, timeSigNum-1] so barlines NEVER double-click)
                if (metronomeEnabled.load(std::memory_order_relaxed)) {
                    double relQ = curQ - curSpan.startQuarter;
                    double beatUnit = 4.0 / static_cast<double>(std::max(1, curSpan.timeSigDen));
                    int beatInBar = static_cast<int>(std::floor((relQ + 1e-6) / beatUnit));
                    if (beatInBar >= 0 && beatInBar < std::max(1, curSpan.timeSigNum)) {
                        int globalBeatKey = curMIdx * 100 + beatInBar;
                        if (globalBeatKey != lastMetronomeBeatIndex.load(std::memory_order_relaxed)) {
                            lastMetronomeBeatIndex.store(globalBeatKey, std::memory_order_relaxed);
                            clickEnv = 0.28;
                            clickFreq = (beatInBar == 0) ? 1480.0 : 960.0;
                            clickPhase = 0.0;
                        }
                    }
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
        double sr = std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed));
        double phaseInc = juce::MathConstants<double>::twoPi * clickFreq / sr;
        double decay = std::exp(-1.0 / (0.018 * sr));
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
    totalSamplesProcessed.fetch_add(numSamples, std::memory_order_relaxed);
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
    int64_t totalSmp = totalSamplesProcessed.load(std::memory_order_relaxed);
    info.setTimeInSamples(totalSmp);
    info.setTimeInSeconds(static_cast<double>(totalSmp) / std::max(8000.0, currentSampleRate.load(std::memory_order_relaxed)));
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

            if (opts.includeMetronome) {
                double relQ = curQ - mSpan.startQuarter;
                double beatUnit = 4.0 / static_cast<double>(std::max(1, mSpan.timeSigDen));
                int beatInBar = static_cast<int>(std::floor((relQ + 1e-6) / beatUnit));
                if (beatInBar >= 0 && beatInBar < std::max(1, mSpan.timeSigNum)) {
                    int globalBeatKey = mIdx * 100 + beatInBar;
                    if (globalBeatKey != lastMetroKey) {
                        lastMetroKey = globalBeatKey;
                        metroEnv = 0.28;
                        metroFreq = (beatInBar == 0) ? 1480.0 : 960.0;
                        metroPhase = 0.0;
                    }
                }
            }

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
