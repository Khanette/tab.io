#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

namespace notate {

// Injects per-track sample-accurate MIDI into a track's VST3 instrument node inside AudioProcessorGraph
class TrackMidiInjectorProcessor : public juce::AudioProcessor {
public:
    TrackMidiInjectorProcessor();
    ~TrackMidiInjectorProcessor() override = default;

    // Called from the audio thread right before graph.processBlock()
    void setBlockMidi(const juce::MidiBuffer& buffer);

    const juce::String getName() const override { return "TrackMidiInjector"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

private:
    juce::MidiBuffer blockMidi;
};

// Per-track mixer stage: stereo gain, constant-power pan, mute/solo gating, and peak level metering
class TrackMixerStripProcessor : public juce::AudioProcessor {
public:
    TrackMixerStripProcessor();
    ~TrackMixerStripProcessor() override = default;

    void setGain(float g) { gain.store(g, std::memory_order_relaxed); }
    void setPan(float p) { pan.store(p, std::memory_order_relaxed); }
    void setAudible(bool isAudible) { audible.store(isAudible, std::memory_order_relaxed); }

    float getPeakLeft() const { return peakL.load(std::memory_order_relaxed); }
    float getPeakRight() const { return peakR.load(std::memory_order_relaxed); }

    const juce::String getName() const override { return "TrackMixerStrip"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

private:
    std::atomic<float> gain { 0.85f };
    std::atomic<float> pan { 0.0f };
    std::atomic<bool> audible { true };
    std::atomic<float> peakL { 0.0f };
    std::atomic<float> peakR { 0.0f };
};

} // namespace notate
