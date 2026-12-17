#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <memory>

namespace notate {

//==============================================================================
// Built-in Studio FX Registry (extensible for native tab.io FX plugins)
//==============================================================================
class BuiltInFxRegistry {
public:
    static constexpr const char* kFormatName       = "Built-in";
    static constexpr const char* kManufacturerName = "tab.io Studio";
    static constexpr const char* kWarmolateId      = "builtin:warmolate";
    static constexpr const char* kDrumRackId       = "builtin:drum_rack";

    static juce::Array<juce::PluginDescription> getDescriptions();           // Built-in FX only
    static juce::Array<juce::PluginDescription> getInstrumentDescriptions(); // Built-in Instruments only
    static juce::Array<juce::PluginDescription> getAllDescriptions();        // All Built-in Instruments + FX
    static bool isBuiltInIdentifier(const juce::String& fileOrIdentifier);
    static bool isBuiltInDescription(const juce::PluginDescription& desc);
    static bool isBuiltInName(const juce::String& pluginName);
    static std::unique_ptr<juce::AudioPluginInstance> createInstance(const juce::String& fileOrIdentifier,
                                                                     double sampleRate,
                                                                     int blockSize);
};

//==============================================================================
// Warmolate — One-Knob Analog Guitar Tone Warmer DSP
//   Signal Chain (zero-latency, auto-gain compensated):
//   Input -> Tight 52 Hz Sub Cleanup
//         -> Optical Pick-Click Softener & Class-A Triode/Transformer Even-Harmonic Bloom
//         -> Musical Low-Mid Body Warmth (210 Hz) + Anti-Fizz Dip (3.6 kHz) + Silky Tape Top Roll-Off
//         -> Auto-Gain Compensation & Soft Analog Ceiling
//==============================================================================
class WarmolateProcessor : public juce::AudioPluginInstance {
public:
    WarmolateProcessor();
    ~WarmolateProcessor() override = default;

    // AudioPluginInstance / AudioProcessor overrides
    void fillInPluginDescription(juce::PluginDescription& desc) const override;
    const juce::String getName() const override { return "Warmolate"; }

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Thread-safe single-knob parameter (0.0 .. 1.0)
    void setWarmth(float v) {
        warmth.store(std::clamp(v, 0.0f, 1.0f), std::memory_order_relaxed);
        filterDirty.store(true, std::memory_order_release);
    }
    float getWarmth() const { return warmth.load(std::memory_order_relaxed); }

    float getMeterLevel() const        { return meterLevel.load(std::memory_order_relaxed); }
    uint32_t getUiSyncRevision() const { return uiSyncRevision.load(std::memory_order_acquire); }

private:
    void updateToneCoefficients(float w);

    std::atomic<float>    warmth         { 0.45f }; // 45% instant sweet-spot warmth on load
    std::atomic<bool>     filterDirty    { true };
    std::atomic<float>    meterLevel     { 0.0f };
    std::atomic<uint32_t> uiSyncRevision { 1 };

    double currentSampleRate = 44100.0;
    float  smoothedWarmth    = 0.45f;
    float  lastCoeffWarmth   = -1.0f;

    // Per-channel state (true stereo)
    std::array<float, 2> fastEnv  { 0.0f, 0.0f };
    std::array<float, 2> slowEnv  { 0.0f, 0.0f };
    std::array<float, 2> optoEnv  { 0.0f, 0.0f };
    std::array<float, 2> dcX      { 0.0f, 0.0f };
    std::array<float, 2> dcY      { 0.0f, 0.0f };

    std::array<juce::IIRFilter, 2> hpfSub;
    std::array<juce::IIRFilter, 2> bodyWarmthBell;
    std::array<juce::IIRFilter, 2> fizzNotch;
    std::array<juce::IIRFilter, 2> silkHighShelf;
    std::array<juce::IIRFilter, 2> tapeRollOff;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WarmolateProcessor)
};

} // namespace notate
