#include "AudioSettingsDialog.h"

namespace notate {

AudioSettingsComponent::AudioSettingsComponent(juce::AudioDeviceManager& manager)
    : selector(manager, 0, 0, 2, 2, false, false, true, false) {
    addAndMakeVisible(selector);
    setSize(520, 360);
}

void AudioSettingsComponent::paint(juce::Graphics& g) {
    g.fillAll(theme::bgDarkest);
}

void AudioSettingsComponent::resized() {
    selector.setBounds(getLocalBounds().reduced(10));
}

} // namespace notate
