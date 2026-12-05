#include "TrackAudioNode.h"
#include <cmath>
#include <algorithm>

namespace notate {

TrackMidiInjectorProcessor::TrackMidiInjectorProcessor()
    : juce::AudioProcessor(BusesProperties()
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

void TrackMidiInjectorProcessor::setBlockMidi(const juce::MidiBuffer& buffer) {
    blockMidi.clear();
    blockMidi.addEvents(buffer, 0, -1, 0);
}

void TrackMidiInjectorProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    buffer.clear();
    midiMessages.swapWith(blockMidi);
    blockMidi.clear();
}

TrackMixerStripProcessor::TrackMixerStripProcessor()
    : juce::AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

void TrackMixerStripProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    if (!audible.load(std::memory_order_relaxed)) {
        buffer.clear();
        peakL.store(peakL.load(std::memory_order_relaxed) * 0.7f, std::memory_order_relaxed);
        peakR.store(peakR.load(std::memory_order_relaxed) * 0.7f, std::memory_order_relaxed);
        return;
    }

    float g = gain.load(std::memory_order_relaxed);
    float p = std::clamp(pan.load(std::memory_order_relaxed), -1.0f, 1.0f);
    // Constant power pan law
    float angle = (p + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
    float gainL = g * std::cos(angle) * 1.41421356f;
    float gainR = g * std::sin(angle) * 1.41421356f;

    int numCh = buffer.getNumChannels();
    int numSamples = buffer.getNumSamples();

    if (numCh >= 1) {
        buffer.applyGain(0, 0, numSamples, gainL);
        float magL = buffer.getMagnitude(0, 0, numSamples);
        float prevL = peakL.load(std::memory_order_relaxed);
        peakL.store(std::max(magL, prevL * 0.86f), std::memory_order_relaxed);
    }
    if (numCh >= 2) {
        buffer.applyGain(1, 0, numSamples, gainR);
        float magR = buffer.getMagnitude(1, 0, numSamples);
        float prevR = peakR.load(std::memory_order_relaxed);
        peakR.store(std::max(magR, prevR * 0.86f), std::memory_order_relaxed);
    } else if (numCh == 1) {
        peakR.store(peakL.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
}

} // namespace notate
