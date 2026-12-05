#pragma once

#include "TabModel.h"

namespace notate {

class GuitarProImporter {
public:
    // Supports .gp3, .gp4, .gp5 (binary Guitar Pro) and .gp (Guitar Pro 7/8 ZIP/GPIF XML)
    static bool importFile(const juce::File& file, Song& outSong, juce::String& errorOut);

private:
    static bool importGpBinary(const juce::MemoryBlock& data, Song& outSong, juce::String& errorOut);
    static bool importGp7Zip(const juce::File& file, Song& outSong, juce::String& errorOut);
};

} // namespace notate
