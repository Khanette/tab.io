#pragma once

#include "../model/DrumMap.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace notate {

//==============================================================================
// tab.io Drum Rack — Ableton-Style Paginated 8-Pad Drum Sampler Instrument
//   - 4 Pages x 8 Pads = 32 Pads mapped directly to Drum TAB MIDI numbers
//   - Drag & drop or browse WAV / AIFF / FLAC / OGG / MP3 per pad
//   - 32-voice polyphonic engine with pitch, pan, decay, velocity & choke groups
//   - Full state persistence in .tabio projects + standalone .tkit kit save/load
//==============================================================================
class DrumRackProcessor : public juce::AudioPluginInstance {
public:
    static constexpr int kNumPages    = 4;
    static constexpr int kPadsPerPage = 8;
    static constexpr int kNumPads     = kNumPages * kPadsPerPage; // 32 pads

    struct PadDefinition {
        int tabMidiNote = 36;
        const char* shortName = "Kick";
        const char* nameEn    = "Bass Drum 1 (Kick)";
        const char* nameTr    = "Bas Davul 1 (Kick)";
        DrumCategory category = DrumCategory::Kick;
        int defaultChokeGroup = 0; // 0 = Off, 1 = Hi-Hat choke group
    };

    struct SampleAsset {
        juce::File sourceFile;
        juce::String displayName;
        double sampleRate = 44100.0;
        juce::AudioBuffer<float> audio; // Always 2 channels (stereo)
        std::array<float, 128> waveformPeaks {};
    };

    struct PadState {
        std::atomic<float> volumeDb   { 0.0f };  // -24 .. +12 dB
        std::atomic<float> pan        { 0.0f };  // -1 .. +1
        std::atomic<float> pitchSemi  { 0.0f };  // -12 .. +12 semitones
        std::atomic<float> decay      { 1.0f };  // 0.05 .. 1.0 (1.0 = full natural sample length)
        std::atomic<float> velSens    { 0.85f }; // 0.0 .. 1.0
        std::atomic<int>   chokeGroup { 0 };     // 0 = Off, 1..3 = Choke Group
        std::atomic<bool>  muted      { false };
        std::atomic<bool>  soloed     { false };
        std::atomic<float> hitFlash   { 0.0f };  // 0..1 UI visual trigger flash
    };

    DrumRackProcessor();
    ~DrumRackProcessor() override = default;

    static const std::array<PadDefinition, kNumPads>& getPadDefinitions();
    static juce::String getPageTitle(int pageIndex);

    // AudioPluginInstance / AudioProcessor overrides
    void fillInPluginDescription(juce::PluginDescription& desc) const override;
    const juce::String getName() const override { return "tab.io Drum Rack (8-Pad Sampler)"; }

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Custom Kit"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Kit XML serialization (for Save/Load .tkit presets)
    std::unique_ptr<juce::XmlElement> createKitXml() const;
    void loadKitFromXml(const juce::XmlElement& xml);

    // Sample loading & pad access (Message Thread safe)
    bool loadSampleForPad(int padIndex, const juce::File& file, juce::String& errorOut);
    void clearSampleForPad(int padIndex);
    void clearAllSamples();
    std::shared_ptr<const SampleAsset> getSampleForPad(int padIndex) const;

    // Built-in Sample Browser instant audition (hover / click preview through audio output)
    bool previewSampleFile(const juce::File& file);
    void stopPreview();
    void setPreviewGain(float g) { previewGain.store(std::clamp(g, 0.0f, 1.5f), std::memory_order_relaxed); }
    float getPreviewGain() const { return previewGain.load(std::memory_order_relaxed); }
    bool isPreviewPlaying() const { return previewActive.load(std::memory_order_relaxed); }

    // Audition a pad live from the UI
    void triggerPadAudition(int padIndex, int velocity = 112);

    // Pad parameter access
    PadState& getPadState(int padIndex) { return padStates[static_cast<size_t>(std::clamp(padIndex, 0, kNumPads - 1))]; }
    const PadState& getPadState(int padIndex) const { return padStates[static_cast<size_t>(std::clamp(padIndex, 0, kNumPads - 1))]; }

    void setMasterGainDb(float db) { masterGainDb.store(std::clamp(db, -24.0f, 12.0f), std::memory_order_relaxed); }
    float getMasterGainDb() const  { return masterGainDb.load(std::memory_order_relaxed); }

    void setCurrentPage(int p)     { currentPage.store(std::clamp(p, 0, kNumPages - 1), std::memory_order_relaxed); }
    int getCurrentPage() const     { return currentPage.load(std::memory_order_relaxed); }

    float getMasterPeakL() const   { return masterPeakL.load(std::memory_order_relaxed); }
    float getMasterPeakR() const   { return masterPeakR.load(std::memory_order_relaxed); }
    uint32_t getUiSyncRevision() const { return uiSyncRevision.load(std::memory_order_acquire); }

private:
    struct Voice {
        bool active = false;
        int padIndex = -1;
        int chokeGroup = 0;
        std::shared_ptr<const SampleAsset> sample;
        double samplePos = 0.0;
        double phaseInc = 1.0;
        float gainL = 1.0f;
        float gainR = 1.0f;
        float envGain = 1.0f;
        float decayRate = 1.0f;
        bool choking = false;
        int startSampleOffset = 0;
    };

    struct PendingTrigger {
        int padIndex = -1;
        int velocity = 112;
    };

    void triggerPadVoice(int padIndex, int velocity, int sampleOffset, bool anySoloActive);
    int findPadIndexForMidiNote(int midiNote) const;

    juce::AudioFormatManager formatManager;
    double currentSampleRate = 44100.0;

    std::array<PadState, kNumPads> padStates;
    std::array<std::shared_ptr<const SampleAsset>, kNumPads> padSamples;
    mutable juce::SpinLock sampleLock;

    std::array<Voice, 32> voices;
    std::vector<PendingTrigger> pendingUiTriggers;
    juce::SpinLock triggerLock;

    // Dedicated zero-glitch browser hover/click preview voice + LRU cache
    Voice previewVoice;
    std::shared_ptr<const SampleAsset> pendingPreviewAsset;
    bool pendingPreviewStart = false;
    bool pendingPreviewStop = false;
    juce::SpinLock previewLock;
    std::atomic<float> previewGain { 0.85f };
    std::atomic<bool>  previewActive { false };
    std::vector<std::pair<juce::String, std::shared_ptr<const SampleAsset>>> previewCache;

    std::atomic<float> masterGainDb { 0.0f };
    std::atomic<int>   currentPage  { 0 };
    std::atomic<float> masterPeakL  { 0.0f };
    std::atomic<float> masterPeakR  { 0.0f };
    std::atomic<uint32_t> uiSyncRevision { 1 };

    std::array<int, 128> midiToPadLut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DrumRackProcessor)
};

} // namespace notate
