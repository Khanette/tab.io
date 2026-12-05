#pragma once

#include "Theme.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace notate {

class AudioSettingsComponent : public juce::Component {
public:
    explicit AudioSettingsComponent(juce::AudioDeviceManager& manager);
    ~AudioSettingsComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    juce::AudioDeviceSelectorComponent selector;
};

} // namespace notate
