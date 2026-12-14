#pragma once

#include "TabModel.h"
#include <juce_graphics/juce_graphics.h>
#include <vector>
#include <utility>

namespace notate {

class AiTabComposer {
public:
    enum class Provider {
        OfflineSmart = 0,  // 100% free built-in music-theory & guitar-idiom composer (instant, no API key)
        OpenAiCompat = 1,  // Local Ollama / LM Studio (free) or Groq / OpenRouter / OpenAI endpoint
        GeminiVision = 2   // Google Gemini Vision API
    };

    struct Options {
        Provider provider = Provider::GeminiVision;
        juce::String geminiApiKey;
        juce::String modelId = "gemini-2.5-flash";
        juce::String customEndpointUrl = "http://localhost:11434/v1/chat/completions";
        juce::String customModelName = "llama3.1";
        juce::String stylePreset = "Otomatik (Mevcut Stile Sadik)";
        juce::String userPrompt;
        double temperature = 0.65;
        bool includeScoreImage = true;
        bool includeOtherTracksContext = true;
        int trackIndex = 0;
        std::vector<int> targetMeasures; // 0-based measure indices to generate/fill
        uint32_t randomSeed = 0;         // 0 = auto fresh seed each generation
    };

    struct Result {
        bool success = false;
        juce::String errorMessage;
        juce::String musicalExplanation; // Key/scale/motif explanation
        juce::String summary;
        std::vector<std::pair<int, Measure>> filledMeasures; // (0-based measureIdx, normalized Measure)
        int totalNotesGenerated = 0;
    };

    struct RiffOptions {
        Provider provider = Provider::OfflineSmart;
        juce::String geminiApiKey;
        juce::String modelId = "gemini-2.5-flash";
        juce::String customEndpointUrl = "http://localhost:11434/v1/chat/completions";
        juce::String customModelName = "llama3.1";
        int trackIndex = 0;
        int rootPc = 4;             // 0=C .. 11=B
        int scaleIndex = 1;         // Index into getScaleLibrary()
        juce::String riffStyle = "Rock / Hard Rock";
        int densityLevel = 1;       // 0 = Sparse / Groove, 1 = Balanced, 2 = Dense / Fast
        bool followCompanionTracks = true;
        juce::String userPrompt;
        double temperature = 0.72;
        std::vector<int> targetMeasures;
        uint32_t randomSeed = 0;
    };

    struct StrumOptions {
        Provider provider = Provider::OfflineSmart;
        juce::String geminiApiKey;
        juce::String modelId = "gemini-2.5-flash";
        juce::String customEndpointUrl = "http://localhost:11434/v1/chat/completions";
        juce::String customModelName = "llama3.1";
        int trackIndex = 0;
        int rootPc = 4;             // 0=C .. 11=B
        int scaleIndex = 1;         // Index into getScaleLibrary()
        juce::String progressionVibe = "Pop / Rock Classic";
        juce::String customProgression; // Optional e.g. "Em - C - G - D"
        juce::String strumPattern = "Campfire / Acoustic (D - D U - U D U)";
        int patternId = 1;          // Explicit 1..10 pattern ID (language-independent!)
        int chordsPerBar = 1;       // 1 = 1 chord/bar, 2 = 2 chords/bar (split on beat 3), 0 = Auto varied
        int voicingStyle = 0;       // 0 = Open / Acoustic, 1 = Barre / Movable, 2 = Power Chords
        int strumDuration = 32;     // Musical brush speed: 128, 64, 32, 16, 8, 4
        bool showChordDiagrams = true;
        bool followCompanionTracks = false;
        juce::String userPrompt;
        double temperature = 0.70;
        std::vector<int> targetMeasures;
        uint32_t randomSeed = 0;
    };

    // Returns true if a measure contains zero audible notes (only rests / empty beats)
    static bool isMeasureEmpty(const Measure& meas);

    // Finds all 0-based empty measure indices in the given track
    static std::vector<int> findEmptyMeasures(const Track& track);

    // Summarizes detected companion tracks & chord harmony across target measures for UI preview
    static juce::String summarizeCompanionContext(const Song& song, int activeTrackIndex, const std::vector<int>& targetMeasures);

    // Shared Gemini API key & last selected model storage (AppData/tab.io/)
    static juce::File getSharedApiKeyFile();
    static juce::String loadSavedApiKey();
    static void saveApiKey(const juce::String& apiKey);
    static juce::String loadSavedModelId();
    static void saveModelId(const juce::String& modelId);

    // Queries Google's live /v1beta/models endpoint for generateContent-capable models on this API key
    static bool fetchGeminiModels(const juce::String& apiKey, juce::StringArray& outModelIds, juce::String& errorOut);

    // Composes/fills the requested measures using Offline Smart Engine, Ollama/OpenAI-compat, or Gemini Vision
    static Result generateFill(const Song& song, const juce::Image& scoreSnapshot, const Options& opts);

    // Generates Guitar / Bass / Oud riffs in the chosen Key + Scale/Makam (aware of companion tracks!)
    static Result generateRiff(const Song& song, const RiffOptions& opts);

    // Generates scale-native chord progressions & rhythmic strumming patterns
    static Result generateStrum(const Song& song, const StrumOptions& opts);
};

} // namespace notate
