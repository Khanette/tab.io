#pragma once

#include "VstHostManager.h"
#include "TrackAudioNode.h"
#include "../model/TabModel.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace notate {

struct WavExportOptions {
    juce::File outputFile;
    double sampleRate = 44100.0;
    int bitDepth = 24;            // 16, 24, or 32 (32-bit float)
    int blockSize = 512;
    double tailSeconds = 2.5;     // Reverb / decay tail after last beat
    bool normalizePeak = false;   // Peak normalize output to -0.5 dBFS
    bool includeMetronome = false;
    bool realtimePacing = false;  // 1x real-time pacing (safest for heavy Kontakt DFD streaming)
    bool useMeasureRange = false;
    int startMeasure = 0;         // 0-based inclusive
    int endMeasure = 0;           // 0-based inclusive
};

struct WavExportResult {
    bool success = false;
    bool cancelled = false;
    juce::String errorMessage;
    double renderedSeconds = 0.0;
    float peakLevelDb = -100.0f;
    int64_t totalSamplesWritten = 0;
};

class AudioEngine : public juce::AudioIODeviceCallback,
                    public juce::AudioPlayHead {
public:
    AudioEngine();
    ~AudioEngine() override;

    bool initialiseAudio(juce::String& errorOut);
    void shutdownAudio();

    juce::AudioDeviceManager& getDeviceManager() { return deviceManager; }
    VstHostManager& getVstManager() { return vstManager; }

    // Rebuild or sync track audio chains and timeline from Song
    void syncTracksWithSong(const Song& song);
    void removeTrackChain(int trackIndex);
    void moveTrackChain(int fromIndex, int toIndex);
    void updateTimeline(const Song& song);
    void updateMixerParams(const Song& song);

    // VST3 Plugin management per track
    bool loadTrackInstrument(int trackIndex, const juce::PluginDescription& desc, juce::String& errorOut);
    bool loadTrackInstrumentById(int trackIndex, const juce::String& fileOrId, const juce::String& stateBase64, juce::String& errorOut);
    void removeTrackInstrument(int trackIndex);
    void setTrackInstrumentBypassed(int trackIndex, bool bypassed);
    bool isTrackInstrumentBypassed(int trackIndex) const;
    void openTrackInstrumentEditor(int trackIndex);
    bool hasTrackInstrument(int trackIndex) const;
    bool hasAnyTrackInstrument() const;
    juce::String getTrackInstrumentName(int trackIndex) const;
    double getCurrentSampleRate() const { return currentSampleRate.load(std::memory_order_relaxed); }

    // VST-to-WAV Audio Export (3-step thread-safe lifecycle):
    // 1) beginWavExportSession() on Message Thread (suspends live callback & prepares VST graph)
    // 2) runWavExportWorker()    on background render thread (processes VSTs & writes WAV)
    // 3) endWavExportSession()   on Message Thread (restores real-time audio device)
    bool beginWavExportSession(const Song& song, const WavExportOptions& opts, juce::String& errorOut);
    WavExportResult runWavExportWorker(const WavExportOptions& opts,
                                       const std::function<void(double progress, const juce::String& phase)>& onProgress,
                                       const std::atomic<bool>& cancelFlag);
    void endWavExportSession();
    bool isExportSessionActive() const { return exportSessionActive.load(std::memory_order_acquire); }

    bool loadTrackFx(int trackIndex, int fxSlot, const juce::PluginDescription& desc, juce::String& errorOut);
    bool loadTrackFxById(int trackIndex, int fxSlot, const juce::String& fileOrId, const juce::String& stateBase64, juce::String& errorOut);
    void moveTrackFx(int trackIndex, int fromSlot, int toSlot);
    void removeTrackFx(int trackIndex, int fxSlot);
    void setTrackFxBypassed(int trackIndex, int fxSlot, bool bypassed);
    bool isTrackFxBypassed(int trackIndex, int fxSlot) const;
    void openTrackFxEditor(int trackIndex, int fxSlot);
    juce::String getTrackFxName(int trackIndex, int fxSlot) const;

    // Capture live VST3 state blobs into Song before saving
    void capturePluginStatesIntoSong(Song& song);
    // Restore VST3 plugins from a freshly loaded Song
    void restorePluginsFromSong(const Song& song);

    // Transport control
    void play();
    void pause();
    void stop();
    bool isPlaying() const { return playing.load(std::memory_order_relaxed); }

    void setLoopEnabled(bool enabled) { loopEnabled.store(enabled, std::memory_order_relaxed); }
    bool isLoopEnabled() const { return loopEnabled.load(std::memory_order_relaxed); }
    void setLoopMeasures(int startMeasure, int endMeasure);

    void setMetronomeEnabled(bool enabled) { metronomeEnabled.store(enabled, std::memory_order_relaxed); }
    bool isMetronomeEnabled() const { return metronomeEnabled.load(std::memory_order_relaxed); }

    void setPlayheadPosition(int measureIndex, int beatIndex, int trackIndex = 0);
    void getPlayheadPosition(int& measureIndex, int& beatIndex, double& currentQuarter) const;
    void getPlayheadPositionForTrack(int trackIndex, int& measureIndex, int& beatIndex, double& currentQuarter) const;

    // Live note auditioning (real-time preview through track's VST3)
    void auditionNote(int trackIndex, const Track& track, const Note& note, double durationSec = 0.45);
    void auditionBendNote(int trackIndex, const Track& track, const Note& note, double durationSec = 1.25);
    void auditionBeat(int trackIndex, const Track& track, const Beat& beat);
    void auditionRawMidiNote(int trackIndex, int midiChannel, int midiNote, int velocity = 110, double durationSec = 0.35);
    void auditionKeyswitchTest(int trackIndex, int midiChannel, int ksMidiNote, int testPlayMidiNote, int testVelocity, bool nonLatching);
    void panicAllNotesOff();

    // Level metering
    void getTrackLevels(int trackIndex, float& outL, float& outR) const;
    float getMasterPeak() const { return masterPeak.load(std::memory_order_relaxed); }

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    // AudioPlayHead (gives VST3 plugins exact BPM, PPQ, TimeSig, Playing status)
    juce::Optional<PositionInfo> getPosition() const override;

private:
    struct TimedMidiEvent {
        double quarterPos = 0.0;
        juce::MidiMessage message;
        int priority = 0; // Lower executes first at same timestamp (e.g. keyswitch < pitchbend < noteOn)
    };

    struct BeatSpan {
        double startQuarter = 0.0;
        double endQuarter = 1.0;
    };

    struct MeasureSpan {
        int measureIndex = 0;
        double startQuarter = 0.0;
        double lengthQuarters = 4.0;
        double tempo = 120.0;
        int timeSigNum = 4;
        int timeSigDen = 4;
        std::vector<double> beatStarts; // Track 0 beat starts (backward compat)
        std::vector<std::vector<BeatSpan>> perTrackBeatSpans; // [trackIdx][beatIdx] exact quarter spans
    };

    struct CompiledTimeline {
        double totalQuarters = 4.0;
        std::vector<MeasureSpan> measures;
        std::vector<std::vector<TimedMidiEvent>> trackEvents;
        std::vector<int> trackMidiChannels;
    };

    struct TrackChain {
        juce::String trackId;
        juce::AudioProcessorGraph::Node::Ptr midiInjectorNode;
        TrackMidiInjectorProcessor* midiInjector = nullptr;

        juce::AudioProcessorGraph::Node::Ptr instrumentNode;
        juce::String instrumentName;
        bool instrumentBypassed = false;

        std::array<juce::AudioProcessorGraph::Node::Ptr, 4> fxNodes;
        std::array<juce::String, 4> fxNames;
        std::array<bool, 4> fxBypassed { false, false, false, false };

        juce::AudioProcessorGraph::Node::Ptr mixerNode;
        TrackMixerStripProcessor* mixer = nullptr;
    };

    struct LiveAuditionEvent {
        int trackIndex = 0;
        juce::MidiMessage message;
        int64_t triggerSample = 0;
    };

    void rebuildTrackConnections(TrackChain& chain);
    std::shared_ptr<CompiledTimeline> compileSong(const Song& song) const;
    void queueAllNotesOffForAllTracks();

    juce::AudioDeviceManager deviceManager;
    VstHostManager vstManager;
    std::unique_ptr<juce::AudioProcessorGraph> graph;
    juce::AudioProcessorGraph::Node::Ptr audioOutputNode;
    std::vector<TrackChain> trackChains;

    juce::SpinLock timelineLock;
    std::shared_ptr<CompiledTimeline> currentTimeline;

    juce::SpinLock auditionLock;
    std::vector<LiveAuditionEvent> pendingAudition;

    std::atomic<bool> playing { false };
    std::atomic<bool> loopEnabled { false };
    std::atomic<int> loopStartMeasure { 0 };
    std::atomic<int> loopEndMeasure { 3 };
    std::atomic<bool> metronomeEnabled { false };
    std::atomic<bool> pendingAllNotesOff { false };

    std::atomic<double> playheadQuarter { 0.0 };
    std::atomic<int> currentMeasureAtomic { 0 };
    std::atomic<int> currentBeatAtomic { 0 };
    std::atomic<double> currentBpmAtomic { 120.0 };
    std::atomic<int> currentTimeSigNumAtomic { 4 };
    std::atomic<int> currentTimeSigDenAtomic { 4 };
    std::atomic<float> masterPeak { 0.0f };

    std::atomic<double> currentSampleRate { 44100.0 };
    int currentBlockSize = 512;
    std::atomic<int64_t> totalSamplesProcessed { 0 };

    // Simple metronome click synth state (audio thread only)
    double clickPhase = 0.0;
    double clickEnv = 0.0;
    double clickFreq = 1200.0;
    std::atomic<int> lastMetronomeBeatIndex { -1 };

    juce::AudioBuffer<float> scratchAudioBuffer;
    juce::MidiBuffer scratchMidiBuffer;
    std::vector<juce::MidiBuffer> perTrackMidiBuffers;

    // Offline / Real-time WAV Export session state
    std::atomic<bool> exportSessionActive { false };
    std::shared_ptr<CompiledTimeline> exportTimeline;
    juce::String exportSongTitle;
    juce::String exportSongArtist;
    double exportSampleRate = 44100.0;
    int exportBlockSize = 512;
    std::atomic<bool> exportIsPlaying { false };
    std::atomic<double> exportPlayheadQuarter { 0.0 };
    std::atomic<double> exportBpm { 120.0 };
    std::atomic<int> exportTimeSigNum { 4 };
    std::atomic<int> exportTimeSigDen { 4 };
    std::atomic<int64_t> exportTimeSamples { 0 };
};

} // namespace notate
