#pragma once

#include "TabModel.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace notate {

class MidiExporter {
public:
    static bool exportSongToMidi(const Song& song, const juce::File& file);
    static bool importMidiToSong(const juce::File& file, Song& outSong, juce::String& errorOut);
};

} // namespace notate
