#include "AiTabComposer.h"
#include "ScaleLibrary.h"
#include "ChordLibrary.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <set>

namespace notate {

bool AiTabComposer::isMeasureEmpty(const Measure& meas) {
    if (meas.beats.empty())
        return true;
    for (const auto& b : meas.beats) {
        if (!b.isRest && !b.notes.empty())
            return false;
    }
    return true;
}

std::vector<int> AiTabComposer::findEmptyMeasures(const Track& track) {
    std::vector<int> out;
    for (size_t i = 0; i < track.measures.size(); ++i) {
        if (isMeasureEmpty(track.measures[i]))
            out.push_back(static_cast<int>(i));
    }
    return out;
}

juce::File AiTabComposer::getSharedApiKeyFile() {
    auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    auto dir = appData.getChildFile("tab.io");
    if (!dir.exists())
        dir.createDirectory();

    auto keyFile = dir.getChildFile("gemini_key.txt");
    if (!keyFile.existsAsFile()) {
        auto legacy1 = appData.getChildFile("NotateIO").getChildFile("gemini_key.txt");
        auto legacy2 = appData.getChildFile("NotateIO").getChildFile("gemini_api_key.txt");
        if (legacy1.existsAsFile())
            legacy1.copyFileTo(keyFile);
        else if (legacy2.existsAsFile())
            legacy2.copyFileTo(keyFile);
    }
    return keyFile;
}

juce::String AiTabComposer::loadSavedApiKey() {
    auto f = getSharedApiKeyFile();
    if (f.existsAsFile())
        return f.loadFileAsString().trim();
    return {};
}

void AiTabComposer::saveApiKey(const juce::String& apiKey) {
    auto trimmed = apiKey.trim();
    if (trimmed.isNotEmpty())
        getSharedApiKeyFile().replaceWithText(trimmed);
}

juce::String AiTabComposer::loadSavedModelId() {
    auto f = getSharedApiKeyFile().getSiblingFile("gemini_model.txt");
    if (f.existsAsFile()) {
        auto m = f.loadFileAsString().trim();
        if (m.isNotEmpty()) return m;
    }
    return "gemini-flash-latest";
}

void AiTabComposer::saveModelId(const juce::String& modelId) {
    auto trimmed = modelId.trim();
    if (trimmed.isNotEmpty())
        getSharedApiKeyFile().getSiblingFile("gemini_model.txt").replaceWithText(trimmed);
}

bool AiTabComposer::fetchGeminiModels(const juce::String& apiKey, juce::StringArray& outModelIds, juce::String& errorOut) {
    outModelIds.clear();
    if (apiKey.trim().isEmpty()) {
        errorOut = "Once Gemini API anahtarinizi girin.";
        return false;
    }

    juce::String urlStr = "https://generativelanguage.googleapis.com/v1beta/models?pageSize=100&key="
                        + juce::URL::addEscapeChars(apiKey.trim(), true);
    int statusCode = 0;
    auto stream = juce::URL(urlStr).createInputStream(
        juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(20000)
            .withStatusCode(&statusCode));

    if (!stream) {
        errorOut = "Model listesi alinamadi (HTTP " + juce::String(statusCode) + ").";
        return false;
    }

    auto raw = stream->readEntireStreamAsString();
    auto parsed = juce::JSON::parse(raw);
    auto* root = parsed.getDynamicObject();
    if (!root || statusCode < 200 || statusCode >= 300) {
        errorOut = "Model listesi hatasi (HTTP " + juce::String(statusCode) + "): " + raw.substring(0, 220);
        return false;
    }

    struct Entry { juce::String id; int rank; };
    std::vector<Entry> found;

    if (auto* arr = root->getProperty("models").getArray()) {
        for (const auto& mv : *arr) {
            auto* mo = mv.getDynamicObject();
            if (!mo) continue;

            bool supportsGen = false;
            if (auto* meths = mo->getProperty("supportedGenerationMethods").getArray()) {
                for (const auto& m : *meths)
                    if (m.toString() == "generateContent") { supportsGen = true; break; }
            }
            if (!supportsGen) continue;

            juce::String name = mo->getProperty("name").toString();
            if (name.startsWith("models/"))
                name = name.fromFirstOccurrenceOf("models/", false, false);
            auto lower = name.toLowerCase();

            // Keep Gemini / Gemma text+vision models; skip audio/image/tts/embedding/vision-only specialized ones
            if (!(lower.startsWith("gemini") || lower.startsWith("gemma")))
                continue;
            if (lower.contains("embedding") || lower.contains("tts") || lower.contains("imagen") ||
                lower.contains("audio") || lower.contains("image") || lower.contains("veo") ||
                lower.contains("robotics") || lower.contains("computer-use"))
                continue;

            int rank = 50;
            if (lower.contains("flash-lite")) rank = 10;
            else if (lower.contains("flash")) rank = 5;
            else if (lower.contains("gemma")) rank = 25;
            else if (lower.contains("pro")) rank = 30;
            // Prefer latest / newer versions first
            if (lower.contains("latest")) rank -= 3;

            found.push_back({ name, rank });
        }
    }

    std::sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) {
        if (a.rank != b.rank) return a.rank < b.rank;
        return a.id > b.id; // Newer version numbers first
    });

    for (const auto& e : found)
        outModelIds.addIfNotAlreadyThere(e.id);

    if (outModelIds.isEmpty()) {
        errorOut = "Bu API anahtari icin uygun generateContent modeli bulunamadi.";
        return false;
    }
    return true;
}

// ============================================================================
// Shared JSON Serialization & Parsing Helpers (Used by Gemini & Ollama/OpenAI)
// ============================================================================
static juce::String serializeMeasureContext(const Track& track, int mIdx, bool isTarget) {
    const auto& meas = track.measures[static_cast<size_t>(mIdx)];
    juce::String s;
    s << "Measure " << (mIdx + 1)
      << " [" << meas.timeSigNumerator << "/" << meas.timeSigDenominator
      << ", capacity=" << juce::String(meas.getCapacityInQuarters(), 3) << " quarters";
    if (meas.markerText.isNotEmpty())
        s << ", section=\"" << meas.markerText << "\"";
    if (isTarget) {
        s << ", STATUS=TARGET_TO_FILL]";
        return s;
    }

    if (AiTabComposer::isMeasureEmpty(meas)) {
        s << ", STATUS=EMPTY]";
        return s;
    }

    s << ", STATUS=WRITTEN]: ";
    for (size_t bi = 0; bi < meas.beats.size(); ++bi) {
        const auto& b = meas.beats[bi];
        if (bi > 0) s << " | ";
        s << "dur=" << static_cast<int>(b.duration);
        if (b.isDotted) s << ".";
        if (b.tupletNumerator == 3) s << "(3:2)";
        if (b.chordName.isNotEmpty()) s << "[" << b.chordName << "]";
        if (b.downstroke) s << " DOWN";
        if (b.upstroke) s << " UP";

        if (b.isRest || b.notes.empty()) {
            s << " REST";
        } else {
            s << " {";
            for (size_t ni = 0; ni < b.notes.size(); ++ni) {
                const auto& n = b.notes[ni];
                if (ni > 0) s << ", ";
                int midi = track.getMidiNoteFor(n.stringIndex, n.fret);
                s << "s" << n.stringIndex << ":f" << n.fret;
                if (!track.isPercussion)
                    s << "(" << midiNoteToName(midi) << ")";
                if (n.isPalmMute) s << " PM";
                if (n.isDead) s << " X";
                if (n.isHammerOnPullOff) s << " H/P";
                if (n.slideType != SlideType::None) s << " SL";
                if (n.bendType != BendType::None) s << " BEND(" << juce::String(n.bendSemitones, 1) << ")";
                if (n.isVibrato) s << " VIB";
                if (n.harmonicType == HarmonicType::Natural) s << " NH";
                if (n.harmonicType == HarmonicType::Pinch) s << " PH";
                if (n.isLetRing) s << " LR";
                if (n.isGhost) s << " GHOST";
                if (n.isTied) s << " TIE";
            }
            s << "}";
        }
    }
    return s;
}

static Duration parseDurationVar(const juce::var& v) {
    if (v.isInt() || v.isInt64() || v.isDouble()) {
        int d = static_cast<int>(std::round(static_cast<double>(v)));
        switch (d) {
            case 1:  return Duration::Whole;
            case 2:  return Duration::Half;
            case 4:  return Duration::Quarter;
            case 8:  return Duration::Eighth;
            case 16: return Duration::Sixteenth;
            case 32: return Duration::ThirtySecond;
            default: return Duration::Eighth;
        }
    }
    auto s = v.toString().trim().toLowerCase();
    if (s.contains("/"))
        s = s.fromFirstOccurrenceOf("/", false, false).trim();
    if (s == "1" || s.contains("whole")) return Duration::Whole;
    if (s == "2" || s.contains("half")) return Duration::Half;
    if (s == "4" || s.contains("quarter")) return Duration::Quarter;
    if (s == "8" || s.contains("eighth")) return Duration::Eighth;
    if (s == "16" || s.contains("16th") || s.contains("sixteenth")) return Duration::Sixteenth;
    if (s == "32" || s.contains("32nd") || s.contains("thirty")) return Duration::ThirtySecond;
    int d = s.getIntValue();
    if (d == 1) return Duration::Whole;
    if (d == 2) return Duration::Half;
    if (d == 4) return Duration::Quarter;
    if (d == 8) return Duration::Eighth;
    if (d == 16) return Duration::Sixteenth;
    if (d == 32) return Duration::ThirtySecond;
    return Duration::Eighth;
}

static juce::String buildComposerPrompt(const Song& song, const Track& track,
                                        const std::set<int>& targetSet, const AiTabComposer::Options& opts) {
    juce::String prompt;
    prompt << "You are a world-class session guitarist, composer, and Guitar Pro arranger.\n";
    prompt << "Your job is to compose and fill ONLY the specified target measures in an existing guitar/bass tablature, ";
    prompt << "using BOTH the exact structured tab data below AND (if attached) the visual score image.\n\n";

    prompt << "=== SONG & TRACK SPECIFICATION ===\n";
    prompt << "Title: " << (song.title.isNotEmpty() ? song.title : "Untitled") << "\n";
    prompt << "Tempo: " << juce::String(song.tempo, 1) << " BPM\n";
    prompt << "Active Track: " << track.name << (track.isPercussion ? " (Percussion/Drums)" : "") << "\n";
    prompt << "String Count: " << track.getStringCount() << " (fret range: 0.." << track.fretCount << ", capo: " << track.capo << ")\n";
    if (!track.isPercussion) {
        prompt << "Tuning (string 0 = highest pitch, string " << (track.getStringCount() - 1) << " = lowest pitch):\n";
        for (int s = 0; s < track.getStringCount(); ++s) {
            int openMidi = track.stringTuning[static_cast<size_t>(s)] + track.capo;
            prompt << "  string " << s << " = " << midiNoteToName(openMidi) << " (MIDI " << openMidi << ")\n";
        }
    }

    prompt << "\n=== ACTIVE TRACK MEASURES ===\n";
    for (int m = 0; m < static_cast<int>(track.measures.size()); ++m) {
        prompt << serializeMeasureContext(track, m, targetSet.count(m) > 0) << "\n";
    }

    if (opts.includeOtherTracksContext && song.tracks.size() > 1) {
        prompt << "\n=== OTHER TRACKS IN SONG (HARMONIC & RHYTHMIC REFERENCE) ===\n";
        for (size_t ti = 0; ti < song.tracks.size(); ++ti) {
            if (static_cast<int>(ti) == opts.trackIndex) continue;
            const auto& other = song.tracks[ti];
            bool anyWritten = false;
            for (const auto& om : other.measures)
                if (!AiTabComposer::isMeasureEmpty(om)) { anyWritten = true; break; }
            if (!anyWritten) continue;

            prompt << "Track \"" << other.name << "\" (" << other.getStringCount() << " strings):\n";
            for (int m = 0; m < static_cast<int>(other.measures.size()); ++m) {
                bool nearTarget = false;
                for (int tm : targetSet)
                    if (std::abs(tm - m) <= 1) { nearTarget = true; break; }
                if (nearTarget && !AiTabComposer::isMeasureEmpty(other.measures[static_cast<size_t>(m)]))
                    prompt << "  " << serializeMeasureContext(other, m, false) << "\n";
            }
        }
    }

    prompt << "\n=== TARGET MEASURES TO GENERATE (1-BASED NUMBERS) ===\n";
    for (int tm : targetSet) {
        const auto& meas = track.measures[static_cast<size_t>(tm)];
        prompt << "- measureNumber " << (tm + 1)
               << " (timeSig: " << meas.timeSigNumerator << "/" << meas.timeSigDenominator
               << ", EXACT required total duration = " << juce::String(meas.getCapacityInQuarters(), 3) << " quarter notes)\n";
    }

    prompt << "\n=== STYLE & USER DIRECTION ===\n";
    prompt << "Style Preset: " << opts.stylePreset << "\n";
    if (opts.userPrompt.trim().isNotEmpty())
        prompt << "User Instruction: " << opts.userPrompt.trim() << "\n";
    else
        prompt << "User Instruction: Seamlessly connect and continue the surrounding written measures using the exact same key/scale, harmonic movement, rhythmic feel, hand position, and guitar techniques.\n";

    prompt << "\n=== STRICT MUSICAL & MATHEMATICAL RULES ===\n";
    prompt << "1. Infer exact key, scale, chord progression, rhythmic subdivision, and phrasing from surrounding measures.\n";
    prompt << "2. EXACT TIME SIGNATURE CAPACITY: Sum of beat quarter lengths MUST equal each measure's capacity.\n";
    prompt << "3. PLAYABILITY: String indices 0.." << (track.getStringCount() - 1) << ", frets 0.." << track.fretCount << ", max 4-fret chord span.\n";
    prompt << "4. Return ONLY valid JSON (no markdown fences) with this EXACT schema:\n";
    prompt << "{\n"
              "  \"explanation\": \"Short 1-2 sentence Turkish explanation\",\n"
              "  \"measures\": [\n"
              "    { \"measureNumber\": 2, \"beats\": [\n"
              "      { \"duration\": 8, \"dotted\": false, \"triplet\": false, \"rest\": false, \"downstroke\": false, \"upstroke\": false, \"chord\": \"\",\n"
              "        \"notes\": [ { \"string\": 5, \"fret\": 0, \"pm\": false, \"dead\": false, \"hopo\": false, \"slide\": false, \"bend\": 0, \"vibrato\": false, \"harmonic\": \"\", \"letring\": false, \"ghost\": false, \"tie\": false } ]\n"
              "      } ] }\n"
              "  ]\n}\n";
    return prompt;
}

static bool parseJsonMeasuresToResult(const juce::String& rawText, const Track& track,
                                      const std::set<int>& targetSet, AiTabComposer::Result& res) {
    juce::String jsonText = rawText.trim();
    if (jsonText.startsWith("```")) {
        jsonText = jsonText.fromFirstOccurrenceOf("\n", false, false);
        if (jsonText.endsWith("```"))
            jsonText = jsonText.upToLastOccurrenceOf("```", false, false).trim();
    }
    int firstBrace = jsonText.indexOfChar('{');
    int lastBrace = jsonText.lastIndexOfChar('}');
    if (firstBrace >= 0 && lastBrace > firstBrace)
        jsonText = jsonText.substring(firstBrace, lastBrace + 1);

    auto parsed = juce::JSON::parse(jsonText);
    auto* rootObj = parsed.getDynamicObject();
    if (!rootObj) {
        res.errorMessage = "AI JSON yaniti ayristirilamadi. Lutfen tekrar deneyin.";
        return false;
    }

    res.musicalExplanation = rootObj->getProperty("explanation").toString().trim();
    auto* mArr = rootObj->getProperty("measures").getArray();
    if (!mArr || mArr->isEmpty()) {
        res.errorMessage = "AI yanitinda doldurulmus olcu bulunamadi.";
        return false;
    }

    // Detect if model mistakenly emitted 1-based guitar strings (1..numStrings with zero 0s and a max == numStrings)
    int minRawStr = 999, maxRawStr = -1;
    for (const auto& mv : *mArr) {
        auto* mo = mv.getDynamicObject();
        if (!mo) continue;
        if (auto* bArr = mo->getProperty("beats").getArray()) {
            for (const auto& bv : *bArr) {
                auto* bo = bv.getDynamicObject();
                if (!bo) continue;
                if (auto* nArr = bo->getProperty("notes").getArray()) {
                    for (const auto& nv : *nArr) {
                        if (auto* no = nv.getDynamicObject()) {
                            int sRaw = static_cast<int>(no->getProperty("string"));
                            minRawStr = std::min(minRawStr, sRaw);
                            maxRawStr = std::max(maxRawStr, sRaw);
                        }
                    }
                }
            }
        }
    }
    const int stringOffset = (minRawStr >= 1 && maxRawStr == track.getStringCount()) ? -1 : 0;

    std::vector<int> orderedTargets(targetSet.begin(), targetSet.end());
    int fallbackIdx = 0;

    for (const auto& mv : *mArr) {
        auto* mo = mv.getDynamicObject();
        if (!mo) continue;

        int mNum1Based = static_cast<int>(mo->getProperty("measureNumber"));
        int mIdx = mNum1Based - 1;
        if (targetSet.count(mIdx) == 0) {
            if (fallbackIdx < static_cast<int>(orderedTargets.size()))
                mIdx = orderedTargets[static_cast<size_t>(fallbackIdx)];
            else
                continue;
        }
        fallbackIdx++;

        const auto& origMeas = track.measures[static_cast<size_t>(mIdx)];
        Measure generated;
        generated.timeSigNumerator = origMeas.timeSigNumerator;
        generated.timeSigDenominator = origMeas.timeSigDenominator;
        generated.tempoOverride = origMeas.tempoOverride;
        generated.markerText = origMeas.markerText;

        if (auto* bArr = mo->getProperty("beats").getArray()) {
            for (const auto& bv : *bArr) {
                auto* bo = bv.getDynamicObject();
                if (!bo) continue;

                Beat beat;
                beat.duration = parseDurationVar(bo->getProperty("duration"));
                beat.isDotted = static_cast<bool>(bo->getProperty("dotted"));
                if (static_cast<bool>(bo->getProperty("triplet"))) {
                    beat.tupletNumerator = 3;
                    beat.tupletDenominator = 2;
                }
                beat.isRest = static_cast<bool>(bo->getProperty("rest"));
                beat.downstroke = static_cast<bool>(bo->getProperty("downstroke"));
                beat.upstroke = static_cast<bool>(bo->getProperty("upstroke"));
                if (beat.downstroke && beat.upstroke)
                    beat.upstroke = false;
                if (bo->hasProperty("strumDuration")) {
                    int sd = static_cast<int>(bo->getProperty("strumDuration"));
                    if (sd >= 4 && sd <= 128)
                        beat.strumDuration = sd;
                }
                beat.chordName = bo->getProperty("chord").toString().trim();

                if (auto* nArr = bo->getProperty("notes").getArray()) {
                    for (const auto& nv : *nArr) {
                        auto* no = nv.getDynamicObject();
                        if (!no) continue;

                        int sIdx = std::clamp(static_cast<int>(no->getProperty("string")) + stringOffset,
                                              0, track.getStringCount() - 1);
                        int fret = std::clamp(static_cast<int>(no->getProperty("fret")), 0, track.fretCount);
                        auto& note = beat.setNote(sIdx, fret);
                        note.isPalmMute = static_cast<bool>(no->getProperty("pm"));
                        note.isDead = static_cast<bool>(no->getProperty("dead"));
                        note.isHammerOnPullOff = static_cast<bool>(no->getProperty("hopo"));
                        if (static_cast<bool>(no->getProperty("slide")))
                            note.slideType = SlideType::LegatoSlide;
                        float bend = static_cast<float>(no->getProperty("bend"));
                        if (bend > 0.25f) {
                            note.bendType = BendType::Bend;
                            note.bendSemitones = std::clamp(bend, 0.5f, 3.0f);
                        }
                        note.isVibrato = static_cast<bool>(no->getProperty("vibrato"));
                        auto harmStr = no->getProperty("harmonic").toString().toLowerCase();
                        if (harmStr == "pinch" || harmStr == "ph")
                            note.harmonicType = HarmonicType::Pinch;
                        else if (harmStr == "natural" || harmStr == "nh" || harmStr == "true")
                            note.harmonicType = HarmonicType::Natural;
                        note.isLetRing = static_cast<bool>(no->getProperty("letring"));
                        note.isGhost = static_cast<bool>(no->getProperty("ghost"));
                        note.isTied = static_cast<bool>(no->getProperty("tie"));
                    }
                }

                if (beat.notes.empty())
                    beat.isRest = true;
                generated.beats.push_back(std::move(beat));
            }
        }

        generated.normalizeToCapacity();
        for (const auto& b : generated.beats)
            res.totalNotesGenerated += static_cast<int>(b.notes.size());

        res.filledMeasures.emplace_back(mIdx, std::move(generated));
    }

    if (res.filledMeasures.empty()) {
        res.errorMessage = "Hedef olculer icin gecerli nota verisi uretilemedi.";
        return false;
    }
    res.success = true;
    return true;
}

// ============================================================================
// 100% FREE OFFLINE SMART MUSIC-THEORY GUITAR COMPOSER
// Analyzes written measures & companion tracks -> Key/Scale/Style/Groove/Voice-Leading
// ============================================================================
namespace offline_composer {

struct ScaleTemplate {
    const char* name;
    bool isMinorFamily;
    std::vector<int> intervals; // Pitch classes relative to root (0..11)
};

static const ScaleTemplate kScales[] = {
    { "Dogal Minor (Aeolian)", true,  { 0, 2, 3, 5, 7, 8, 10 } },
    { "Major (Ionian)",        false, { 0, 2, 4, 5, 7, 9, 11 } },
    { "Minor Pentatonik",      true,  { 0, 3, 5, 7, 10 } },
    { "Dorian",                true,  { 0, 2, 3, 5, 7, 9, 10 } },
    { "Harmonik Minor",        true,  { 0, 2, 3, 5, 7, 8, 11 } },
    { "Phrygian",              true,  { 0, 1, 3, 5, 7, 8, 10 } }
};

static const char* kPcNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

enum class StyleKind {
    RockMetalRiff,
    MelodicLead,
    CleanArpeggio,
    FunkGroove,
    AcousticFingerpick,
    BassGroove
};

struct SongProfile {
    int rootPc = 4; // E
    int scaleIdx = 0; // Natural Minor
    std::vector<int> scaleIntervals { 0, 2, 3, 5, 7, 8, 10 };
    bool isMinor = true;
    int anchorFret = 5;
    int minUsedFret = 0;
    int maxUsedFret = 12;
    int minUsedStr = 0;
    int maxUsedStr = 5;
    int lowStringIdx = 5;
    int highStringIdx = 0;
    double palmMuteRatio = 0.0;
    double chordRatio = 0.0;
    double letRingRatio = 0.0;
    double leadTechRatio = 0.0; // bend + hopo + slide + vibrato
    double deadRatio = 0.0;
    Duration dominantDur = Duration::Eighth;
    StyleKind style = StyleKind::RockMetalRiff;
    bool styleIsAuto = true;
};

static SongProfile analyzeSong(const Song& song, const Track& track, const AiTabComposer::Options& opts) {
    SongProfile prof;
    const int numStrings = std::max(1, track.getStringCount());
    prof.lowStringIdx = numStrings - 1;
    prof.highStringIdx = 0;
    prof.minUsedStr = numStrings - 1;
    prof.maxUsedStr = 0;
    prof.minUsedFret = track.fretCount;
    prof.maxUsedFret = 0;

    std::array<double, 12> pcWeights {};
    std::array<double, 12> bassWeights {};
    double fretSum = 0.0;
    int fretCount = 0;
    int totalNotes = 0;
    int totalAudibleBeats = 0;
    int chordBeats = 0;
    int pmNotes = 0;
    int lrNotes = 0;
    int leadTechNotes = 0;
    int deadNotes = 0;
    std::array<int, 6> durHist {}; // 1,2,4,8,16,32

    auto accumulateTrack = [&](const Track& tr, double trackWeight, bool isActive) {
        if (tr.isPercussion) return;
        for (const auto& m : tr.measures) {
            double beatPos = 0.0;
            for (const auto& b : m.beats) {
                double len = b.getQuarterLength();
                if (!b.isRest && !b.notes.empty()) {
                    double accentW = (beatPos < 0.05) ? 2.2 : ((std::fmod(beatPos, 1.0) < 0.05) ? 1.4 : 1.0);
                    if (isActive) {
                        totalAudibleBeats++;
                        if (b.notes.size() >= 2) chordBeats++;
                        int dIdx = (b.duration == Duration::Whole) ? 0
                                 : (b.duration == Duration::Half) ? 1
                                 : (b.duration == Duration::Quarter) ? 2
                                 : (b.duration == Duration::Eighth) ? 3
                                 : (b.duration == Duration::Sixteenth) ? 4 : 5;
                        durHist[static_cast<size_t>(dIdx)]++;
                    }
                    int lowestMidi = 999;
                    for (const auto& n : b.notes) {
                        int midi = tr.getMidiNoteFor(n.stringIndex, n.fret);
                        int pc = ((midi % 12) + 12) % 12;
                        double w = trackWeight * accentW * std::clamp(len, 0.25, 2.0);
                        pcWeights[static_cast<size_t>(pc)] += w;
                        if (midi < lowestMidi) lowestMidi = midi;
                        if (isActive) {
                            totalNotes++;
                            prof.minUsedStr = std::min(prof.minUsedStr, n.stringIndex);
                            prof.maxUsedStr = std::max(prof.maxUsedStr, n.stringIndex);
                            prof.minUsedFret = std::min(prof.minUsedFret, n.fret);
                            prof.maxUsedFret = std::max(prof.maxUsedFret, n.fret);
                            if (n.fret > 0) { fretSum += n.fret; fretCount++; }
                            if (n.isPalmMute) pmNotes++;
                            if (n.isLetRing) lrNotes++;
                            if (n.isDead) deadNotes++;
                            if (n.isHammerOnPullOff || n.slideType != SlideType::None ||
                                n.bendType != BendType::None || n.isVibrato)
                                leadTechNotes++;
                        }
                    }
                    if (lowestMidi < 999) {
                        int bpc = ((lowestMidi % 12) + 12) % 12;
                        bassWeights[static_cast<size_t>(bpc)] += trackWeight * accentW * 1.6;
                    }
                }
                beatPos += len;
            }
        }
    };

    accumulateTrack(track, 1.0, true);
    if (opts.includeOtherTracksContext) {
        for (size_t i = 0; i < song.tracks.size(); ++i) {
            if (static_cast<int>(i) == opts.trackIndex) continue;
            accumulateTrack(song.tracks[i], 0.75, false);
        }
    }

    // Determine best Key + Scale
    double totalWeight = 0.0;
    for (double w : pcWeights) totalWeight += w;

    if (totalWeight > 0.01) {
        double bestScore = -1e9;
        for (int r = 0; r < 12; ++r) {
            for (int si = 0; si < static_cast<int>(std::size(kScales)); ++si) {
                const auto& sc = kScales[si];
                std::array<bool, 12> inScale {};
                for (int iv : sc.intervals)
                    inScale[static_cast<size_t>((r + iv) % 12)] = true;

                double inSum = 0.0, outSum = 0.0;
                for (int pc = 0; pc < 12; ++pc) {
                    if (inScale[static_cast<size_t>(pc)]) inSum += pcWeights[static_cast<size_t>(pc)];
                    else outSum += pcWeights[static_cast<size_t>(pc)];
                }
                double rootBonus = bassWeights[static_cast<size_t>(r)] * 0.65
                                 + pcWeights[static_cast<size_t>(r)] * 0.35
                                 + pcWeights[static_cast<size_t>((r + 7) % 12)] * 0.18;
                // Slightly prefer full 7-note scales over pentatonic when notes fit
                double sizeAdj = (sc.intervals.size() == 7) ? 0.08 * totalWeight : 0.0;
                double score = inSum - outSum * 2.1 + rootBonus + sizeAdj;
                if (score > bestScore) {
                    bestScore = score;
                    prof.rootPc = r;
                    prof.scaleIdx = si;
                    prof.scaleIntervals = sc.intervals;
                    prof.isMinor = sc.isMinorFamily;
                }
            }
        }
    } else if (!track.stringTuning.empty()) {
        // Empty track -> default to lowest open string minor!
        prof.rootPc = ((track.stringTuning.back() + track.capo) % 12 + 12) % 12;
        prof.scaleIdx = 0;
        prof.scaleIntervals = kScales[0].intervals;
        prof.isMinor = true;
    }

    if (totalNotes == 0) {
        prof.minUsedStr = 0;
        prof.maxUsedStr = numStrings - 1;
        prof.minUsedFret = 0;
        prof.maxUsedFret = std::min(12, track.fretCount);
    }

    if (fretCount > 0)
        prof.anchorFret = std::clamp(static_cast<int>(std::round(fretSum / fretCount)), 2, std::max(2, track.fretCount - 5));
    else
        prof.anchorFret = 5;

    if (totalNotes > 0) {
        prof.palmMuteRatio = static_cast<double>(pmNotes) / totalNotes;
        prof.letRingRatio = static_cast<double>(lrNotes) / totalNotes;
        prof.leadTechRatio = static_cast<double>(leadTechNotes) / totalNotes;
        prof.deadRatio = static_cast<double>(deadNotes) / totalNotes;
    }
    if (totalAudibleBeats > 0)
        prof.chordRatio = static_cast<double>(chordBeats) / totalAudibleBeats;

    int bestDurIdx = 3; // Eighth default
    int bestDurCnt = -1;
    for (int i = 0; i < 6; ++i) {
        if (durHist[static_cast<size_t>(i)] > bestDurCnt) {
            bestDurCnt = durHist[static_cast<size_t>(i)];
            bestDurIdx = i;
        }
    }
    static const Duration durMap[6] = {
        Duration::Whole, Duration::Half, Duration::Quarter,
        Duration::Eighth, Duration::Sixteenth, Duration::ThirtySecond
    };
    if (bestDurCnt > 0)
        prof.dominantDur = durMap[bestDurIdx];

    // Resolve Style Preset (or auto-detect from user prompt + written track)
    auto styleStr = opts.stylePreset.toLowerCase();
    auto userStr = opts.userPrompt.toLowerCase();
    prof.styleIsAuto = false;
    if (styleStr.contains("bas") || track.clef == ClefType::Bass || numStrings == 4 || userStr.contains("bas")) {
        prof.style = StyleKind::BassGroove;
    } else if (styleStr.contains("solo") || styleStr.contains("lead") || userStr.contains("solo") || userStr.contains("melodi")) {
        prof.style = StyleKind::MelodicLead;
    } else if (styleStr.contains("arpej") || styleStr.contains("akor") || userStr.contains("arpej") || userStr.contains("akor")) {
        prof.style = StyleKind::CleanArpeggio;
    } else if (styleStr.contains("funk") || userStr.contains("funk") || userStr.contains("groove")) {
        prof.style = StyleKind::FunkGroove;
    } else if (styleStr.contains("akustik") || styleStr.contains("finger") || userStr.contains("finger") || userStr.contains("akustik")) {
        prof.style = StyleKind::AcousticFingerpick;
    } else if (styleStr.contains("rock") || styleStr.contains("metal") || userStr.contains("riff") || userStr.contains("metal") || userStr.contains("palm")) {
        prof.style = StyleKind::RockMetalRiff;
    } else {
        prof.styleIsAuto = true;
        // Auto-detect from written notes!
        if (prof.deadRatio > 0.22) prof.style = StyleKind::FunkGroove;
        else if (prof.letRingRatio > 0.30) prof.style = StyleKind::CleanArpeggio;
        else if (prof.leadTechRatio > 0.25 && prof.chordRatio < 0.28) prof.style = StyleKind::MelodicLead;
        else prof.style = StyleKind::RockMetalRiff;
    }

    return prof;
}

// Finds nearest playable (string, fret) for a desired MIDI pitch near preferredFret and within [minStr..maxStr]
static bool findPlayablePos(const Track& track, int midiPitch, int preferredFret,
                            int minStr, int maxStr, int& outStr, int& outFret) {
    int bestCost = 999999;
    bool found = false;
    int s0 = std::clamp(minStr, 0, track.getStringCount() - 1);
    int s1 = std::clamp(maxStr, s0, track.getStringCount() - 1);
    for (int s = s0; s <= s1; ++s) {
        int openM = track.stringTuning[static_cast<size_t>(s)] + track.capo;
        int f = midiPitch - openM;
        if (f < 0 || f > track.fretCount) continue;
        int dist = (f == 0) ? std::min(3, std::abs(preferredFret)) : std::abs(f - preferredFret);
        int cost = dist * 10 + (f > 17 ? 12 : 0);
        if (cost < bestCost) {
            bestCost = cost;
            outStr = s;
            outFret = f;
            found = true;
        }
    }
    return found;
}

// Build sorted list of all scale MIDI notes in playable range for [minStr..maxStr]
static std::vector<int> buildScalePitches(const Track& track, const SongProfile& prof, int minStr, int maxStr, int minFret, int maxFret) {
    int s0 = std::clamp(minStr, 0, track.getStringCount() - 1);
    int s1 = std::clamp(maxStr, s0, track.getStringCount() - 1);
    int lowMidi = track.stringTuning[static_cast<size_t>(s1)] + track.capo + std::max(0, minFret);
    int highMidi = track.stringTuning[static_cast<size_t>(s0)] + track.capo + std::min(track.fretCount, maxFret);

    std::array<bool, 12> inScale {};
    for (int iv : prof.scaleIntervals)
        inScale[static_cast<size_t>((prof.rootPc + iv) % 12)] = true;

    std::vector<int> pitches;
    for (int m = lowMidi; m <= highMidi; ++m) {
        if (inScale[static_cast<size_t>(((m % 12) + 12) % 12)])
            pitches.push_back(m);
    }
    return pitches;
}

static int findClosestIndex(const std::vector<int>& arr, int targetMidi) {
    if (arr.empty()) return 0;
    int best = 0;
    int bestDist = 9999;
    for (size_t i = 0; i < arr.size(); ++i) {
        int d = std::abs(arr[i] - targetMidi);
        if (d < bestDist) { bestDist = d; best = static_cast<int>(i); }
    }
    return best;
}

static int findMeasureRootMidi(const Song& song, int activeTrackIdx, int mIdx, int fallbackRootPc, int baseOctaveMidi) {
    // Check companion tracks first (especially Bass or Rhythm) during measure mIdx!
    for (size_t ti = 0; ti < song.tracks.size(); ++ti) {
        if (static_cast<int>(ti) == activeTrackIdx) continue;
        const auto& other = song.tracks[ti];
        if (other.isPercussion || mIdx >= static_cast<int>(other.measures.size())) continue;
        const auto& om = other.measures[static_cast<size_t>(mIdx)];
        for (const auto& b : om.beats) {
            if (!b.isRest && !b.notes.empty()) {
                int lowM = 999;
                for (const auto& n : b.notes)
                    lowM = std::min(lowM, other.getMidiNoteFor(n.stringIndex, n.fret));
                if (lowM < 999) {
                    int pc = ((lowM % 12) + 12) % 12;
                    int target = baseOctaveMidi + ((pc - (baseOctaveMidi % 12) + 12) % 12);
                    return target;
                }
            }
        }
    }
    return baseOctaveMidi + ((fallbackRootPc - (baseOctaveMidi % 12) + 12) % 12);
}

static void addPowerChord(Beat& beat, const Track& track, int rootMidi, int preferredFret) {
    const int numStr = track.getStringCount();
    int rStr = numStr - 1, rFret = 0;
    if (!findPlayablePos(track, rootMidi, preferredFret, std::max(0, numStr - 3), numStr - 1, rStr, rFret))
        return;

    beat.setNote(rStr, rFret);
    // Add perfect 5th on string above (rStr - 1)
    if (rStr - 1 >= 0) {
        int fifthFret = (rootMidi + 7) - (track.stringTuning[static_cast<size_t>(rStr - 1)] + track.capo);
        if (fifthFret >= 0 && fifthFret <= track.fretCount && std::abs(fifthFret - rFret) <= 3)
            beat.setNote(rStr - 1, fifthFret);
    }
    // Add octave on string rStr - 2 if ergonomic
    if (rStr - 2 >= 0) {
        int octFret = (rootMidi + 12) - (track.stringTuning[static_cast<size_t>(rStr - 2)] + track.capo);
        if (octFret >= 0 && octFret <= track.fretCount && std::abs(octFret - rFret) <= 3)
            beat.setNote(rStr - 2, octFret);
    }
}

// Build ergonomic triad/sus chord voicing on 4..5 strings
static std::vector<std::pair<int, int>> buildGuitarChordVoicing(const Track& track, int rootPc, bool minorChord, int preferredFret) {
    const int numStr = track.getStringCount();
    int thirdIv = minorChord ? 3 : 4;
    std::array<int, 3> chordPcs = { rootPc, (rootPc + thirdIv) % 12, (rootPc + 7) % 12 };

    // Anchor bass note on low strings (numStr-1 or numStr-2)
    int bestAnchorStr = numStr - 1;
    int bestAnchorFret = 0;
    int bestDist = 999;
    for (int s = std::max(0, numStr - 2); s < numStr; ++s) {
        int openPc = ((track.stringTuning[static_cast<size_t>(s)] + track.capo) % 12 + 12) % 12;
        int f = (rootPc - openPc + 12) % 12;
        if (f > track.fretCount) continue;
        int d = std::abs(f - preferredFret);
        if (d < bestDist) { bestDist = d; bestAnchorStr = s; bestAnchorFret = f; }
    }

    std::vector<std::pair<int, int>> voicing;
    voicing.emplace_back(bestAnchorStr, bestAnchorFret);
    int anchorLowFret = std::max(0, bestAnchorFret - 1);
    int anchorHighFret = std::min(track.fretCount, bestAnchorFret + 3);

    for (int s = bestAnchorStr - 1; s >= 0; --s) {
        int openPc = ((track.stringTuning[static_cast<size_t>(s)] + track.capo) % 12 + 12) % 12;
        int chosenFret = -1;
        int bestFDist = 999;
        for (int pc : chordPcs) {
            for (int oct = 0; oct <= 1; ++oct) {
                int f = ((pc - openPc + 12) % 12) + oct * 12;
                if (f > track.fretCount) continue;
                bool inSpan = (f == 0 && bestAnchorFret <= 3) || (f >= anchorLowFret && f <= anchorHighFret);
                if (!inSpan) continue;
                int d = std::abs(f - bestAnchorFret);
                if (d < bestFDist) { bestFDist = d; chosenFret = f; }
            }
        }
        if (chosenFret >= 0)
            voicing.emplace_back(s, chosenFret);
    }
    return voicing;
}

static const Measure* findNearestReferenceMeasure(const Track& track, int mIdx, double targetCapQ, const std::set<int>& targetSet) {
    // Prefer closest written measure BEFORE mIdx with matching capacity, then AFTER, then any written measure
    const Measure* bestMatch = nullptr;
    int bestDist = 999999;
    for (int i = 0; i < static_cast<int>(track.measures.size()); ++i) {
        if (targetSet.count(i) > 0) continue;
        const auto& cand = track.measures[static_cast<size_t>(i)];
        if (AiTabComposer::isMeasureEmpty(cand)) continue;
        bool capMatch = std::abs(cand.getCapacityInQuarters() - targetCapQ) < 0.05;
        int dist = std::abs(i - mIdx) * 2 + (i > mIdx ? 1 : 0) + (capMatch ? 0 : 1000);
        if (dist < bestDist) {
            bestDist = dist;
            bestMatch = &cand;
        }
    }
    return bestMatch;
}

static int getMeasureRootPc(const Track& track, const Measure& meas, int fallbackPc) {
    for (const auto& b : meas.beats) {
        if (!b.isRest && !b.notes.empty()) {
            int lowM = 999;
            for (const auto& n : b.notes)
                lowM = std::min(lowM, track.getMidiNoteFor(n.stringIndex, n.fret));
            if (lowM < 999)
                return ((lowM % 12) + 12) % 12;
        }
    }
    return fallbackPc;
}

// Builds a coherent, musical rhythm grid (2-beat rhythmic cells rather than erratic random durations)
static std::vector<Duration> buildCoherentRhythmGrid(double capQ, int timeSigDen, StyleKind style,
                                                     double creativity, std::mt19937& rng) {
    std::vector<Duration> grid;
    std::uniform_int_distribution<int> pickCell(0, 3);

    if (timeSigDen == 8) {
        // Compound / 8th-based meters (6/8, 7/8, 5/8, 9/8, 12/8): crisp 8th-note groove
        double rem = capQ;
        while (rem >= 0.5 - 1e-4) {
            if (style == StyleKind::MelodicLead && rem >= 1.0 - 1e-4 && pickCell(rng) == 0) {
                grid.push_back(Duration::Quarter);
                rem -= 1.0;
            } else {
                grid.push_back(Duration::Eighth);
                rem -= 0.5;
            }
        }
        while (rem >= 0.25 - 1e-4) { grid.push_back(Duration::Sixteenth); rem -= 0.25; }
        return grid;
    }

    // 2-beat (2.0 quarter) musical cells for clean phrasing in 4/4, 3/4, 2/4, 5/4, 7/4
    static const std::vector<Duration> rockCells[4] = {
        { Duration::Eighth, Duration::Eighth, Duration::Eighth, Duration::Eighth },
        { Duration::Quarter, Duration::Eighth, Duration::Eighth },
        { Duration::Eighth, Duration::Eighth, Duration::Quarter },
        { Duration::Eighth, Duration::Sixteenth, Duration::Sixteenth, Duration::Eighth, Duration::Eighth }
    };
    static const std::vector<Duration> leadCells[4] = {
        { Duration::Quarter, Duration::Eighth, Duration::Eighth },
        { Duration::Eighth, Duration::Eighth, Duration::Eighth, Duration::Eighth },
        { Duration::Eighth, Duration::Eighth, Duration::Quarter },
        { Duration::Quarter, Duration::Quarter }
    };
    static const std::vector<Duration> bassCells[4] = {
        { Duration::Quarter, Duration::Quarter },
        { Duration::Quarter, Duration::Eighth, Duration::Eighth },
        { Duration::Eighth, Duration::Eighth, Duration::Quarter },
        { Duration::Eighth, Duration::Eighth, Duration::Eighth, Duration::Eighth }
    };
    static const std::vector<Duration> funkCells[4] = {
        { Duration::Sixteenth, Duration::Sixteenth, Duration::Eighth, Duration::Sixteenth, Duration::Sixteenth, Duration::Eighth },
        { Duration::Eighth, Duration::Sixteenth, Duration::Sixteenth, Duration::Eighth, Duration::Eighth },
        { Duration::Sixteenth, Duration::Sixteenth, Duration::Sixteenth, Duration::Sixteenth, Duration::Eighth, Duration::Eighth },
        { Duration::Eighth, Duration::Eighth, Duration::Sixteenth, Duration::Sixteenth, Duration::Eighth }
    };

    double rem = capQ;
    int primaryCell = pickCell(rng);
    int cellNum = 0;
    while (rem >= 2.0 - 1e-4) {
        int cIdx = (cellNum % 2 == 0 || creativity < 0.45) ? primaryCell : pickCell(rng);
        const std::vector<Duration>* cell = &rockCells[cIdx];
        if (style == StyleKind::MelodicLead) cell = &leadCells[cIdx];
        else if (style == StyleKind::BassGroove) cell = &bassCells[cIdx];
        else if (style == StyleKind::FunkGroove) cell = &funkCells[cIdx];
        else if (style == StyleKind::CleanArpeggio || style == StyleKind::AcousticFingerpick) cell = &rockCells[0];

        for (auto d : *cell) {
            grid.push_back(d);
            rem -= 4.0 / static_cast<double>(d);
        }
        cellNum++;
    }
    while (rem >= 1.0 - 1e-4) {
        if (style == StyleKind::CleanArpeggio || style == StyleKind::AcousticFingerpick || style == StyleKind::RockMetalRiff) {
            grid.push_back(Duration::Eighth);
            grid.push_back(Duration::Eighth);
        } else {
            grid.push_back(Duration::Quarter);
        }
        rem -= 1.0;
    }
    while (rem >= 0.5 - 1e-4) { grid.push_back(Duration::Eighth); rem -= 0.5; }
    while (rem >= 0.25 - 1e-4) { grid.push_back(Duration::Sixteenth); rem -= 0.25; }
    return grid;
}

static int findScaleDegreeIndex(const std::vector<int>& scaleIntervals, int rootPc, int targetPc) {
    int rel = ((targetPc - rootPc) % 12 + 12) % 12;
    int bestIdx = 0;
    int bestDist = 99;
    for (size_t i = 0; i < scaleIntervals.size(); ++i) {
        int d = std::abs(scaleIntervals[i] - rel);
        d = std::min(d, 12 - d);
        if (d < bestDist) { bestDist = d; bestIdx = static_cast<int>(i); }
    }
    return bestIdx;
}

static Measure composeSingleMeasure(const Song& song, const Track& track, const SongProfile& prof,
                                    const Measure* refMeas,
                                    int mIdx, int seqPosInGap, int gapLen,
                                    int prevEndingMidi, int nextStartMidi,
                                    int prevBarRootPc, int nextBarRootPc,
                                    int activeTrackIdx, double creativity, std::mt19937& rng) {
    const auto& orig = track.measures[static_cast<size_t>(mIdx)];
    Measure meas;
    meas.timeSigNumerator = orig.timeSigNumerator;
    meas.timeSigDenominator = orig.timeSigDenominator;
    meas.tempoOverride = orig.tempoOverride;
    meas.markerText = orig.markerText;

    const double capQ = meas.getCapacityInQuarters();
    const int numStr = track.getStringCount();
    const int lowOpenMidi = track.stringTuning[static_cast<size_t>(numStr - 1)] + track.capo;
    const auto& sc = prof.scaleIntervals;
    const int scSize = std::max(1, static_cast<int>(sc.size()));
    const bool isLastGapBar = (seqPosInGap == gapLen - 1);

    // Choose a musically purposeful harmonic degree that bridges prevBarRootPc -> nextBarRootPc!
    int prevDeg = findScaleDegreeIndex(sc, prof.rootPc, prevBarRootPc);
    int nextDeg = findScaleDegreeIndex(sc, prof.rootPc, nextBarRootPc);
    int chosenDeg = 0;
    if (gapLen == 1) {
        if (prevDeg != nextDeg) {
            // Passing diatonic chord halfway or dominant leading into nextDeg
            chosenDeg = (nextDeg + scSize - 1) % scSize;
            if (chosenDeg == prevDeg) chosenDeg = (prevDeg + 2) % scSize;
        } else {
            // 1-bar turnaround away from tonic and right back!
            static const int turnMinor[] = { 4, 5, 3, 6 }; // v/V, VI, iv, VII
            static const int turnMajor[] = { 4, 3, 5, 1 }; // V, IV, vi, ii
            int pick = static_cast<int>(rng() % 4);
            chosenDeg = (prof.isMinor ? turnMinor[pick] : turnMajor[pick]) % scSize;
        }
    } else {
        if (isLastGapBar) {
            // Resolve via dominant / subtonic straight into nextDeg
            int leadDeg = prof.isMinor ? (scSize - 1) : 4;
            chosenDeg = (nextDeg == 0) ? (leadDeg % scSize) : ((nextDeg + 4) % scSize);
        } else {
            static const int minorBridge[] = { 5, 3, 6, 4 }; // VI - iv - VII - v
            static const int majorBridge[] = { 3, 5, 1, 4 }; // IV - vi - ii - V
            chosenDeg = (prof.isMinor ? minorBridge[seqPosInGap % 4] : majorBridge[seqPosInGap % 4]) % scSize;
        }
    }

    int progPc = (prof.rootPc + sc[static_cast<size_t>(chosenDeg)]) % 12;
    int localRootMidi = findMeasureRootMidi(song, activeTrackIdx, mIdx, progPc, lowOpenMidi);
    int localRootPc = ((localRootMidi % 12) + 12) % 12;
    int localDeg = findScaleDegreeIndex(sc, prof.rootPc, localRootPc);
    bool localMinor = prof.isMinor
        ? (localDeg == 0 || localDeg == 3 || localDeg == 4)
        : (localDeg == 1 || localDeg == 2 || localDeg == 5);
    juce::String chordTag = juce::String(kPcNames[localRootPc]) + (localMinor ? "m" : "");

    auto randInt = [&](int lo, int hi) {
        if (hi <= lo) return lo;
        std::uniform_int_distribution<int> d(lo, hi);
        return d(rng);
    };
    auto randProb = [&](double p) {
        std::uniform_real_distribution<double> d(0.0, 1.0);
        return d(rng) < p;
    };

    // Active guitar string/fret neighborhood inferred from written notes
    int strMin = std::clamp(prof.minUsedStr, 0, numStr - 1);
    int strMax = std::clamp(prof.maxUsedStr, strMin, numStr - 1);
    if (strMax - strMin < 2 && numStr >= 3) {
        strMin = std::max(0, strMin - 1);
        strMax = std::min(numStr - 1, strMax + 1);
    }
    int fretMin = std::max(0, prof.minUsedFret - 2);
    int fretMax = std::min(track.fretCount, std::max(prof.maxUsedFret + 3, prof.anchorFret + 4));

    auto activeScalePitches = buildScalePitches(track, prof, strMin, strMax, fretMin, fretMax);
    if (activeScalePitches.size() < 5)
        activeScalePitches = buildScalePitches(track, prof, 0, numStr - 1, 0, std::min(15, track.fretCount));

    // Chord tones (Root, 3rd, 5th) for strong-beat harmonic anchoring!
    std::array<bool, 12> isChordTone {};
    isChordTone[static_cast<size_t>(localRootPc)] = true;
    isChordTone[static_cast<size_t>((localRootPc + (localMinor ? 3 : 4)) % 12)] = true;
    isChordTone[static_cast<size_t>((localRootPc + 7) % 12)] = true;

    auto snapToChordToneIdx = [&](int scaleIdx) -> int {
        if (activeScalePitches.empty()) return 0;
        int best = std::clamp(scaleIdx, 0, static_cast<int>(activeScalePitches.size()) - 1);
        for (int radius = 0; radius <= 3; ++radius) {
            for (int dir : { 0, 1, -1 }) {
                if (radius == 0 && dir != 0) continue;
                int c = best + dir * radius;
                if (c >= 0 && c < static_cast<int>(activeScalePitches.size())) {
                    int pc = ((activeScalePitches[static_cast<size_t>(c)] % 12) + 12) % 12;
                    if (isChordTone[static_cast<size_t>(pc)])
                        return c;
                }
            }
        }
        return best;
    };

    // ========================================================================
    // MODE A: MOTIF-FAITHFUL CONTINUATION (Clones rhythm, texture & contour
    // from the nearest written measure with matching capacity, transposed cleanly
    // in-scale onto the bridge chord + smooth turnaround into next measure!)
    // ========================================================================
    bool canCloneMotif = (refMeas != nullptr && prof.styleIsAuto &&
                          !refMeas->beats.empty() &&
                          std::abs(refMeas->getCapacityInQuarters() - capQ) < 0.05 &&
                          !activeScalePitches.empty());

    if (canCloneMotif) {
        const auto& refBeats = refMeas->beats;
        const int nBeats = static_cast<int>(refBeats.size());

        // Extract reference bar's pitch contour in scale steps
        int refRootPc = getMeasureRootPc(track, *refMeas, prof.rootPc);
        int refDeg = findScaleDegreeIndex(sc, prof.rootPc, refRootPc);
        int degShift = localDeg - refDeg;
        // Keep transposition comfortable (-3..+4 scale steps)
        while (degShift > 4) degShift -= scSize;
        while (degShift < -3) degShift += scSize;
        if (degShift == 0 && creativity > 0.35)
            degShift = randProb(0.5) ? 2 : -2;

        // Determine smooth turnaround zone on last 2 beats (or final 1.0 quarter) of last gap bar
        int turnaroundStart = nBeats;
        if (isLastGapBar && nextStartMidi > 0 && nBeats >= 3) {
            double tailQ = 0.0;
            for (int k = nBeats - 1; k >= 1; --k) {
                tailQ += refBeats[static_cast<size_t>(k)].getQuarterLength();
                turnaroundStart = k;
                if (tailQ >= 1.0 - 1e-4) break;
            }
            turnaroundStart = std::max(1, turnaroundStart);
        }

        int targetNextIdx = (nextStartMidi > 0) ? findClosestIndex(activeScalePitches, nextStartMidi)
                                                : findClosestIndex(activeScalePitches, localRootMidi + 12);
        int lastPlacedIdx = findClosestIndex(activeScalePitches,
                                             prevEndingMidi > 0 ? prevEndingMidi : localRootMidi);

        double beatPosQ = 0.0;
        for (int i = 0; i < nBeats; ++i) {
            const auto& rb = refBeats[static_cast<size_t>(i)];
            Beat b;
            b.duration = rb.duration;
            b.isDotted = rb.isDotted;
            b.tupletNumerator = rb.tupletNumerator;
            b.tupletDenominator = rb.tupletDenominator;

            bool isStrongBeat = (beatPosQ < 0.05) || (std::abs(beatPosQ - capQ * 0.5) < 0.05);

            // Smooth melodic turnaround leading right into nextStartMidi!
            if (i >= turnaroundStart && nextStartMidi > 0) {
                int stepsLeft = nBeats - i;
                int desiredIdx = targetNextIdx;
                if (lastPlacedIdx < targetNextIdx)
                    desiredIdx = std::clamp(targetNextIdx - stepsLeft, 0, static_cast<int>(activeScalePitches.size()) - 1);
                else if (lastPlacedIdx > targetNextIdx)
                    desiredIdx = std::clamp(targetNextIdx + stepsLeft, 0, static_cast<int>(activeScalePitches.size()) - 1);
                else
                    desiredIdx = std::clamp(targetNextIdx + ((stepsLeft % 2 == 1) ? -1 : -2), 0, static_cast<int>(activeScalePitches.size()) - 1);

                lastPlacedIdx = desiredIdx;
                int s = strMax, f = prof.anchorFret;
                if (findPlayablePos(track, activeScalePitches[static_cast<size_t>(desiredIdx)], prof.anchorFret, strMin, strMax, s, f)) {
                    auto& n = b.setNote(s, f);
                    if (i == nBeats - 1 && rb.duration >= Duration::Eighth)
                        n.slideType = SlideType::LegatoSlide;
                    else if (i == turnaroundStart && randProb(0.55))
                        n.isHammerOnPullOff = true;
                }
                if (b.notes.empty()) b.isRest = true;
                meas.beats.push_back(std::move(b));
                beatPosQ += rb.getQuarterLength();
                continue;
            }

            if (rb.isRest || rb.notes.empty()) {
                b.isRest = true;
                meas.beats.push_back(std::move(b));
                beatPosQ += rb.getQuarterLength();
                continue;
            }

            const size_t refPoly = rb.notes.size();
            const bool refAllPm = std::all_of(rb.notes.begin(), rb.notes.end(), [](const Note& n) { return n.isPalmMute; });
            const bool refAllDead = std::all_of(rb.notes.begin(), rb.notes.end(), [](const Note& n) { return n.isDead; });
            const bool refAllLr = std::all_of(rb.notes.begin(), rb.notes.end(), [](const Note& n) { return n.isLetRing; });

            if (refPoly >= 4) {
                // Full guitar chord strum -> preserve strum direction & voicing on the new bar's chord!
                auto voicing = buildGuitarChordVoicing(track, localRootPc, localMinor, prof.anchorFret);
                for (auto [vs, vf] : voicing) {
                    auto& n = b.setNote(vs, vf);
                    n.isLetRing = refAllLr;
                    n.isDead = refAllDead;
                    n.isPalmMute = refAllPm;
                }
                b.downstroke = rb.downstroke;
                b.upstroke = rb.upstroke;
                if (i == 0) b.chordName = chordTag;
            } else if (refPoly >= 2) {
                // Power chord / dyad -> shift onto local chord root or scale-transposed root!
                int refLowMidi = 999;
                for (const auto& rn : rb.notes)
                    refLowMidi = std::min(refLowMidi, track.getMidiNoteFor(rn.stringIndex, rn.fret));
                int refIdx = findClosestIndex(activeScalePitches, refLowMidi);
                int newIdx = std::clamp(refIdx + degShift, 0, static_cast<int>(activeScalePitches.size()) - 1);
                if (isStrongBeat) newIdx = snapToChordToneIdx(newIdx);
                int chordRoot = (i == 0) ? localRootMidi : activeScalePitches[static_cast<size_t>(newIdx)];
                addPowerChord(b, track, chordRoot, prof.anchorFret);
                for (auto& n : b.notes) {
                    n.isPalmMute = refAllPm;
                    n.isDead = refAllDead;
                    n.isLetRing = refAllLr;
                }
                b.downstroke = rb.downstroke;
                b.upstroke = rb.upstroke;
                if (i == 0) b.chordName = juce::String(kPcNames[localRootPc]) + "5";
                lastPlacedIdx = findClosestIndex(activeScalePitches, chordRoot);
            } else {
                // Single note: mirror contour in-scale, anchor strong beats to chord tones, add tasteful variation!
                const auto& rn = rb.notes.front();
                int refMidi = track.getMidiNoteFor(rn.stringIndex, rn.fret);
                int refIdx = findClosestIndex(activeScalePitches, refMidi);
                int jitter = (creativity > 0.55 && !isStrongBeat && randProb(creativity * 0.45)) ? randInt(-1, 1) : 0;
                int newIdx = std::clamp(refIdx + degShift + jitter, 0, static_cast<int>(activeScalePitches.size()) - 1);
                if (refAllPm && rn.stringIndex == numStr - 1) {
                    // Preserve tight palm-muted low pedal tone on new root!
                    newIdx = findClosestIndex(activeScalePitches, localRootMidi);
                } else if (isStrongBeat) {
                    newIdx = snapToChordToneIdx(newIdx);
                }

                lastPlacedIdx = newIdx;
                int s = rn.stringIndex, f = prof.anchorFret;
                if (findPlayablePos(track, activeScalePitches[static_cast<size_t>(newIdx)], prof.anchorFret, strMin, strMax, s, f)) {
                    auto& n = b.setNote(s, f);
                    n.isPalmMute = rn.isPalmMute;
                    n.isDead = rn.isDead;
                    n.isLetRing = rn.isLetRing;
                    n.isHammerOnPullOff = rn.isHammerOnPullOff;
                    n.isVibrato = rn.isVibrato;
                    if (rn.bendType != BendType::None && f >= 5 && s <= 2) {
                        n.bendType = rn.bendType;
                        n.bendSemitones = rn.bendSemitones;
                    }
                    if (rn.slideType != SlideType::None && i + 1 < nBeats)
                        n.slideType = rn.slideType;
                }
            }

            if (b.notes.empty()) b.isRest = true;
            meas.beats.push_back(std::move(b));
            beatPosQ += rb.getQuarterLength();
        }

        meas.normalizeToCapacity();
        return meas;
    }

    // ========================================================================
    // MODE B: STYLE-SPECIFIC COHERENT PHRASE COMPOSER (for explicit Style Presets
    // or empty tracks without a matching-capacity reference measure)
    // ========================================================================
    auto grid = buildCoherentRhythmGrid(capQ, meas.timeSigDenominator, prof.style, creativity, rng);
    const int nBeats = static_cast<int>(grid.size());

    if (prof.style == StyleKind::RockMetalRiff) {
        auto riffPitches = buildScalePitches(track, prof, std::max(0, numStr - 4), numStr - 1, 0, std::min(12, prof.anchorFret + 5));
        int curIdx = findClosestIndex(riffPitches, localRootMidi);
        int targetEndIdx = (nextStartMidi > 0) ? findClosestIndex(riffPitches, nextStartMidi) : curIdx;

        for (int i = 0; i < nBeats; ++i) {
            Beat b;
            b.duration = grid[static_cast<size_t>(i)];

            if (i == 0) {
                addPowerChord(b, track, localRootMidi, prof.anchorFret);
                b.downstroke = true;
                b.chordName = juce::String(kPcNames[localRootPc]) + "5";
            } else if (isLastGapBar && i >= nBeats - 2 && !riffPitches.empty()) {
                int stepsLeft = nBeats - i;
                int stepIdx = (curIdx < targetEndIdx)
                    ? std::clamp(targetEndIdx - stepsLeft, 0, static_cast<int>(riffPitches.size()) - 1)
                    : std::clamp(targetEndIdx + stepsLeft, 0, static_cast<int>(riffPitches.size()) - 1);
                int s = numStr - 1, f = 0;
                if (findPlayablePos(track, riffPitches[static_cast<size_t>(stepIdx)], prof.anchorFret, std::max(0, numStr - 3), numStr - 1, s, f)) {
                    auto& n = b.setNote(s, f);
                    if (i == nBeats - 2) n.isHammerOnPullOff = true;
                    else n.slideType = SlideType::LegatoSlide;
                }
            } else if (i % 2 == 1) {
                // Consistent tight palm-muted pedal chug on low root
                int s = numStr - 1, f = 0;
                if (findPlayablePos(track, localRootMidi, 0, numStr - 1, numStr - 1, s, f))
                    b.setNote(s, f).isPalmMute = true;
            } else if (i == nBeats / 2 && !riffPitches.empty()) {
                // Strong mid-bar accent power chord on 5th or b7/4th
                int accIdx = std::clamp(curIdx + (randProb(0.5) ? 2 : 3), 0, static_cast<int>(riffPitches.size()) - 1);
                addPowerChord(b, track, riffPitches[static_cast<size_t>(accIdx)], prof.anchorFret);
                b.downstroke = true;
            } else if (!riffPitches.empty()) {
                int step = randInt(-1, 2);
                curIdx = std::clamp(curIdx + step, 0, static_cast<int>(riffPitches.size()) - 1);
                int s = numStr - 1, f = 0;
                if (findPlayablePos(track, riffPitches[static_cast<size_t>(curIdx)], prof.anchorFret, std::max(0, numStr - 4), numStr - 1, s, f)) {
                    auto& n = b.setNote(s, f);
                    if (randProb(0.32)) n.isHammerOnPullOff = true;
                    else if (b.duration == Duration::Quarter) n.isVibrato = true;
                }
            }

            if (b.notes.empty()) b.isRest = true;
            meas.beats.push_back(std::move(b));
        }
    } else if (prof.style == StyleKind::MelodicLead) {
        int minF = std::max(0, prof.anchorFret - 3);
        int maxF = std::min(track.fretCount, prof.anchorFret + 5);
        auto leadPitches = buildScalePitches(track, prof, 0, std::min(numStr - 1, 3), minF, maxF);
        if (leadPitches.empty())
            leadPitches = buildScalePitches(track, prof, 0, numStr - 1, 0, track.fretCount);

        int startTarget = (prevEndingMidi > 0) ? prevEndingMidi : (leadPitches.empty() ? 60 : leadPitches[leadPitches.size() / 2]);
        int curIdx = findClosestIndex(leadPitches, startTarget);
        int endTargetIdx = (nextStartMidi > 0) ? findClosestIndex(leadPitches, nextStartMidi)
                                               : findClosestIndex(leadPitches, localRootMidi + 24);
        // Melodic arch: rise smoothly to apex at ~60% of bar, then resolve toward endTargetIdx!
        int apexBeat = std::max(1, (nBeats * 3) / 5);

        for (int i = 0; i < nBeats; ++i) {
            Beat b;
            b.duration = grid[static_cast<size_t>(i)];

            if (!leadPitches.empty()) {
                if (i == 0) {
                    // Start near previous note snapped to a chord tone
                    for (int rad = 0; rad <= 2; ++rad) {
                        int c = std::clamp(curIdx + rad, 0, static_cast<int>(leadPitches.size()) - 1);
                        if (isChordTone[static_cast<size_t>(((leadPitches[static_cast<size_t>(c)] % 12) + 12) % 12)]) {
                            curIdx = c; break;
                        }
                    }
                } else if (isLastGapBar && i >= nBeats - 2) {
                    int stepsLeft = nBeats - i;
                    if (curIdx < endTargetIdx) curIdx = std::clamp(endTargetIdx - stepsLeft, 0, static_cast<int>(leadPitches.size()) - 1);
                    else if (curIdx > endTargetIdx) curIdx = std::clamp(endTargetIdx + stepsLeft, 0, static_cast<int>(leadPitches.size()) - 1);
                } else {
                    int dir = (i <= apexBeat) ? 1 : -1;
                    int step = randProb(0.75) ? dir : (dir * 2);
                    curIdx = std::clamp(curIdx + step, 0, static_cast<int>(leadPitches.size()) - 1);
                }

                int s = 1, f = prof.anchorFret;
                if (findPlayablePos(track, leadPitches[static_cast<size_t>(curIdx)], prof.anchorFret, 0, std::min(numStr - 1, 3), s, f)) {
                    auto& n = b.setNote(s, f);
                    if (i == apexBeat && f >= 5 && s <= 2 && b.duration == Duration::Quarter) {
                        n.bendType = BendType::BendRelease;
                        n.bendSemitones = 2.0f;
                    } else if (b.duration == Duration::Quarter) {
                        n.isVibrato = true;
                    } else if (i + 1 < nBeats && randProb(0.32)) {
                        n.isHammerOnPullOff = true;
                    } else if (isLastGapBar && i == nBeats - 1) {
                        n.slideType = SlideType::LegatoSlide;
                    }
                }
            }

            if (b.notes.empty()) b.isRest = true;
            meas.beats.push_back(std::move(b));
        }
    } else if (prof.style == StyleKind::CleanArpeggio || prof.style == StyleKind::AcousticFingerpick) {
        auto voicing = buildGuitarChordVoicing(track, localRootPc, localMinor, std::min(7, prof.anchorFret));
        if (voicing.empty()) {
            voicing.emplace_back(numStr - 1, 0);
            if (numStr >= 3) { voicing.emplace_back(2, 0); voicing.emplace_back(1, 0); voicing.emplace_back(0, 0); }
        }
        std::sort(voicing.begin(), voicing.end(), [](auto a, auto b) { return a.first > b.first; });
        const int vCount = static_cast<int>(voicing.size());

        for (int i = 0; i < nBeats; ++i) {
            Beat b;
            b.duration = grid[static_cast<size_t>(i)];
            if (i == 0) b.chordName = chordTag;

            if (prof.style == StyleKind::AcousticFingerpick && vCount >= 3) {
                if (i == 0) {
                    b.setNote(voicing[0].first, voicing[0].second).isLetRing = true;
                    b.setNote(voicing[static_cast<size_t>(vCount - 1)].first, voicing[static_cast<size_t>(vCount - 1)].second).isLetRing = true;
                } else {
                    int patternIdx = (i % 2 == 0) ? ((i / 2) % std::min(2, vCount))
                                                  : (1 + ((i / 2) % std::max(1, vCount - 1)));
                    auto [s, f] = voicing[static_cast<size_t>(std::clamp(patternIdx, 0, vCount - 1))];
                    b.setNote(s, f).isLetRing = true;
                }
            } else {
                int cycle = std::max(1, (vCount > 1) ? (2 * vCount - 2) : 1);
                int p = i % cycle;
                int vIdx = (p < vCount) ? p : (cycle - p);
                auto [s, f] = voicing[static_cast<size_t>(std::clamp(vIdx, 0, vCount - 1))];
                b.setNote(s, f).isLetRing = true;
            }
            meas.beats.push_back(std::move(b));
        }
    } else if (prof.style == StyleKind::FunkGroove) {
        auto voicing = buildGuitarChordVoicing(track, localRootPc, localMinor, std::clamp(prof.anchorFret, 3, 9));
        std::sort(voicing.begin(), voicing.end(), [](auto a, auto b) { return a.first < b.first; });
        if (voicing.size() > 4) voicing.resize(4);

        for (int i = 0; i < nBeats; ++i) {
            Beat b;
            b.duration = grid[static_cast<size_t>(i)];
            if (i == 0) b.chordName = chordTag;

            bool isAccent = (i == 0 || i == 3 || i == 6 || i == 10 || i == 14);
            if (isAccent && !voicing.empty()) {
                for (auto [s, f] : voicing)
                    b.setNote(s, f).isStaccato = (i > 0);
                if (i % 2 == 0) b.downstroke = true;
                else b.upstroke = true;
            } else if ((i % 2 == 1) && !voicing.empty()) {
                for (size_t k = 0; k < std::min<size_t>(3, voicing.size()); ++k)
                    b.setNote(voicing[k].first, voicing[k].second).isDead = true;
                b.upstroke = true;
            } else {
                b.isRest = true;
            }
            meas.beats.push_back(std::move(b));
        }
    } else {
        auto bassPitches = buildScalePitches(track, prof, 0, numStr - 1, 0, std::min(12, track.fretCount));
        int rootIdx = findClosestIndex(bassPitches, localRootMidi);
        int nextIdx = (nextStartMidi > 0) ? findClosestIndex(bassPitches, nextStartMidi) : rootIdx;

        for (int i = 0; i < nBeats; ++i) {
            Beat b;
            b.duration = grid[static_cast<size_t>(i)];

            int pitch = localRootMidi;
            if (i == 0) {
                pitch = localRootMidi;
            } else if (isLastGapBar && i >= nBeats - 2 && !bassPitches.empty()) {
                int stepsLeft = nBeats - i;
                int walkIdx = (rootIdx < nextIdx)
                    ? std::clamp(nextIdx - stepsLeft, 0, static_cast<int>(bassPitches.size()) - 1)
                    : std::clamp(nextIdx + stepsLeft, 0, static_cast<int>(bassPitches.size()) - 1);
                pitch = bassPitches[static_cast<size_t>(walkIdx)];
            } else if (i == nBeats / 2) {
                pitch = localRootMidi + 7; // Strong 5th on mid-bar
            } else if (i % 2 == 1 && randProb(0.35)) {
                pitch = localRootMidi + 12; // Octave groove
            }

            int s = numStr - 1, f = 0;
            if (findPlayablePos(track, pitch, prof.anchorFret, 0, numStr - 1, s, f)) {
                auto& n = b.setNote(s, f);
                if (i == nBeats - 1 && isLastGapBar) n.slideType = SlideType::LegatoSlide;
            }
            if (b.notes.empty()) b.isRest = true;
            meas.beats.push_back(std::move(b));
        }
    }

    meas.normalizeToCapacity();
    return meas;
}

static AiTabComposer::Result runOfflineSmartComposer(const Song& song, const Track& track,
                                                     const std::set<int>& targetSet,
                                                     const AiTabComposer::Options& opts) {
    AiTabComposer::Result res;
    SongProfile prof = analyzeSong(song, track, opts);

    uint32_t seed = opts.randomSeed;
    if (seed == 0)
        seed = static_cast<uint32_t>(juce::Time::getHighResolutionTicks() ^ static_cast<juce::int64>(targetSet.size() * 2654435761u));
    std::mt19937 rng(seed);

    std::vector<int> ordered(targetSet.begin(), targetSet.end());
    std::vector<std::vector<int>> gaps;
    for (int m : ordered) {
        if (gaps.empty() || m != gaps.back().back() + 1)
            gaps.push_back({ m });
        else
            gaps.back().push_back(m);
    }

    auto getLastMidiOfMeasure = [&](int mIdx) -> int {
        if (mIdx < 0 || mIdx >= static_cast<int>(track.measures.size())) return -1;
        const auto& m = track.measures[static_cast<size_t>(mIdx)];
        for (int bi = static_cast<int>(m.beats.size()) - 1; bi >= 0; --bi) {
            const auto& b = m.beats[static_cast<size_t>(bi)];
            if (!b.isRest && !b.notes.empty())
                return track.getMidiNoteFor(b.notes.front().stringIndex, b.notes.front().fret);
        }
        return -1;
    };

    auto getFirstMidiOfMeasure = [&](int mIdx) -> int {
        if (mIdx < 0 || mIdx >= static_cast<int>(track.measures.size())) return -1;
        const auto& m = track.measures[static_cast<size_t>(mIdx)];
        for (const auto& b : m.beats) {
            if (!b.isRest && !b.notes.empty())
                return track.getMidiNoteFor(b.notes.front().stringIndex, b.notes.front().fret);
        }
        return -1;
    };

    bool usedMotifClone = false;
    for (const auto& gap : gaps) {
        int prevMIdx = gap.front() - 1;
        int nextMIdx = gap.back() + 1;
        int prevMidi = getLastMidiOfMeasure(prevMIdx);
        int nextMidi = getFirstMidiOfMeasure(nextMIdx);
        int prevRootPc = (prevMIdx >= 0 && prevMIdx < static_cast<int>(track.measures.size()) && !AiTabComposer::isMeasureEmpty(track.measures[static_cast<size_t>(prevMIdx)]))
            ? getMeasureRootPc(track, track.measures[static_cast<size_t>(prevMIdx)], prof.rootPc) : prof.rootPc;
        int nextRootPc = (nextMIdx >= 0 && nextMIdx < static_cast<int>(track.measures.size()) && !AiTabComposer::isMeasureEmpty(track.measures[static_cast<size_t>(nextMIdx)]))
            ? getMeasureRootPc(track, track.measures[static_cast<size_t>(nextMIdx)], prof.rootPc) : prof.rootPc;

        int gapLen = static_cast<int>(gap.size());
        for (int gi = 0; gi < gapLen; ++gi) {
            int mIdx = gap[static_cast<size_t>(gi)];
            const Measure* refM = findNearestReferenceMeasure(track, mIdx, track.measures[static_cast<size_t>(mIdx)].getCapacityInQuarters(), targetSet);
            if (refM && prof.styleIsAuto) usedMotifClone = true;

            Measure m = composeSingleMeasure(song, track, prof, refM, mIdx, gi, gapLen,
                                             prevMidi, nextMidi, prevRootPc, nextRootPc,
                                             opts.trackIndex, opts.temperature, rng);
            for (int bi = static_cast<int>(m.beats.size()) - 1; bi >= 0; --bi) {
                if (!m.beats[static_cast<size_t>(bi)].isRest && !m.beats[static_cast<size_t>(bi)].notes.empty()) {
                    const auto& lastN = m.beats[static_cast<size_t>(bi)].notes.front();
                    prevMidi = track.getMidiNoteFor(lastN.stringIndex, lastN.fret);
                    break;
                }
            }
            for (const auto& b : m.beats)
                res.totalNotesGenerated += static_cast<int>(b.notes.size());
            res.filledMeasures.emplace_back(mIdx, std::move(m));
        }
    }

    auto styleName = [&]() -> juce::String {
        if (usedMotifClone) return "Otomatik (Mevcut Motif & Ritim Iskeleti)";
        switch (prof.style) {
            case StyleKind::RockMetalRiff:      return "Rock / Metal Riff";
            case StyleKind::MelodicLead:        return "Melodik Lead / Solo";
            case StyleKind::CleanArpeggio:      return "Temiz Arpej";
            case StyleKind::FunkGroove:         return "Funk / Groove";
            case StyleKind::AcousticFingerpick: return "Akustik Fingerpicking";
            case StyleKind::BassGroove:         return "Bas Gitar Groove";
        }
        return "Otomatik";
    }();

    res.musicalExplanation = "Tespit edilen tonalite: " + juce::String(kPcNames[prof.rootPc]) + " "
        + juce::String(kScales[prof.scaleIdx].name)
        + " | Tel araligi: " + juce::String(prof.minUsedStr + 1) + "-" + juce::String(prof.maxUsedStr + 1)
        + " | Pozisyon: ~" + juce::String(prof.anchorFret) + ". perde"
        + " | Stil: " + styleName
        + ". Bosluklar onceki ve sonraki olcunun ritim/armoni yapisina baglanarak tamamlandi.";
    res.summary = "Offline Akilli Besteci: " + juce::String(res.filledMeasures.size()) + " olcu, "
                + juce::String(res.totalNotesGenerated) + " nota ile tamamlandi ("
                + juce::String(kPcNames[prof.rootPc]) + " " + juce::String(kScales[prof.scaleIdx].name) + ").";
    res.success = true;
    return res;
}

static juce::String buildAnalysisHintForLlm(const Song& song, const Track& track,
                                            const std::set<int>& targetSet, const AiTabComposer::Options& opts) {
    SongProfile prof = analyzeSong(song, track, opts);
    juce::String hint;
    hint << "=== AUTOMATIC MUSIC THEORY ANALYSIS (FOLLOW STRICTLY) ===\n";
    hint << "Detected Key & Scale: " << kPcNames[prof.rootPc] << " " << kScales[prof.scaleIdx].name << " (scale notes: ";
    for (size_t i = 0; i < prof.scaleIntervals.size(); ++i) {
        if (i > 0) hint << ", ";
        hint << kPcNames[(prof.rootPc + prof.scaleIntervals[i]) % 12];
    }
    hint << ")\n";
    hint << "Active String Range Used: strings " << prof.minUsedStr << ".." << prof.maxUsedStr
         << ", Fret Zone: " << prof.minUsedFret << ".." << prof.maxUsedFret << " (center ~fret " << prof.anchorFret << ")\n";
    if (!targetSet.empty()) {
        int firstT = *targetSet.begin();
        int lastT = *targetSet.rbegin();
        if (firstT > 0 && !AiTabComposer::isMeasureEmpty(track.measures[static_cast<size_t>(firstT - 1)])) {
            hint << "Bridge FROM end of Measure " << firstT << " ("
                 << serializeMeasureContext(track, firstT - 1, false) << ")\n";
        }
        if (lastT + 1 < static_cast<int>(track.measures.size()) && !AiTabComposer::isMeasureEmpty(track.measures[static_cast<size_t>(lastT + 1)])) {
            hint << "Bridge INTO start of Measure " << (lastT + 2) << " ("
                 << serializeMeasureContext(track, lastT + 1, false) << ")\n";
        }
    }
    hint << "IMPORTANT: Preserve the exact rhythmic feel, chord/single-note texture, and smooth voice-leading between the measure BEFORE and AFTER each gap!\n";
    return hint;
}

} // namespace offline_composer

// ============================================================================
// Main Dispatcher: Offline Smart / Local Ollama-OpenAI / Gemini Vision
// ============================================================================
AiTabComposer::Result AiTabComposer::generateFill(const Song& song, const juce::Image& scoreSnapshot, const Options& opts) {
    Result res;

    if (song.tracks.empty() || opts.trackIndex < 0 || opts.trackIndex >= static_cast<int>(song.tracks.size())) {
        res.errorMessage = "Gecerli bir kanal secilmedi.";
        return res;
    }

    const auto& track = song.tracks[static_cast<size_t>(opts.trackIndex)];
    if (track.isPercussion) {
        res.errorMessage = "AI ile Doldur ozelligi Gitar, Bas ve Ud kanallari icindir (Davul kanali desteklenmiyor).";
        return res;
    }
    if (track.measures.empty()) {
        res.errorMessage = "Kanalda hic olcu bulunmuyor.";
        return res;
    }

    std::set<int> targetSet;
    for (int m : opts.targetMeasures) {
        if (m >= 0 && m < static_cast<int>(track.measures.size()))
            targetSet.insert(m);
    }
    if (targetSet.empty()) {
        res.errorMessage = "Doldurulacak hedef olcu bulunamadi.";
        return res;
    }

    // 1) 100% Free Built-In Offline Smart Music-Theory Composer
    if (opts.provider == Provider::OfflineSmart) {
        return offline_composer::runOfflineSmartComposer(song, track, targetSet, opts);
    }

    juce::String prompt = buildComposerPrompt(song, track, targetSet, opts);
    prompt << "\n" << offline_composer::buildAnalysisHintForLlm(song, track, targetSet, opts);

    // 2) Local Ollama / LM Studio / Groq / OpenRouter / OpenAI-compatible Endpoint
    if (opts.provider == Provider::OpenAiCompat) {
        juce::String endpoint = opts.customEndpointUrl.trim();
        if (endpoint.isEmpty())
            endpoint = "http://localhost:11434/v1/chat/completions";
        juce::String modelName = opts.customModelName.trim().isNotEmpty() ? opts.customModelName.trim() : juce::String("llama3.1");

        auto* msgObj = new juce::DynamicObject();
        msgObj->setProperty("role", "user");
        msgObj->setProperty("content", prompt);
        juce::Array<juce::var> messages;
        messages.add(juce::var(msgObj));

        auto* body = new juce::DynamicObject();
        body->setProperty("model", modelName);
        body->setProperty("messages", messages);
        body->setProperty("temperature", std::clamp(opts.temperature, 0.0, 1.4));

        juce::String headers = "Content-Type: application/json\r\n";
        if (opts.geminiApiKey.trim().isNotEmpty())
            headers << "Authorization: Bearer " << opts.geminiApiKey.trim() << "\r\n";

        juce::URL url(endpoint);
        url = url.withPOSTData(juce::JSON::toString(juce::var(body), true));

        int statusCode = 0;
        juce::StringPairArray respHeaders;
        auto stream = url.createInputStream(
            juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withExtraHeaders(headers)
                .withConnectionTimeoutMs(120000)
                .withStatusCode(&statusCode)
                .withResponseHeaders(&respHeaders));

        if (!stream) {
            res.errorMessage = "Sunucuya baglanilamadi (" + endpoint + ", HTTP " + juce::String(statusCode)
                + "). Ollama kullaniyorsaniz arka planda calistigindan emin olun veya 'Offline Akilli Besteci' modunu secin.";
            return res;
        }

        auto rawResp = stream->readEntireStreamAsString();
        auto respJson = juce::JSON::parse(rawResp);
        auto* respObj = respJson.getDynamicObject();
        if (!respObj || statusCode < 200 || statusCode >= 300) {
            res.errorMessage = "API hatasi (HTTP " + juce::String(statusCode) + "): " + rawResp.substring(0, 300);
            return res;
        }

        juce::String contentText;
        if (auto* choices = respObj->getProperty("choices").getArray(); choices && !choices->isEmpty()) {
            if (auto* c0 = (*choices)[0].getDynamicObject()) {
                if (auto* msg = c0->getProperty("message").getDynamicObject())
                    contentText = msg->getProperty("content").toString().trim();
            }
        }

        if (!parseJsonMeasuresToResult(contentText, track, targetSet, res))
            return res;

        res.summary = "AI (" + modelName + "): " + juce::String(res.filledMeasures.size()) + " olcu, "
                    + juce::String(res.totalNotesGenerated) + " nota ile tamamlandi.";
        return res;
    }

    // 3) Google Gemini Vision API
    if (opts.geminiApiKey.trim().isEmpty()) {
        res.errorMessage = "Gemini API anahtari girilmedi. Ucretsiz kullanim icin ustten 'Offline Akilli Besteci' modunu secebilirsiniz.";
        return res;
    }

    juce::Array<juce::var> parts;
    {
        auto* txtPart = new juce::DynamicObject();
        txtPart->setProperty("text", prompt);
        parts.add(juce::var(txtPart));
    }

    if (opts.includeScoreImage && scoreSnapshot.isValid() && scoreSnapshot.getWidth() > 32 && scoreSnapshot.getHeight() > 32) {
        juce::Image img = scoreSnapshot;
        if (img.getWidth() > 1400) {
            float sc = 1400.0f / static_cast<float>(img.getWidth());
            img = img.rescaled(1400, std::max(1, static_cast<int>(img.getHeight() * sc)), juce::Graphics::highResamplingQuality);
        }
        if (img.getHeight() > 1800)
            img = img.getClippedImage({ 0, 0, img.getWidth(), 1800 });

        juce::PNGImageFormat pngFmt;
        juce::MemoryOutputStream mos;
        if (pngFmt.writeImageToStream(img, mos) && mos.getDataSize() > 0) {
            auto* inlineData = new juce::DynamicObject();
            inlineData->setProperty("mime_type", "image/png");
            inlineData->setProperty("data", juce::Base64::toBase64(mos.getData(), mos.getDataSize()));

            auto* imgPart = new juce::DynamicObject();
            imgPart->setProperty("inline_data", juce::var(inlineData));
            parts.add(juce::var(imgPart));
        }
    }

    auto* contentObj = new juce::DynamicObject();
    contentObj->setProperty("parts", parts);
    juce::Array<juce::var> contents;
    contents.add(juce::var(contentObj));

    auto* genCfg = new juce::DynamicObject();
    genCfg->setProperty("responseMimeType", "application/json");
    genCfg->setProperty("temperature", std::clamp(opts.temperature, 0.0, 1.4));

    auto* body = new juce::DynamicObject();
    body->setProperty("contents", contents);
    body->setProperty("generationConfig", juce::var(genCfg));

    juce::String model = opts.modelId.trim().isNotEmpty() ? opts.modelId.trim() : juce::String("gemini-2.5-flash");
    juce::String urlStr = "https://generativelanguage.googleapis.com/v1beta/models/"
                        + juce::URL::addEscapeChars(model, true)
                        + ":generateContent?key="
                        + juce::URL::addEscapeChars(opts.geminiApiKey.trim(), true);

    juce::URL url(urlStr);
    url = url.withPOSTData(juce::JSON::toString(juce::var(body), true));

    int statusCode = 0;
    juce::StringPairArray respHeaders;
    auto stream = url.createInputStream(
        juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withExtraHeaders("Content-Type: application/json\r\n")
            .withConnectionTimeoutMs(90000)
            .withStatusCode(&statusCode)
            .withResponseHeaders(&respHeaders));

    if (!stream) {
        res.errorMessage = "Gemini API baglantisi kurulamadi (HTTP " + juce::String(statusCode) + ").";
        return res;
    }

    auto rawResp = stream->readEntireStreamAsString();
    auto respJson = juce::JSON::parse(rawResp);
    auto* respObj = respJson.getDynamicObject();
    if (!respObj || statusCode < 200 || statusCode >= 300) {
        res.errorMessage = "Gemini API hatasi (HTTP " + juce::String(statusCode) + "): " + rawResp.substring(0, 320);
        return res;
    }

    juce::String jsonText;
    if (auto* cands = respObj->getProperty("candidates").getArray(); cands && !cands->isEmpty()) {
        if (auto* c0 = (*cands)[0].getDynamicObject()) {
            if (auto* cont = c0->getProperty("content").getDynamicObject()) {
                if (auto* pArr = cont->getProperty("parts").getArray()) {
                    for (const auto& pv : *pArr) {
                        if (auto* po = pv.getDynamicObject()) {
                            auto t = po->getProperty("text").toString().trim();
                            if (t.isNotEmpty())
                                jsonText = t;
                        }
                    }
                }
            }
        }
    }

    if (!parseJsonMeasuresToResult(jsonText, track, targetSet, res))
        return res;

    res.summary = "Gemini AI: " + juce::String(res.filledMeasures.size()) + " olcu, "
                + juce::String(res.totalNotesGenerated) + " nota ile tamamlandi.";
    return res;
}

// ============================================================================
// Shared LLM Caller (OpenAI-Compatible / Gemini Text) for Riff & Strum AI
// ============================================================================
namespace {

bool callLlmTextEndpoint(AiTabComposer::Provider provider,
                         const juce::String& apiKey,
                         const juce::String& modelId,
                         const juce::String& customEndpointUrl,
                         const juce::String& customModelName,
                         double temperature,
                         const juce::String& prompt,
                         juce::String& outText,
                         juce::String& outModelTag,
                         juce::String& outErr) {
    if (provider == AiTabComposer::Provider::OpenAiCompat) {
        juce::String endpoint = customEndpointUrl.trim();
        if (endpoint.isEmpty())
            endpoint = "http://localhost:11434/v1/chat/completions";
        juce::String modelName = customModelName.trim().isNotEmpty() ? customModelName.trim() : juce::String("llama3.1");
        outModelTag = modelName;

        auto* msgObj = new juce::DynamicObject();
        msgObj->setProperty("role", "user");
        msgObj->setProperty("content", prompt);
        juce::Array<juce::var> messages;
        messages.add(juce::var(msgObj));

        auto* body = new juce::DynamicObject();
        body->setProperty("model", modelName);
        body->setProperty("messages", messages);
        body->setProperty("temperature", std::clamp(temperature, 0.0, 1.4));

        juce::String headers = "Content-Type: application/json\r\n";
        if (apiKey.trim().isNotEmpty())
            headers << "Authorization: Bearer " << apiKey.trim() << "\r\n";

        juce::URL url(endpoint);
        url = url.withPOSTData(juce::JSON::toString(juce::var(body), true));

        int statusCode = 0;
        auto stream = url.createInputStream(
            juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withExtraHeaders(headers)
                .withConnectionTimeoutMs(120000)
                .withStatusCode(&statusCode));
        if (!stream) {
            outErr = "Sunucuya baglanilamadi (" + endpoint + ", HTTP " + juce::String(statusCode)
                   + "). Ollama calistigindan emin olun veya 'Offline Akilli Motor' secin.";
            return false;
        }
        auto rawResp = stream->readEntireStreamAsString();
        auto respJson = juce::JSON::parse(rawResp);
        auto* respObj = respJson.getDynamicObject();
        if (!respObj || statusCode < 200 || statusCode >= 300) {
            outErr = "API hatasi (HTTP " + juce::String(statusCode) + "): " + rawResp.substring(0, 280);
            return false;
        }
        if (auto* choices = respObj->getProperty("choices").getArray(); choices && !choices->isEmpty()) {
            if (auto* c0 = (*choices)[0].getDynamicObject()) {
                if (auto* msg = c0->getProperty("message").getDynamicObject())
                    outText = msg->getProperty("content").toString().trim();
            }
        }
        if (outText.isEmpty()) {
            outErr = "API bos yanit dondurdu (choices/content bos).";
            return false;
        }
        return true;
    }

    // Google Gemini API
    if (apiKey.trim().isEmpty()) {
        outErr = "Gemini API anahtari girilmedi. Ucretsiz kullanim icin 'Offline Akilli Motor' secin veya API anahtarinizi girin.";
        return false;
    }

    juce::String model = modelId.trim().isNotEmpty() ? modelId.trim() : juce::String("gemini-2.5-flash");
    outModelTag = "Gemini (" + model + ")";

    auto* txtPart = new juce::DynamicObject();
    txtPart->setProperty("text", prompt);
    juce::Array<juce::var> parts;
    parts.add(juce::var(txtPart));

    auto* contentObj = new juce::DynamicObject();
    contentObj->setProperty("parts", parts);
    juce::Array<juce::var> contents;
    contents.add(juce::var(contentObj));

    auto* genCfg = new juce::DynamicObject();
    genCfg->setProperty("responseMimeType", "application/json");
    genCfg->setProperty("temperature", std::clamp(temperature, 0.0, 1.4));

    auto* body = new juce::DynamicObject();
    body->setProperty("contents", contents);
    body->setProperty("generationConfig", juce::var(genCfg));

    juce::String urlStr = "https://generativelanguage.googleapis.com/v1beta/models/"
                        + juce::URL::addEscapeChars(model, true)
                        + ":generateContent?key="
                        + juce::URL::addEscapeChars(apiKey.trim(), true);
    juce::URL url(urlStr);
    url = url.withPOSTData(juce::JSON::toString(juce::var(body), true));

    int statusCode = 0;
    auto stream = url.createInputStream(
        juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withExtraHeaders("Content-Type: application/json\r\n")
            .withConnectionTimeoutMs(90000)
            .withStatusCode(&statusCode));
    if (!stream) {
        outErr = "Gemini API baglantisi kurulamadi (HTTP " + juce::String(statusCode) + ").";
        return false;
    }
    auto rawResp = stream->readEntireStreamAsString();
    auto respJson = juce::JSON::parse(rawResp);
    auto* respObj = respJson.getDynamicObject();
    if (!respObj || statusCode < 200 || statusCode >= 300) {
        outErr = "Gemini API hatasi (HTTP " + juce::String(statusCode) + "): " + rawResp.substring(0, 300);
        return false;
    }
    if (auto* cands = respObj->getProperty("candidates").getArray(); cands && !cands->isEmpty()) {
        if (auto* c0 = (*cands)[0].getDynamicObject()) {
            if (auto* cont = c0->getProperty("content").getDynamicObject()) {
                if (auto* pArr = cont->getProperty("parts").getArray()) {
                    for (const auto& pv : *pArr) {
                        if (auto* po = pv.getDynamicObject()) {
                            auto t = po->getProperty("text").toString().trim();
                            if (t.isNotEmpty()) outText = t;
                        }
                    }
                }
            }
        }
    }
    if (outText.isEmpty()) {
        outErr = "Gemini API bos yanit dondurdu (guvenlik filtresi veya token siniri).";
        return false;
    }
    return true;
}

int parseRootPcFromChordSymbol(const juce::String& sym, juce::String& outQualityPart) {
    auto s = sym.trim();
    if (s.isEmpty()) return -1;
    char c0 = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    int base = -1;
    switch (c0) {
        case 'C': base = 0; break;
        case 'D': base = 2; break;
        case 'E': base = 4; break;
        case 'F': base = 5; break;
        case 'G': base = 7; break;
        case 'A': base = 9; break;
        case 'B': base = 11; break;
        default: return -1;
    }
    int idx = 1;
    if (s.length() > 1) {
        if (s[1] == '#') { base = (base + 1) % 12; idx = 2; }
        else if (s[1] == 'b') { base = (base + 11) % 12; idx = 2; }
    }
    outQualityPart = s.substring(idx).upToFirstOccurrenceOf("/", false, false).trim();
    return base;
}

int mapQualitySymbolToIndex(const juce::String& qSym) {
    if (qSym == "M" || qSym == "maj" || qSym == "Maj")
        return 0; // Major (must NOT match lowercase "m" Minor!)
    const auto& quals = getChordQualities();
    // Exact case-sensitive match first so "M" vs "m" is preserved accurately
    for (int i = 0; i < static_cast<int>(quals.size()); ++i) {
        if (qSym == juce::String(quals[static_cast<size_t>(i)].symbol))
            return i;
    }
    for (int i = 0; i < static_cast<int>(quals.size()); ++i) {
        if (qSym.equalsIgnoreCase(quals[static_cast<size_t>(i)].symbol))
            return i;
    }
    auto low = qSym.toLowerCase();
    if (low.startsWith("min7")) return 5;
    if (low.startsWith("min")) return 1;
    if (low.startsWith("maj7")) return 4;
    if (low.contains("5")) return 2;
    if (low.startsWith("m")) return 1;
    return 0; // Major fallback
}

struct CompanionBarInfo {
    bool hasHarmony = false;
    int rootPc = -1;
    uint16_t chordMask = 0; // Pitch classes present in companion tracks (bit 0 = C .. bit 11 = B)
    juce::String chordLabel;
    std::vector<double> accentQuarterPositions; // Kick drum or rhythm guitar onset positions in measure
};

CompanionBarInfo analyzeCompanionBar(const Song& song, int activeTrackIndex, int mIdx) {
    CompanionBarInfo info;
    std::array<double, 12> pcWeights {};
    int lowestMidi = 999;
    int lowestPc = -1;

    for (size_t ti = 0; ti < song.tracks.size(); ++ti) {
        if (static_cast<int>(ti) == activeTrackIndex) continue;
        const auto& other = song.tracks[ti];
        if (mIdx < 0 || mIdx >= static_cast<int>(other.measures.size())) continue;
        const auto& meas = other.measures[static_cast<size_t>(mIdx)];
        if (AiTabComposer::isMeasureEmpty(meas)) continue;

        double posQ = 0.0;
        for (const auto& b : meas.beats) {
            double bl = b.getQuarterLength();
            if (!b.isRest && !b.notes.empty()) {
                if (other.isPercussion) {
                    // Track Kick drum (35/36) & Snare (38/40) positions for tight bass/guitar rhythmic lock!
                    for (const auto& n : b.notes) {
                        if (n.fret == 35 || n.fret == 36) {
                            info.accentQuarterPositions.push_back(posQ);
                            break;
                        }
                    }
                } else {
                    // Explicit chord symbol has highest harmonic priority
                    if (info.chordLabel.isEmpty() && b.chordName.isNotEmpty()) {
                        juce::String qPart;
                        int parsedRoot = parseRootPcFromChordSymbol(b.chordName, qPart);
                        if (parsedRoot >= 0) {
                            info.chordLabel = b.chordName;
                            info.rootPc = parsedRoot;
                            info.hasHarmony = true;
                        }
                    }
                    // Record rhythmic strum / strong guitar attacks
                    if (b.downstroke || b.notes.size() >= 2)
                        info.accentQuarterPositions.push_back(posQ);

                    for (const auto& n : b.notes) {
                        if (n.isDead || n.isTied) continue;
                        int midi = other.getMidiNoteFor(n.stringIndex, n.fret);
                        int pc = ((midi % 12) + 12) % 12;
                        double w = bl * (posQ < 0.05 ? 2.2 : 1.0);
                        pcWeights[static_cast<size_t>(pc)] += w;
                        info.chordMask |= static_cast<uint16_t>(1u << pc);
                        if (midi < lowestMidi && posQ < 1.05) {
                            lowestMidi = midi;
                            lowestPc = pc;
                        }
                    }
                }
            }
            posQ += bl;
        }
    }

    if (info.chordMask != 0) {
        info.hasHarmony = true;
        if (info.rootPc < 0) {
            if (lowestPc >= 0) {
                info.rootPc = lowestPc;
            } else {
                int bestPc = 0;
                double bestW = -1.0;
                for (int pc = 0; pc < 12; ++pc) {
                    if (pcWeights[static_cast<size_t>(pc)] > bestW) {
                        bestW = pcWeights[static_cast<size_t>(pc)];
                        bestPc = pc;
                    }
                }
                info.rootPc = bestPc;
            }
        }
        if (info.chordLabel.isEmpty() && info.rootPc >= 0) {
            // Infer simple triad label (Major vs Minor vs Power) for prompt/UI summary
            bool hasMaj3 = (info.chordMask & (1u << ((info.rootPc + 4) % 12))) != 0;
            bool hasMin3 = (info.chordMask & (1u << ((info.rootPc + 3) % 12))) != 0;
            info.chordLabel = juce::String(pitchClassNameSharp(info.rootPc))
                + (hasMin3 && !hasMaj3 ? "m" : (!hasMaj3 && !hasMin3 ? "5" : ""));
        }
    }

    std::sort(info.accentQuarterPositions.begin(), info.accentQuarterPositions.end());
    info.accentQuarterPositions.erase(
        std::unique(info.accentQuarterPositions.begin(), info.accentQuarterPositions.end(),
                    [](double a, double b) { return std::abs(a - b) < 0.08; }),
        info.accentQuarterPositions.end());
    return info;
}

std::vector<int> extractScaleIntervals(int scaleIndex) {
    const auto& lib = getScaleLibrary();
    int si = std::clamp(scaleIndex, 0, static_cast<int>(lib.size()) - 1);
    uint16_t mask = lib[static_cast<size_t>(si)].mask;
    std::vector<int> ivs;
    for (int i = 0; i < 12; ++i)
        if ((mask & (1u << i)) != 0)
            ivs.push_back(i);
    if (ivs.empty()) ivs = { 0, 2, 3, 5, 7, 8, 10 };
    return ivs;
}

struct FretPos { int stringIdx = 0; int fret = 0; int midi = 0; };

bool findBestPlayablePosForPitch(const Track& track, int targetMidi, int minStr, int maxStr,
                                 int minFret, int maxFret, int anchorFret, FretPos& outPos) {
    int numStr = track.getStringCount();
    minStr = std::clamp(minStr, 0, std::max(0, numStr - 1));
    maxStr = std::clamp(maxStr, minStr, std::max(0, numStr - 1));
    maxFret = std::min(maxFret, track.fretCount);

    bool found = false;
    int bestCost = 1000000;
    for (int s = minStr; s <= maxStr; ++s) {
        int openMidi = track.stringTuning[static_cast<size_t>(s)] + track.capo;
        int f = targetMidi - openMidi;
        if (f < minFret || f > maxFret) continue;
        int cost = std::abs(f - anchorFret) * 3 + (f == 0 ? 1 : 0);
        if (cost < bestCost) {
            bestCost = cost;
            outPos = { s, f, targetMidi };
            found = true;
        }
    }
    return found;
}

std::vector<int> buildScaleMidiPool(const Track& track, int rootPc, int scaleIndex,
                                    int minStr, int maxStr, int minFret, int maxFret) {
    const auto& lib = getScaleLibrary();
    int si = std::clamp(scaleIndex, 0, static_cast<int>(lib.size()) - 1);
    uint16_t mask = lib[static_cast<size_t>(si)].mask;
    int numStr = track.getStringCount();
    minStr = std::clamp(minStr, 0, std::max(0, numStr - 1));
    maxStr = std::clamp(maxStr, minStr, std::max(0, numStr - 1));
    maxFret = std::min(maxFret, track.fretCount);

    std::set<int> mids;
    for (int s = minStr; s <= maxStr; ++s) {
        int openMidi = track.stringTuning[static_cast<size_t>(s)] + track.capo;
        for (int f = minFret; f <= maxFret; ++f) {
            int m = openMidi + f;
            int rel = (((m % 12) + 12) % 12 - rootPc + 12) % 12;
            if ((mask & (1u << rel)) != 0)
                mids.insert(m);
        }
    }
    return std::vector<int>(mids.begin(), mids.end());
}

// ============================================================================
// OFFLINE SMART RIFF GENERATOR (Guitar / Bass / Oud + Companion Track Sync)
// ============================================================================
AiTabComposer::Result runOfflineRiffGenerator(const Song& song, const Track& track,
                                              const std::set<int>& targetSet,
                                              const AiTabComposer::RiffOptions& opts) {
    AiTabComposer::Result res;
    const auto& lib = getScaleLibrary();
    int si = std::clamp(opts.scaleIndex, 0, static_cast<int>(lib.size()) - 1);
    const auto& scDef = lib[static_cast<size_t>(si)];
    int rootPc = ((opts.rootPc % 12) + 12) % 12;

    uint32_t seed = opts.randomSeed != 0 ? opts.randomSeed
        : (static_cast<uint32_t>(juce::Time::getMillisecondCounter()) ^ static_cast<uint32_t>(opts.trackIndex * 2654435761u) ^ 0x9e3779b9u);
    std::mt19937 rng(seed);

    const int numStr = std::max(1, track.getStringCount());
    const bool isBass = (track.clef == ClefType::Bass);
    const bool isOud  = track.isOud;
    const auto styleLow = opts.riffStyle.toLowerCase();
    const bool isMetal = styleLow.contains("metal") || styleLow.contains("djent") || styleLow.contains("chug");
    const bool isFunk  = styleLow.contains("funk") || styleLow.contains("slap");
    const bool isBlues = styleLow.contains("blues");
    const bool isLead  = styleLow.contains("lead") || styleLow.contains("shred") || styleLow.contains("melodic") || styleLow.contains("melodik") || styleLow.contains("taksim");
    const bool isArp   = styleLow.contains("arpeg") || styleLow.contains("arpej");

    // Pick ergonomic string/fret range per instrument & style
    int minStr = 0, maxStr = numStr - 1, minFret = 0, maxFret = std::min(12, track.fretCount), anchorFret = 5;
    if (isBass) {
        minStr = std::max(0, numStr - 4);
        maxStr = numStr - 1;
        minFret = 0;
        maxFret = std::min(12, track.fretCount);
        anchorFret = isFunk ? 5 : 3;
    } else if (isOud) {
        minStr = 0;
        maxStr = std::min(4, numStr - 1);
        minFret = 0;
        maxFret = std::min(10, track.fretCount);
        anchorFret = 3;
    } else if (isLead) {
        minStr = 0;
        maxStr = std::min(3, numStr - 1);
        minFret = 4;
        maxFret = std::min(15, track.fretCount);
        anchorFret = 9;
    } else if (isMetal) {
        minStr = std::max(0, numStr - 3);
        maxStr = numStr - 1;
        minFret = 0;
        maxFret = std::min(10, track.fretCount);
        anchorFret = 3;
    } else {
        minStr = std::max(0, numStr - 4);
        maxStr = numStr - 1;
        minFret = 0;
        maxFret = std::min(12, track.fretCount);
        anchorFret = 5;
    }

    auto pool = buildScaleMidiPool(track, rootPc, si, minStr, maxStr, minFret, maxFret);
    if (pool.size() < 4)
        pool = buildScaleMidiPool(track, rootPc, si, 0, numStr - 1, 0, track.fretCount);
    if (pool.empty()) {
        res.errorMessage = "Secilen dizi icin uygun nota araligi bulunamadi.";
        return res;
    }

    auto findPoolIndexNearest = [&](int targetMidi) -> int {
        int best = 0;
        int bestD = 999;
        for (size_t i = 0; i < pool.size(); ++i) {
            int d = std::abs(pool[i] - targetMidi);
            if (d < bestD) { bestD = d; best = static_cast<int>(i); }
        }
        return best;
    };

    auto findPoolIndexForPc = [&](int targetPc, int preferMidi) -> int {
        int best = -1;
        int bestD = 999;
        for (size_t i = 0; i < pool.size(); ++i) {
            if (((pool[i] % 12) + 12) % 12 == targetPc) {
                int d = std::abs(pool[i] - preferMidi);
                if (d < bestD) { bestD = d; best = static_cast<int>(i); }
            }
        }
        return best >= 0 ? best : findPoolIndexNearest(preferMidi);
    };

    // Analyze companion tracks per target measure!
    std::vector<int> orderedTargets(targetSet.begin(), targetSet.end());
    std::vector<CompanionBarInfo> compInfos(orderedTargets.size());
    bool anyCompanionUsed = false;
    juce::StringArray companionChordsList;
    if (opts.followCompanionTracks) {
        for (size_t idx = 0; idx < orderedTargets.size(); ++idx) {
            compInfos[idx] = analyzeCompanionBar(song, opts.trackIndex, orderedTargets[idx]);
            if (compInfos[idx].hasHarmony) {
                anyCompanionUsed = true;
                companionChordsList.add(compInfos[idx].chordLabel);
            }
        }
    }

    // Build a memorable rhythmic motif cell (quarter-note fractions) based on density & instrument
    struct MotifHit { Duration dur; bool isRest; bool isAccent; bool isPm; bool isHopo; bool isSlide; };
    auto makeRhythmSlots = [&](double capQ, int barIdx, const CompanionBarInfo& comp) -> std::vector<MotifHit> {
        std::vector<MotifHit> hits;
        // Build clean subdivisions that sum strictly to capQ
        double unit = (opts.densityLevel == 2) ? 0.25 : 0.5; // 16th vs 8th grid
        if (opts.densityLevel == 0 && isBass && !isFunk) unit = 0.5;
        if (isOud && opts.densityLevel >= 1) unit = (barIdx % 2 == 1 && opts.densityLevel == 2) ? 0.25 : 0.5;

        int totalSteps = std::max(1, static_cast<int>(std::round(capQ / unit)));
        Duration baseDur = (unit <= 0.26) ? Duration::Sixteenth : Duration::Eighth;

        // If companion track has kick/guitar accents, lock strongly to those beats!
        auto hasCompanionAccentAt = [&](double qPos) {
            for (double aq : comp.accentQuarterPositions)
                if (std::abs(aq - qPos) < 0.09) return true;
            return false;
        };

        std::uniform_real_distribution<float> prob(0.0f, 1.0f);
        int step = 0;
        while (step < totalSteps) {
            double qPos = step * unit;
            int remSteps = totalSteps - step;
            bool onDownbeat = (step == 0);
            bool onQuarter = (std::abs(qPos - std::floor(qPos + 0.001)) < 0.05);
            bool compHit = hasCompanionAccentAt(qPos);

            // Decide if we sustain a longer note (quarter / half) for musical breathing
            bool wantLong = false;
            if (remSteps >= 2 && !isMetal) {
                if (opts.densityLevel == 0 && onQuarter && prob(rng) < 0.65f) wantLong = true;
                else if (opts.densityLevel == 1 && (onDownbeat || step == totalSteps - 2) && prob(rng) < 0.35f) wantLong = true;
                else if (isOud && (step == totalSteps - 2) && prob(rng) < 0.55f) wantLong = true;
            }

            if (wantLong && remSteps >= 2) {
                Duration d = (unit <= 0.26) ? Duration::Eighth : Duration::Quarter;
                hits.push_back({ d, false, onDownbeat || compHit, false, false, false });
                step += 2;
                continue;
            }

            // Occasional musical rest for funk/groove/rock pocket (never on beat 0)
            bool rest = false;
            if (!onDownbeat && !compHit) {
                float restChance = isFunk ? 0.28f : (opts.densityLevel == 0 ? 0.26f : (isMetal ? 0.08f : 0.14f));
                if (prob(rng) < restChance) rest = true;
            }

            bool pm = isMetal && !onDownbeat && !rest && (prob(rng) < 0.62f);
            bool hopo = !rest && !pm && remSteps > 1 && (isLead || isOud || isBlues) && (prob(rng) < 0.24f);
            bool slide = !rest && !pm && !hopo && remSteps > 1 && (isOud || isBass || isBlues) && (prob(rng) < 0.14f);

            hits.push_back({ baseDur, rest, onDownbeat || compHit || onQuarter, pm, hopo, slide });
            step += 1;
        }
        return hits;
    };

    // Reuse bar-0 rhythmic motif on bar-2 for catchy musical repetition (A - A' - B - turnaround)!
    std::vector<MotifHit> motifA;
    std::vector<int> motifContour; // Scale-step offsets relative to bar root
    std::uniform_int_distribution<int> stepDist(-2, 2);
    std::uniform_real_distribution<float> prob(0.0f, 1.0f);

    int preferCenterMidi = pool[pool.size() / 2];
    if (isBass || isMetal) preferCenterMidi = pool[std::min(pool.size() - 1, pool.size() / 4)];

    for (size_t idx = 0; idx < orderedTargets.size(); ++idx) {
        int mIdx = orderedTargets[idx];
        const auto& origMeas = track.measures[static_cast<size_t>(mIdx)];
        Measure generated;
        generated.timeSigNumerator = origMeas.timeSigNumerator;
        generated.timeSigDenominator = origMeas.timeSigDenominator;
        generated.tempoOverride = origMeas.tempoOverride;
        generated.markerText = origMeas.markerText;

        const auto& comp = compInfos[idx];
        int barRootPc = (comp.hasHarmony && comp.rootPc >= 0) ? comp.rootPc : rootPc;
        // If no companion harmony, create musical root movement across 4-bar phrases (I -> I/bIII -> IV/VI -> V/bVII)
        if (!comp.hasHarmony && orderedTargets.size() >= 2) {
            auto ivs = extractScaleIntervals(si);
            int degChoice = 0;
            int posIn4 = static_cast<int>(idx) % 4;
            if (posIn4 == 1 && ivs.size() >= 6) degChoice = (prob(rng) < 0.5f) ? 0 : 5;
            else if (posIn4 == 2 && ivs.size() >= 4) degChoice = 3;
            else if (posIn4 == 3 && ivs.size() >= 5) degChoice = (prob(rng) < 0.5f) ? 4 : static_cast<int>(ivs.size()) - 1;
            barRootPc = (rootPc + ivs[static_cast<size_t>(degChoice)]) % 12;
        }

        int nextBarRootPc = rootPc;
        if (idx + 1 < orderedTargets.size() && compInfos[idx + 1].hasHarmony && compInfos[idx + 1].rootPc >= 0)
            nextBarRootPc = compInfos[idx + 1].rootPc;

        auto slots = (idx == 2 && !motifA.empty() && std::abs(origMeas.getCapacityInQuarters() - track.measures[static_cast<size_t>(orderedTargets[0])].getCapacityInQuarters()) < 0.05)
            ? motifA
            : makeRhythmSlots(origMeas.getCapacityInQuarters(), static_cast<int>(idx), comp);
        if (idx == 0) motifA = slots;

        int barRootIdx = findPoolIndexForPc(barRootPc, preferCenterMidi);
        int curPoolIdx = barRootIdx;
        bool isLastBar = (idx + 1 == orderedTargets.size());

        for (size_t hi = 0; hi < slots.size(); ++hi) {
            const auto& h = slots[hi];
            Beat beat;
            beat.duration = h.dur;
            beat.isRest = h.isRest;

            if (!h.isRest) {
                if (hi == 0) {
                    // Anchor bar start cleanly on bar root (locks Bass/Guitar/Oud to harmony!)
                    curPoolIdx = barRootIdx;
                } else if (hi + 1 == slots.size() && !isLastBar) {
                    // Smooth voice-leading approach tone into next bar's root!
                    int nextIdx = findPoolIndexForPc(nextBarRootPc, pool[static_cast<size_t>(curPoolIdx)]);
                    if (nextIdx > curPoolIdx) curPoolIdx = std::max(0, nextIdx - 1);
                    else if (nextIdx < curPoolIdx) curPoolIdx = std::min(static_cast<int>(pool.size()) - 1, nextIdx + 1);
                    else curPoolIdx = std::clamp(barRootIdx + (prob(rng) < 0.5f ? 1 : -1), 0, static_cast<int>(pool.size()) - 1);
                } else if (isLastBar && hi + 1 == slots.size()) {
                    // Resolve final beat onto tonic / karar!
                    curPoolIdx = findPoolIndexForPc(rootPc, pool[static_cast<size_t>(curPoolIdx)]);
                } else if (isBass) {
                    // Bass idiom: root, fifth (+4 steps), octave (+7 steps), or passing scale tone
                    float r = prob(rng);
                    if (h.isAccent && r < 0.58f)
                        curPoolIdx = barRootIdx;
                    else if (r < 0.78f)
                        curPoolIdx = findPoolIndexForPc((barRootPc + 7) % 12, pool[static_cast<size_t>(barRootIdx)] + 7);
                    else if (r < 0.88f && (isFunk || opts.densityLevel >= 1))
                        curPoolIdx = findPoolIndexNearest(pool[static_cast<size_t>(barRootIdx)] + 12);
                    else
                        curPoolIdx = std::clamp(curPoolIdx + stepDist(rng), 0, static_cast<int>(pool.size()) - 1);
                } else if (isOud) {
                    // Oud makam seyr: predominantly stepwise conjunct motion with occasional 3rd/4th leap & tonic pedal!
                    float r = prob(rng);
                    if (r < 0.22f) curPoolIdx = barRootIdx;
                    else if (r < 0.78f) curPoolIdx = std::clamp(curPoolIdx + (prob(rng) < 0.52f ? 1 : -1), 0, static_cast<int>(pool.size()) - 1);
                    else curPoolIdx = std::clamp(curPoolIdx + (prob(rng) < 0.5f ? 2 : -2), 0, static_cast<int>(pool.size()) - 1);
                } else if (isMetal) {
                    // Metal pedal riff: alternate low palm-muted root pedal with melodic scale/power-chord hits
                    if (h.isPm) curPoolIdx = barRootIdx;
                    else curPoolIdx = std::clamp(barRootIdx + std::abs(stepDist(rng)) + 1, 0, static_cast<int>(pool.size()) - 1);
                } else if (isArp) {
                    // Arpeggiated chord tones (1 -> 3 -> 5 -> 8 -> 5 -> 3)
                    static const int arpOffsets[] = { 0, 2, 4, 7, 4, 2, 5, 4 };
                    int off = arpOffsets[hi % 8];
                    curPoolIdx = std::clamp(barRootIdx + off, 0, static_cast<int>(pool.size()) - 1);
                } else {
                    // Classic Guitar Rock / Blues / Lead riff with catchy contour reuse
                    if (idx == 0) {
                        int delta = stepDist(rng);
                        curPoolIdx = std::clamp(curPoolIdx + delta, 0, static_cast<int>(pool.size()) - 1);
                        motifContour.push_back(curPoolIdx - barRootIdx);
                    } else if (idx == 2 && hi - 1 < motifContour.size()) {
                        curPoolIdx = std::clamp(barRootIdx + motifContour[hi - 1], 0, static_cast<int>(pool.size()) - 1);
                    } else {
                        curPoolIdx = std::clamp(curPoolIdx + stepDist(rng), 0, static_cast<int>(pool.size()) - 1);
                    }
                }

                int chosenMidi = pool[static_cast<size_t>(curPoolIdx)];
                FretPos pos;
                if (!findBestPlayablePosForPitch(track, chosenMidi, minStr, maxStr, minFret, maxFret, anchorFret, pos))
                    findBestPlayablePosForPitch(track, chosenMidi, 0, numStr - 1, 0, track.fretCount, anchorFret, pos);

                auto& n = beat.setNote(pos.stringIdx, pos.fret);
                n.isPalmMute = h.isPm;
                n.isHammerOnPullOff = h.isHopo;
                if (h.isSlide) n.slideType = SlideType::LegatoSlide;
                if (isLastBar && hi + 1 == slots.size() && (isLead || isOud || isBlues))
                    n.isVibrato = true;
                if (isFunk && !h.isAccent && prob(rng) < 0.22f)
                    n.isGhost = true;

                // On Rock/Metal non-PM strong hits on Guitar, optionally add a punchy 5th power-chord dyad!
                if (!isBass && !isOud && !isLead && !isArp && (isMetal || styleLow.contains("rock")) && h.isAccent && !h.isPm && pos.stringIdx > 0) {
                    FretPos fifthPos;
                    if (findBestPlayablePosForPitch(track, chosenMidi + 7, pos.stringIdx - 1, pos.stringIdx - 1, 0, track.fretCount, pos.fret + 2, fifthPos))
                        beat.setNote(fifthPos.stringIdx, fifthPos.fret);
                }
            }

            generated.beats.push_back(std::move(beat));
        }

        generated.normalizeToCapacity();
        for (const auto& b : generated.beats)
            res.totalNotesGenerated += static_cast<int>(b.notes.size());
        res.filledMeasures.emplace_back(mIdx, std::move(generated));
    }

    juce::String scName = juce::String(pitchClassNameSharp(rootPc)) + " " + juce::String::fromUTF8(scDef.nameTr);
    res.success = true;
    res.musicalExplanation = scName + " dizisi uzerinde " + opts.riffStyle + " stilinde "
        + (isBass ? "bas riff" : (isOud ? "ud ezgisi/riff" : "gitar riff")) + " uretildi."
        + (anyCompanionUsed ? (" (Diger kanallardaki akor/armoni takip edildi: " + companionChordsList.joinIntoString(" -> ") + ")") : "");
    res.summary = "AI Riff (" + scName + "): " + juce::String(res.filledMeasures.size()) + " olcu, "
                + juce::String(res.totalNotesGenerated) + " nota.";
    return res;
}

// ============================================================================
// OFFLINE SMART STRUM & CHORD PROGRESSION GENERATOR
// ============================================================================
struct PlannedChord {
    int rootPc = 0;
    int qualityIdx = 0;
    juce::String name;
    std::vector<int> frets;
};

int inferDiatonicQualityForScale(int rootPc, int chordRootPc, uint16_t scaleMask, bool wantPower, bool wantSeventh) {
    if (wantPower) return 2; // "5" Power chord
    auto hasRel = [&](int semitonesAboveChordRoot) {
        int pc = (chordRootPc + semitonesAboveChordRoot) % 12;
        int relToScale = (pc - rootPc + 12) % 12;
        return (scaleMask & (1u << relToScale)) != 0;
    };
    bool hasMaj3 = hasRel(4);
    bool hasMin3 = hasRel(3);
    bool hasP5   = hasRel(7);
    bool hasDim5 = hasRel(6);
    bool hasMaj7 = hasRel(11);
    bool hasMin7 = hasRel(10);

    if (hasMaj3 && hasP5) {
        if (wantSeventh && hasMaj7) return 4; // maj7
        if (wantSeventh && hasMin7) return 3; // 7
        return 0; // Major
    }
    if (hasMin3 && hasP5) {
        if (wantSeventh && hasMin7) return 5; // m7
        return 1; // Minor
    }
    if (hasMin3 && hasDim5) return wantSeventh ? 14 : 12; // m7b5 or dim
    if (hasMaj3) return 0;
    if (hasMin3) return 1;
    return 2; // Power chord fallback
}

// Analyzes all non-percussion companion tracks in measure `mIdx` within [startQ, endQ)
// and infers the best-harmonizing chord (respecting Bass root, melody notes, explicit chord symbols,
// user's Key/Scale, and selected progression vibe/voicing).
PlannedChord inferCompanionChordForWindow(const Song& song,
                                          int activeTrackIndex,
                                          int mIdx,
                                          double startQ,
                                          double endQ,
                                          int scaleRootPc,
                                          uint16_t scaleMask,
                                          bool wantPower,
                                          bool wantSeventh,
                                          bool isBallad,
                                          bool& outHasCompanion) {
    outHasCompanion = false;
    std::array<double, 12> pcWeights {};
    int bassLowestMidi = 999, bassLowestPc = -1;
    int anyLowestMidi  = 999, anyLowestPc  = -1;
    int explicitRoot = -1, explicitQual = 0;

    for (size_t ti = 0; ti < song.tracks.size(); ++ti) {
        if (static_cast<int>(ti) == activeTrackIndex) continue;
        const auto& other = song.tracks[ti];
        if (other.isPercussion) continue;
        if (mIdx < 0 || mIdx >= static_cast<int>(other.measures.size())) continue;
        const auto& meas = other.measures[static_cast<size_t>(mIdx)];
        if (AiTabComposer::isMeasureEmpty(meas)) continue;

        const bool otherIsBass = (other.clef == ClefType::Bass);
        double posQ = 0.0;
        for (const auto& b : meas.beats) {
            double bl = b.getQuarterLength();
            double ovStart = std::max(posQ, startQ);
            double ovEnd   = std::min(posQ + bl, endQ);
            double ov = ovEnd - ovStart;
            if (ov > 0.01 && !b.isRest && !b.notes.empty()) {
                // Honor explicit chord symbol if companion track already specifies one
                if (explicitRoot < 0 && b.chordName.isNotEmpty() && posQ >= startQ - 0.05 && posQ < endQ - 0.05) {
                    juce::String qPart;
                    int pRoot = parseRootPcFromChordSymbol(b.chordName, qPart);
                    if (pRoot >= 0) {
                        explicitRoot = pRoot;
                        explicitQual = mapQualitySymbolToIndex(qPart);
                    }
                }

                const bool nearWindowStart = std::abs(posQ - startQ) < 0.08;
                const bool onWholeBeat = std::abs(posQ - std::round(posQ)) < 0.06;
                double posMult = (nearWindowStart ? 1.9 : (onWholeBeat ? 1.25 : 1.0));
                if (otherIsBass) posMult *= 1.75;

                for (const auto& n : b.notes) {
                    if (n.isDead) continue;
                    int midi = other.getMidiNoteFor(n.stringIndex, n.fret);
                    int pc = ((midi % 12) + 12) % 12;
                    double w = ov * posMult * (n.isTied ? 0.85 : 1.0);
                    pcWeights[static_cast<size_t>(pc)] += w;

                    if (otherIsBass && midi < bassLowestMidi && posQ < startQ + 1.05) {
                        bassLowestMidi = midi;
                        bassLowestPc = pc;
                    }
                    if (midi < anyLowestMidi && posQ < startQ + 1.05) {
                        anyLowestMidi = midi;
                        anyLowestPc = pc;
                    }
                }
            }
            posQ += bl;
        }
    }

    double totalW = 0.0;
    for (double w : pcWeights) totalW += w;

    if (explicitRoot >= 0) {
        outHasCompanion = true;
        int qi = wantPower ? 2 : explicitQual;
        return { explicitRoot, qi, formatChordName(explicitRoot, qi), {} };
    }

    if (totalW <= 0.001) {
        outHasCompanion = false;
        return {};
    }

    outHasCompanion = true;

    std::vector<int> candidateQualities;
    if (wantPower) {
        candidateQualities = { 2 };
    } else if (wantSeventh) {
        candidateQualities = { 0, 1, 3, 4, 5, 12, 14 };
    } else if (isBallad) {
        candidateQualities = { 0, 1, 10, 7, 8, 5, 4, 12 };
    } else {
        candidateQualities = { 0, 1, 3, 5, 4, 7, 8, 12 };
    }

    const auto& quals = getChordQualities();
    int bestRoot = (bassLowestPc >= 0) ? bassLowestPc : ((anyLowestPc >= 0) ? anyLowestPc : scaleRootPc);
    int bestQi = wantPower ? 2 : inferDiatonicQualityForScale(scaleRootPc, bestRoot, scaleMask, wantPower, wantSeventh);
    double bestScore = -1e12;

    for (int r = 0; r < 12; ++r) {
        const bool rootInScale = (scaleMask & (1u << ((r - scaleRootPc + 12) % 12))) != 0;
        for (int qi : candidateQualities) {
            const auto& qDef = quals[static_cast<size_t>(qi)];
            const uint16_t mask = qDef.allowedMask;

            double matchedW = 0.0;
            double clashW = 0.0;
            for (int pc = 0; pc < 12; ++pc) {
                double w = pcWeights[static_cast<size_t>(pc)];
                if (w <= 0.0) continue;
                int rel = (pc - r + 12) % 12;
                if ((mask & (1u << rel)) != 0) {
                    matchedW += w;
                } else {
                    // Penalize direct 3rd/5th clashes heavily (e.g. minor 3rd melody against a major chord)
                    bool hardClash = (rel == 3 && (mask & (1u << 4)) != 0)
                                  || (rel == 4 && (mask & (1u << 3)) != 0)
                                  || (rel == 6 && (mask & (1u << 7)) != 0)
                                  || (rel == 1); // minor 2nd rub against root
                    clashW += w * (hardClash ? 2.5 : 0.55);
                }
            }

            // Reward how many distinct tones of the chord are actually sounded in companion tracks
            int tonesPresent = 0, tonesTotal = 0;
            int tonesInScale = 0;
            for (int iv = 0; iv < 12; ++iv) {
                if ((mask & (1u << iv)) == 0) continue;
                tonesTotal++;
                int pc = (r + iv) % 12;
                if (pcWeights[static_cast<size_t>(pc)] > 0.0) tonesPresent++;
                int relScale = (pc - scaleRootPc + 12) % 12;
                if ((scaleMask & (1u << relScale)) != 0) tonesInScale++;
            }

            double score = matchedW * 1.65 - clashW;
            if (tonesTotal > 0)
                score += (static_cast<double>(tonesPresent) / static_cast<double>(tonesTotal)) * totalW * 0.25;

            // Strong anchor to bass / lowest sounding note
            if (bassLowestPc >= 0 && r == bassLowestPc)
                score += totalW * 0.58;
            else if (anyLowestPc >= 0 && r == anyLowestPc)
                score += totalW * 0.28;

            score += pcWeights[static_cast<size_t>(r)] * 0.20;

            // Diatonic fit with user's chosen Key & Scale
            if (tonesTotal > 0) {
                if (tonesInScale == tonesTotal)
                    score += totalW * 0.34;
                else
                    score -= static_cast<double>(tonesTotal - tonesInScale) * totalW * 0.14;
            }
            if (rootInScale)
                score += totalW * 0.08;

            // Musical style / simplicity tie-breakers
            if (qi == 0 || qi == 1) score += totalW * 0.05;
            if (wantSeventh && (qi == 3 || qi == 4 || qi == 5 || qi == 14))
                score += totalW * 0.09;
            if (isBallad && qi == 10 && tonesInScale == tonesTotal)
                score += totalW * 0.06;
            if (qi == 12 || qi == 14) {
                // Only pick dim / m7b5 if b5 is actually present or triad clashes
                int dim5Pc = (r + 6) % 12;
                if (pcWeights[static_cast<size_t>(dim5Pc)] <= 0.0)
                    score -= totalW * 0.14;
            }

            if (score > bestScore) {
                bestScore = score;
                bestRoot = r;
                bestQi = qi;
            }
        }
    }

    return { bestRoot, bestQi, formatChordName(bestRoot, bestQi), {} };
}

AiTabComposer::Result runOfflineStrumGenerator(const Song& song, const Track& track,
                                               const std::set<int>& targetSet,
                                               const AiTabComposer::StrumOptions& opts) {
    AiTabComposer::Result res;
    const auto& lib = getScaleLibrary();
    int si = std::clamp(opts.scaleIndex, 0, static_cast<int>(lib.size()) - 1);
    const auto& scDef = lib[static_cast<size_t>(si)];
    int rootPc = ((opts.rootPc % 12) + 12) % 12;
    auto scaleIvs = extractScaleIntervals(si);

    uint32_t seed = opts.randomSeed != 0 ? opts.randomSeed
        : (static_cast<uint32_t>(juce::Time::getMillisecondCounter()) ^ 0x517cc1b7u);
    std::mt19937 rng(seed);

    const auto vibeLow = opts.progressionVibe.toLowerCase();
    const bool wantPower   = (opts.voicingStyle == 2) || vibeLow.contains("metal");
    const bool wantBarre   = (opts.voicingStyle == 1);
    const bool wantSeventh = vibeLow.contains("jazz") || vibeLow.contains("caz") || vibeLow.contains("neo-soul") || vibeLow.contains("funk");
    const bool isBallad    = vibeLow.contains("ballad") || vibeLow.contains("emotional") || vibeLow.contains("duygusal");
    const bool isOriental  = vibeLow.contains("oriental") || vibeLow.contains("oryantal") || vibeLow.contains("hicaz") || scDef.isMakam;

    std::vector<int> orderedTargets(targetSet.begin(), targetSet.end());
    std::vector<PlannedChord> progression;

    // 1) Parse optional custom progression ("Em - C - G - D" or "Em->C->G->D") if user entered one
    if (opts.customProgression.trim().isNotEmpty()) {
        juce::String normalized = opts.customProgression.replace("->", " ").replace(">", " ").replace("-", " ").replace(",", " ").replace("|", " ");
        juce::StringArray tokens;
        tokens.addTokens(normalized, " \t\r\n", "");
        tokens.removeEmptyStrings();
        for (const auto& tok : tokens) {
            juce::String qPart;
            int pc = parseRootPcFromChordSymbol(tok, qPart);
            if (pc >= 0) {
                int qi = wantPower ? 2 : mapQualitySymbolToIndex(qPart);
                progression.push_back({ pc, qi, formatChordName(pc, qi), {} });
            }
        }
    }

    // 2) Build a scale-native progression as primary (or as seamless fallback for bars with empty companion tracks)
    if (progression.empty()) {
        bool isMinorFeel = ((scDef.mask & (1u << 3)) != 0) && ((scDef.mask & (1u << 4)) == 0);
        bool isHicazFeel = ((scDef.mask & (1u << 1)) != 0) && ((scDef.mask & (1u << 4)) != 0);

        std::vector<std::vector<int>> degreeTemplates;
        if (isHicazFeel || isOriental) {
            // Iconic Hicaz / Andalusian / Anatolian chord degree progressions (0-based into scaleIvs)
            degreeTemplates = {
                { 0, 1, 6, 0 }, // I - bII - bvii - I
                { 0, 1, 0, 6 }, // I - bII - I - bvii
                { 0, 3, 1, 0 }, // I - iv - bII - I
                { 0, 6, 5, 0 }  // I - bvii - bVI - I
            };
        } else if (isMinorFeel) {
            if (isBallad) {
                degreeTemplates = {
                    { 0, 5, 2, 6 }, // i - VI - III - VII
                    { 0, 3, 5, 4 }, // i - iv - VI - v
                    { 0, 6, 5, 3 }  // i - VII - VI - iv
                };
            } else if (wantPower) {
                degreeTemplates = {
                    { 0, 5, 6, 0 }, // i - VI - VII - i
                    { 0, 2, 3, 5 }, // i - III - iv - VI
                    { 0, 6, 5, 4 }  // i - VII - VI - v
                };
            } else {
                degreeTemplates = {
                    { 0, 5, 2, 6 }, // i - VI - III - VII (classic Em-C-G-D)
                    { 0, 3, 6, 2 }, // i - iv - VII - III
                    { 0, 6, 5, 6 }, // i - VII - VI - VII
                    { 0, 2, 6, 3 }  // i - III - VII - iv
                };
            }
        } else {
            if (wantSeventh) {
                degreeTemplates = {
                    { 1, 4, 0, 5 }, // ii7 - V7 - Imaj7 - vi7
                    { 0, 5, 1, 4 }, // Imaj7 - vi7 - ii7 - V7
                    { 3, 2, 1, 0 }  // IVmaj7 - iii7 - ii7 - Imaj7
                };
            } else if (isBallad) {
                degreeTemplates = {
                    { 5, 3, 0, 4 }, // vi - IV - I - V
                    { 0, 4, 5, 3 }, // I - V - vi - IV
                    { 0, 2, 3, 4 }  // I - iii - IV - V
                };
            } else {
                degreeTemplates = {
                    { 0, 4, 5, 3 }, // I - V - vi - IV
                    { 0, 3, 4, 0 }, // I - IV - V - I
                    { 0, 5, 3, 4 }, // I - vi - IV - V
                    { 0, 3, 5, 4 }  // I - IV - vi - V
                };
            }
        }

        const auto& tpl = degreeTemplates[rng() % degreeTemplates.size()];
        for (size_t i = 0; i < orderedTargets.size(); ++i) {
            int deg = tpl[i % tpl.size()] % static_cast<int>(scaleIvs.size());
            int cRoot = (rootPc + scaleIvs[static_cast<size_t>(deg)]) % 12;
            int qi = inferDiatonicQualityForScale(rootPc, cRoot, scDef.mask, wantPower, wantSeventh);
            // Optional ballad color: add9 / sus2 occasionally on tonic/subdominant
            if (isBallad && !wantPower && qi == 0 && (rng() % 3 == 0))
                qi = 10; // add9
            progression.push_back({ cRoot, qi, formatChordName(cRoot, qi), {} });
        }
    }

    // 2b) Resolve exact per-bar chord plan (chordA + optional split chordB),
    // optionally harmonizing directly to notes in other tracks when opts.followCompanionTracks is enabled!
    const int totalBars = static_cast<int>(orderedTargets.size());
    const bool splitBars = (opts.chordsPerBar == 2);
    const bool autoSplit = (opts.chordsPerBar == 0 && totalBars >= 2);
    if ((splitBars || autoSplit) && static_cast<int>(progression.size()) < totalBars * 2 && opts.customProgression.trim().isEmpty()) {
        auto origProg = progression;
        while (static_cast<int>(progression.size()) < totalBars * 2) {
            for (const auto& c : origProg) {
                progression.push_back(c);
                if (static_cast<int>(progression.size()) >= totalBars * 2) break;
            }
        }
    }

    struct BarChordPlan {
        PlannedChord chordA;
        PlannedChord chordB;
        bool split = false;
    };
    std::vector<BarChordPlan> barPlans;
    barPlans.reserve(orderedTargets.size());

    bool anyCompanionHarmonized = false;
    const bool useCompanion = opts.followCompanionTracks && opts.customProgression.trim().isEmpty() && song.tracks.size() > 1;
    size_t fallbackCursor = 0;

    for (size_t idx = 0; idx < orderedTargets.size(); ++idx) {
        int mIdx = orderedTargets[idx];
        const auto& origMeas = track.measures[static_cast<size_t>(mIdx)];
        const double capQ = origMeas.getCapacityInQuarters();

        BarChordPlan plan;
        bool defaultSplit = splitBars || (autoSplit && (idx == orderedTargets.size() - 1) && capQ >= 3.9);
        PlannedChord fbA = progression[fallbackCursor % progression.size()];
        fallbackCursor++;
        PlannedChord fbB = defaultSplit ? progression[fallbackCursor % progression.size()] : fbA;
        if (defaultSplit) fallbackCursor++;

        if (useCompanion) {
            if ((splitBars || autoSplit) && capQ >= 3.0) {
                bool hasA = false, hasB = false;
                auto compA = inferCompanionChordForWindow(song, opts.trackIndex, mIdx, 0.0, capQ * 0.5,
                                                          rootPc, scDef.mask, wantPower, wantSeventh, isBallad, hasA);
                auto compB = inferCompanionChordForWindow(song, opts.trackIndex, mIdx, capQ * 0.5, capQ,
                                                          rootPc, scDef.mask, wantPower, wantSeventh, isBallad, hasB);
                if (hasA || hasB) {
                    anyCompanionHarmonized = true;
                    plan.chordA = hasA ? compA : compB;
                    plan.chordB = hasB ? compB : plan.chordA;
                    bool chordChanged = (plan.chordA.rootPc != plan.chordB.rootPc)
                                     || (plan.chordA.qualityIdx != plan.chordB.qualityIdx);
                    plan.split = splitBars ? chordChanged || (hasA && hasB) : chordChanged;
                    if (!plan.split) plan.chordB = plan.chordA;
                } else {
                    plan.chordA = fbA;
                    plan.chordB = fbB;
                    plan.split = defaultSplit;
                }
            } else {
                bool hasFull = false;
                auto compFull = inferCompanionChordForWindow(song, opts.trackIndex, mIdx, 0.0, capQ,
                                                             rootPc, scDef.mask, wantPower, wantSeventh, isBallad, hasFull);
                if (hasFull) {
                    anyCompanionHarmonized = true;
                    plan.chordA = compFull;
                    plan.chordB = compFull;
                    plan.split = false;
                } else {
                    plan.chordA = fbA;
                    plan.chordB = fbB;
                    plan.split = defaultSplit;
                }
            }
        } else {
            plan.chordA = fbA;
            plan.chordB = fbB;
            plan.split = defaultSplit;
        }
        barPlans.push_back(std::move(plan));
    }

    // 3) Compute playable, voice-led voicings for every chord on the active track's exact tuning!
    int prevCenterFret = wantBarre ? 5 : 2;
    auto assignVoicing = [&](PlannedChord& ch) {
        auto voicings = generateChordVoicings(track, ch.rootPc, ch.qualityIdx, -1, 10);
        if (voicings.empty())
            voicings = generateChordVoicings(track, ch.rootPc, 2, -1, 6); // Power chord fallback
        if (!voicings.empty()) {
            const ChordVoicing* chosen = &voicings.front();
            double bestScore = -1e9;
            for (const auto& v : voicings) {
                bool hasOpen = false;
                int sumF = 0, cnt = 0;
                for (int f : v.frets) {
                    if (f == 0) hasOpen = true;
                    if (f > 0) { sumF += f; cnt++; }
                }
                int avgF = cnt > 0 ? (sumF / cnt) : 0;
                double sc = v.playabilityScore - std::abs(avgF - prevCenterFret) * 1.4;
                if (!wantBarre && hasOpen) sc += 6.0;
                if (wantBarre && !hasOpen && v.baseFret >= 2) sc += 8.0;
                if (sc > bestScore) { bestScore = sc; chosen = &v; }
            }
            ch.frets = chosen->frets;
            int sumF = 0, cnt = 0;
            for (int f : ch.frets) if (f > 0) { sumF += f; cnt++; }
            if (cnt > 0) prevCenterFret = sumF / cnt;
        }
    };

    for (auto& bp : barPlans) {
        assignVoicing(bp.chordA);
        if (bp.split)
            assignVoicing(bp.chordB);
        else
            bp.chordB = bp.chordA;
    }

    // 4) Rich, Authentic Rhythmic Strumming & Picking Pattern Engine (10 distinct musical styles + Bar-4 turnaround!)
    enum class StrumStepType {
        DownFull,     // Full chord downstrum (low -> high)
        DownLow,      // Lower 3-4 strings punchy downstrum
        DownPm,       // Palm-muted tight downstrum
        UpLight,      // Top 3-4 treble strings light upstrum
        UpAccent,     // Top 4 strings punchy syncopated upstrum
        UpStaccato,   // Crisp short reggae/funk staccato upstrum
        MuteChuck,    // Percussive muted X chuck/slap across middle/top strings
        BassRoot,     // Pluck lowest root string only (Boom-Chicka / Ballad)
        BassAlt,      // Pluck 2nd lowest string / 5th (Boom-Chicka alt bass)
        ArpMid,       // Arpeggio middle string pluck (Ballad broken chord)
        ArpHigh,      // Arpeggio top 2 strings pluck (Ballad broken chord)
        Tie,          // Syncopated tied sustain from previous strum
        Rest          // Musical silence
    };
    struct StrumStep {
        Duration dur;
        StrumStepType type;
        int velBase;         // Target dynamic velocity (natural guitarist accent curve!)
        int customBrushDiv;  // 0 = use opts.strumDuration, otherwise override (e.g. 16 slow brush, 64 fast rasgueado)
    };

    auto buildPatternForMeasure = [&](double capQ, int barIndexInPhrase, bool isLastBar) -> std::vector<StrumStep> {
        const int pid = std::clamp(opts.patternId, 1, 10);

        // Adapt cleanly to 3/4 or 6/8 time signatures!
        if (std::abs(capQ - 3.0) < 0.08) {
            if (pid == 4 || pid == 7) {
                // 3/4 Folk / Ballad Boom-Chicka / Waltz: Bass -> D -> U -> D -> U
                return {
                    { Duration::Quarter, StrumStepType::BassRoot, 102, 0 },
                    { Duration::Eighth,  StrumStepType::DownFull, 90,  0 },
                    { Duration::Eighth,  StrumStepType::UpLight,  74,  0 },
                    { Duration::Eighth,  StrumStepType::DownFull, 88,  0 },
                    { Duration::Eighth,  StrumStepType::UpLight,  76,  0 }
                };
            }
            return {
                { Duration::Quarter, StrumStepType::DownFull,  106, 0 },
                { Duration::Eighth,  StrumStepType::DownFull,  88,  0 },
                { Duration::Eighth,  StrumStepType::UpLight,   74,  0 },
                { Duration::Eighth,  StrumStepType::MuteChuck, 92,  0 },
                { Duration::Eighth,  StrumStepType::UpAccent,  86,  0 }
            };
        }

        switch (pid) {
            case 1: {
                // 1) Campfire / Acoustic Pop: D - D U - U D U (with lively 16th-note D-U turnaround on Bar 4!)
                if (isLastBar) {
                    return {
                        { Duration::Quarter,   StrumStepType::DownFull, 108, 0 },
                        { Duration::Eighth,    StrumStepType::DownFull, 90,  0 },
                        { Duration::Eighth,    StrumStepType::UpLight,  78,  0 },
                        { Duration::Eighth,    StrumStepType::Tie,      0,   0 },
                        { Duration::Eighth,    StrumStepType::UpAccent, 98,  0 },
                        { Duration::Eighth,    StrumStepType::DownFull, 94,  0 },
                        { Duration::Sixteenth, StrumStepType::DownLow,  82,  64 },
                        { Duration::Sixteenth, StrumStepType::UpAccent, 92,  64 }
                    };
                }
                return {
                    { Duration::Quarter, StrumStepType::DownFull, 108, 0 },
                    { Duration::Eighth,  StrumStepType::DownFull, 90,  0 },
                    { Duration::Eighth,  StrumStepType::UpLight,  76,  0 },
                    { Duration::Eighth,  StrumStepType::Tie,      0,   0 },
                    { Duration::Eighth,  StrumStepType::UpAccent, 98,  0 },
                    { Duration::Eighth,  StrumStepType::DownFull, 92,  0 },
                    { Duration::Eighth,  StrumStepType::UpLight,  78,  0 }
                };
            }

            case 2: {
                // 2) Syncopated Pop w/ Percussive Muted Chuck (X): D - D U X U D U (real acoustic pop slap!)
                return {
                    { Duration::Quarter,   StrumStepType::DownFull,  108, 0 },
                    { Duration::Eighth,    StrumStepType::DownLow,   88,  0 },
                    { Duration::Eighth,    StrumStepType::UpLight,   78,  0 },
                    { Duration::Eighth,    StrumStepType::MuteChuck, 96,  64 },
                    { Duration::Eighth,    StrumStepType::UpAccent,  96,  0 },
                    { Duration::Eighth,    StrumStepType::DownFull,  90,  0 },
                    { Duration::Sixteenth, StrumStepType::UpLight,   74,  64 },
                    { Duration::Sixteenth, StrumStepType::UpAccent,  86,  64 }
                };
            }

            case 3: {
                // 3) Modern 16th-Note Acoustic / Indie Groove (rich 16th subdivisions & ghost upstrokes!)
                return {
                    { Duration::Eighth,    StrumStepType::DownFull,  108, 0 },
                    { Duration::Sixteenth, StrumStepType::DownLow,   76,  64 },
                    { Duration::Sixteenth, StrumStepType::UpLight,   72,  64 },
                    { Duration::Eighth,    StrumStepType::MuteChuck, 94,  64 },
                    { Duration::Eighth,    StrumStepType::UpAccent,  96,  0 },
                    { Duration::Eighth,    StrumStepType::Tie,       0,   0 },
                    { Duration::Sixteenth, StrumStepType::DownLow,   82,  64 },
                    { Duration::Sixteenth, StrumStepType::UpLight,   76,  64 },
                    { Duration::Eighth,    StrumStepType::DownFull,  96,  0 },
                    { Duration::Sixteenth, StrumStepType::DownLow,   78,  64 },
                    { Duration::Sixteenth, StrumStepType::UpAccent,  90,  64 }
                };
            }

            case 4: {
                // 4) Country / Folk Boom-Chicka (Alternating Bass Pluck + Treble Strum-Up!)
                return {
                    { Duration::Quarter, StrumStepType::BassRoot, 104, 0 },
                    { Duration::Eighth,  StrumStepType::DownFull, 92,  0 },
                    { Duration::Eighth,  StrumStepType::UpLight,  76,  0 },
                    { Duration::Quarter, StrumStepType::BassAlt,  96,  0 },
                    { Duration::Eighth,  StrumStepType::DownFull, 94,  0 },
                    { Duration::Eighth,  StrumStepType::UpLight,  78,  0 }
                };
            }

            case 5: {
                // 5) Driving Rock / Punk 8th Push (Palm-muted chugs + ringing chord accents on 1, 2.5, 4!)
                return {
                    { Duration::Eighth, StrumStepType::DownFull, 112, 64 },
                    { Duration::Eighth, StrumStepType::DownPm,   82,  64 },
                    { Duration::Eighth, StrumStepType::DownPm,   84,  64 },
                    { Duration::Eighth, StrumStepType::DownFull, 108, 64 },
                    { Duration::Eighth, StrumStepType::DownPm,   80,  64 },
                    { Duration::Eighth, StrumStepType::UpAccent, 96,  64 },
                    { Duration::Eighth, StrumStepType::DownFull, 106, 64 },
                    { Duration::Eighth, StrumStepType::UpLight,  84,  64 }
                };
            }

            case 6: {
                // 6) Funk / R&B 16th Scratch Groove (staccato chord stabs + crisp 16th X scratches!)
                return {
                    { Duration::Sixteenth, StrumStepType::DownFull,   106, 64 },
                    { Duration::Sixteenth, StrumStepType::MuteChuck,  74,  128 },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 94,  64 },
                    { Duration::Sixteenth, StrumStepType::MuteChuck,  72,  128 },
                    { Duration::Sixteenth, StrumStepType::MuteChuck,  92,  128 },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 98,  64 },
                    { Duration::Sixteenth, StrumStepType::DownLow,    88,  64 },
                    { Duration::Sixteenth, StrumStepType::MuteChuck,  74,  128 },
                    { Duration::Sixteenth, StrumStepType::Rest,       0,   0  },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 100, 64 },
                    { Duration::Sixteenth, StrumStepType::MuteChuck,  76,  128 },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 92,  64 },
                    { Duration::Sixteenth, StrumStepType::MuteChuck,  94,  128 },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 88,  64 },
                    { Duration::Sixteenth, StrumStepType::DownFull,   102, 64 },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 90,  64 }
                };
            }

            case 7: {
                // 7) Ballad / Arpeggiated Pick + Gentle Brush (Bass -> Arp -> Slow Brush -> Up -> Arp!)
                if (barIndexInPhrase % 2 == 0) {
                    return {
                        { Duration::Eighth,  StrumStepType::BassRoot, 98,  0 },
                        { Duration::Eighth,  StrumStepType::ArpMid,   82,  0 },
                        { Duration::Eighth,  StrumStepType::ArpHigh,  86,  0 },
                        { Duration::Eighth,  StrumStepType::ArpMid,   78,  0 },
                        { Duration::Quarter, StrumStepType::DownFull, 94,  16 }, // Lush slow brush!
                        { Duration::Eighth,  StrumStepType::DownLow,  80,  32 },
                        { Duration::Eighth,  StrumStepType::UpLight,  76,  32 }
                    };
                }
                return {
                    { Duration::Quarter, StrumStepType::DownFull, 96,  16 },
                    { Duration::Eighth,  StrumStepType::ArpHigh,  84,  0 },
                    { Duration::Eighth,  StrumStepType::UpLight,  76,  32 },
                    { Duration::Eighth,  StrumStepType::BassRoot, 92,  0 },
                    { Duration::Eighth,  StrumStepType::ArpMid,   80,  0 },
                    { Duration::Eighth,  StrumStepType::DownFull, 90,  24 },
                    { Duration::Eighth,  StrumStepType::UpLight,  74,  32 }
                };
            }

            case 8: {
                // 8) Metal / Hard Rock Gallop Power Strum (8th + 16th-16th gallop with PM + ringing accents!)
                return {
                    { Duration::Eighth,    StrumStepType::DownFull, 114, 64 },
                    { Duration::Sixteenth, StrumStepType::DownPm,   84,  128 },
                    { Duration::Sixteenth, StrumStepType::DownPm,   86,  128 },
                    { Duration::Eighth,    StrumStepType::DownPm,   90,  128 },
                    { Duration::Sixteenth, StrumStepType::DownPm,   84,  128 },
                    { Duration::Sixteenth, StrumStepType::DownPm,   88,  128 },
                    { Duration::Eighth,    StrumStepType::DownFull, 112, 64 },
                    { Duration::Eighth,    StrumStepType::DownPm,   86,  128 },
                    { Duration::Eighth,    StrumStepType::DownFull, 110, 64 },
                    { Duration::Eighth,    StrumStepType::UpAccent, 98,  64 }
                };
            }

            case 9: {
                // 9) Reggae / Ska Off-Beat Skank (Rest -> Crisp Staccato Upstrum -> Muted Rebound!)
                return {
                    { Duration::Eighth,    StrumStepType::Rest,       0,   0  },
                    { Duration::Eighth,    StrumStepType::UpStaccato, 102, 64 },
                    { Duration::Eighth,    StrumStepType::Rest,       0,   0  },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 100, 64 },
                    { Duration::Sixteenth, StrumStepType::MuteChuck,  74,  128 },
                    { Duration::Eighth,    StrumStepType::Rest,       0,   0  },
                    { Duration::Eighth,    StrumStepType::UpStaccato, 104, 64 },
                    { Duration::Eighth,    StrumStepType::Rest,       0,   0  },
                    { Duration::Sixteenth, StrumStepType::UpStaccato, 98,  64 },
                    { Duration::Sixteenth, StrumStepType::UpLight,    82,  64 }
                };
            }

            case 10:
            default: {
                // 10) Anatolian / Mediterranean Rasgueado Strum (Bass pulse + percussive X + fast 16th flourish!)
                return {
                    { Duration::Eighth,    StrumStepType::DownFull,  108, 32 },
                    { Duration::Eighth,    StrumStepType::UpLight,   78,  64 },
                    { Duration::Eighth,    StrumStepType::DownLow,   92,  32 },
                    { Duration::Eighth,    StrumStepType::MuteChuck, 96,  64 },
                    { Duration::Eighth,    StrumStepType::UpAccent,  96,  64 },
                    { Duration::Eighth,    StrumStepType::DownFull,  98,  32 },
                    { Duration::Sixteenth, StrumStepType::DownLow,   88,  128 },
                    { Duration::Sixteenth, StrumStepType::UpAccent,  94,  128 },
                    { Duration::Eighth,    StrumStepType::DownFull,  102, 32 }
                };
            }
        }
    };

    // Helper to stamp one rhythmic step using a PlannedChord (with real string subsets & dynamic velocity!)
    auto buildBeatForStep = [&](const StrumStep& step, const PlannedChord& chord,
                                bool& chordLabelStamped, double& microRngShift,
                                std::vector<std::pair<int, int>>& lastSoundedStrings) -> Beat {
        Beat beat;
        beat.duration = step.dur;
        beat.strumDuration = std::clamp(step.customBrushDiv > 0 ? step.customBrushDiv : opts.strumDuration, 4, 128);

        if (step.type == StrumStepType::Rest || chord.frets.empty()) {
            beat.isRest = true;
            lastSoundedStrings.clear();
            return beat;
        }

        // Collect all playable (stringIdx, fret) pairs sorted high-to-low (0 = high e .. N-1 = low E)
        std::vector<std::pair<int, int>> activeStrings;
        for (int s = 0; s < static_cast<int>(chord.frets.size()) && s < track.getStringCount(); ++s) {
            if (chord.frets[static_cast<size_t>(s)] >= 0)
                activeStrings.emplace_back(s, std::clamp(chord.frets[static_cast<size_t>(s)], 0, track.fretCount));
        }
        if (activeStrings.empty()) {
            beat.isRest = true;
            lastSoundedStrings.clear();
            return beat;
        }

        beat.isRest = false;
        int nStr = static_cast<int>(activeStrings.size());

        // Set authentic strum direction arrows
        if (step.type == StrumStepType::DownFull || step.type == StrumStepType::DownLow
            || step.type == StrumStepType::DownPm || step.type == StrumStepType::MuteChuck) {
            beat.downstroke = true;
        } else if (step.type == StrumStepType::UpLight || step.type == StrumStepType::UpAccent
                   || step.type == StrumStepType::UpStaccato) {
            beat.upstroke = true;
        }

        // Choose realistic string subset per gesture (Bass pluck vs Treble upstrum vs Full strum!)
        std::vector<std::pair<int, int>> chosen;
        switch (step.type) {
            case StrumStepType::BassRoot:
                chosen.push_back(activeStrings.back()); // Lowest sounding string (chord root!)
                break;
            case StrumStepType::BassAlt:
                chosen.push_back(activeStrings[static_cast<size_t>(std::max(0, nStr - 2))]);
                break;
            case StrumStepType::ArpMid:
                chosen.push_back(activeStrings[static_cast<size_t>(std::clamp(nStr / 2, 0, nStr - 1))]);
                break;
            case StrumStepType::ArpHigh:
                chosen.push_back(activeStrings[0]);
                if (nStr >= 2) chosen.push_back(activeStrings[1]);
                break;
            case StrumStepType::DownLow:
            case StrumStepType::DownPm: {
                int take = std::min(nStr, 3);
                for (int i = nStr - take; i < nStr; ++i)
                    chosen.push_back(activeStrings[static_cast<size_t>(i)]);
                break;
            }
            case StrumStepType::UpLight:
            case StrumStepType::UpAccent:
            case StrumStepType::UpStaccato: {
                int take = std::min(nStr, step.type == StrumStepType::UpLight ? 3 : 4);
                for (int i = 0; i < take; ++i)
                    chosen.push_back(activeStrings[static_cast<size_t>(i)]);
                break;
            }
            case StrumStepType::MuteChuck: {
                int take = std::min(nStr, 4);
                for (int i = 0; i < take; ++i)
                    chosen.push_back(activeStrings[static_cast<size_t>(i)]);
                break;
            }
            case StrumStepType::Tie:
                chosen = !lastSoundedStrings.empty() ? lastSoundedStrings : activeStrings;
                break;
            case StrumStepType::DownFull:
            default:
                chosen = activeStrings;
                break;
        }

        if (step.type != StrumStepType::Tie)
            lastSoundedStrings = chosen;

        std::uniform_int_distribution<int> velJitter(-4, 4);
        int hitVel = std::clamp(step.velBase + velJitter(rng), 36, 122);
        std::uniform_real_distribution<float> timeJitter(-4.5f, 4.5f);
        float hitMs = timeJitter(rng);
        microRngShift = hitMs;

        for (const auto& sf : chosen) {
            auto& n = beat.setNote(sf.first, sf.second);
            if (step.type == StrumStepType::DownPm) n.isPalmMute = true;
            if (step.type == StrumStepType::MuteChuck) n.isDead = true;
            if (step.type == StrumStepType::UpStaccato) n.isStaccato = true;
            if (step.type == StrumStepType::Tie) {
                n.isTied = true;
            } else {
                n.velocityOverride = hitVel;
                n.humanizeTimingMs = hitMs;
                if (step.velBase >= 104 && step.type != StrumStepType::MuteChuck)
                    n.isAccent = true;
            }
        }

        if (!chordLabelStamped && step.type != StrumStepType::Tie) {
            beat.chordName = chord.name;
            if (opts.showChordDiagrams)
                beat.chordDiagramFrets = chord.frets;
            chordLabelStamped = true;
        }
        return beat;
    };

    juce::StringArray progNames;
    for (size_t idx = 0; idx < orderedTargets.size(); ++idx) {
        int mIdx = orderedTargets[idx];
        const auto& origMeas = track.measures[static_cast<size_t>(mIdx)];
        Measure generated;
        generated.timeSigNumerator = origMeas.timeSigNumerator;
        generated.timeSigDenominator = origMeas.timeSigDenominator;
        generated.tempoOverride = origMeas.tempoOverride;
        generated.markerText = origMeas.markerText;

        const double capQ = origMeas.getCapacityInQuarters();
        const auto& plan = barPlans[idx];
        const bool splitThisBar = plan.split;
        const auto& chordA = plan.chordA;
        const auto& chordB = plan.chordB;

        progNames.add(splitThisBar ? (chordA.name + " / " + chordB.name) : chordA.name);

        auto pat = buildPatternForMeasure(capQ, static_cast<int>(idx), (idx + 1 == orderedTargets.size()));
        bool stampedA = false;
        bool stampedB = false;
        double accQ = 0.0;
        double dummyShift = 0.0;
        std::vector<std::pair<int, int>> lastSoundedStrings;

        for (size_t siStep = 0; siStep < pat.size(); ++siStep) {
            auto step = pat[siStep];
            bool inSecondHalf = splitThisBar && (accQ >= capQ * 0.5 - 0.05);
            // When switching to chordB at the midpoint of the bar, don't tie chordA across the chord change!
            if (inSecondHalf && !stampedB && step.type == StrumStepType::Tie)
                step.type = StrumStepType::DownFull;

            const auto& activeChord = inSecondHalf ? chordB : chordA;
            bool& stampedFlag = inSecondHalf ? stampedB : stampedA;

            generated.beats.push_back(buildBeatForStep(step, activeChord, stampedFlag, dummyShift, lastSoundedStrings));
            accQ += durationToQuarters(step.dur, false, 1, 1);
        }

        generated.normalizeToCapacity();
        for (const auto& b : generated.beats)
            res.totalNotesGenerated += static_cast<int>(b.notes.size());
        res.filledMeasures.emplace_back(mIdx, std::move(generated));
    }

    juce::String scName = juce::String(pitchClassNameSharp(rootPc)) + " " + juce::String::fromUTF8(scDef.nameTr);
    res.success = true;
    res.musicalExplanation = scName + " dizisinde akor yuruyusu [" + progNames.joinIntoString(" -> ")
        + "] ve '" + opts.strumPattern + "' ritmik strum kalibi olusturuldu."
        + (anyCompanionHarmonized ? " (Diger kanallardaki notalara gore akorlar otomatik armonize edildi!)" : "");
    res.summary = "AI Strum (" + progNames.joinIntoString(" - ") + "): "
                + juce::String(res.filledMeasures.size()) + " olcu, "
                + juce::String(res.totalNotesGenerated) + " nota.";
    return res;
}

} // namespace

juce::String AiTabComposer::summarizeCompanionContext(const Song& song, int activeTrackIndex, const std::vector<int>& targetMeasures) {
    if (song.tracks.size() <= 1 || targetMeasures.empty())
        return {};

    juce::StringArray trackNames;
    bool hasDrums = false;
    for (size_t i = 0; i < song.tracks.size(); ++i) {
        if (static_cast<int>(i) == activeTrackIndex) continue;
        const auto& other = song.tracks[i];
        bool anyWritten = false;
        for (int m : targetMeasures) {
            if (m >= 0 && m < static_cast<int>(other.measures.size()) && !isMeasureEmpty(other.measures[static_cast<size_t>(m)])) {
                anyWritten = true;
                break;
            }
        }
        if (anyWritten) {
            trackNames.add(other.name);
            if (other.isPercussion) hasDrums = true;
        }
    }
    if (trackNames.isEmpty())
        return {};

    juce::StringArray chords;
    for (int m : targetMeasures) {
        auto info = analyzeCompanionBar(song, activeTrackIndex, m);
        if (info.hasHarmony && info.chordLabel.isNotEmpty())
            chords.add("M" + juce::String(m + 1) + ":" + info.chordLabel);
    }

    juce::String out = trackNames.joinIntoString(", ");
    if (!chords.isEmpty())
        out += "  [" + chords.joinIntoString(" -> ") + "]";
    else if (hasDrums)
        out += "  [Rhythm/Kick Lock]";
    return out;
}

AiTabComposer::Result AiTabComposer::generateRiff(const Song& song, const RiffOptions& opts) {
    Result res;
    if (song.tracks.empty() || opts.trackIndex < 0 || opts.trackIndex >= static_cast<int>(song.tracks.size())) {
        res.errorMessage = "Gecerli bir kanal secilmedi.";
        return res;
    }
    const auto& track = song.tracks[static_cast<size_t>(opts.trackIndex)];
    if (track.isPercussion) {
        res.errorMessage = "AI Riff Generator Gitar, Bas ve Ud kanallari icindir.";
        return res;
    }
    std::set<int> targetSet;
    for (int m : opts.targetMeasures)
        if (m >= 0 && m < static_cast<int>(track.measures.size()))
            targetSet.insert(m);
    if (targetSet.empty()) {
        res.errorMessage = "Hedef olcu bulunamadi.";
        return res;
    }

    if (opts.provider == Provider::OfflineSmart)
        return runOfflineRiffGenerator(song, track, targetSet, opts);

    // Build specialized AI Riff Generator prompt for Gemini / Ollama
    const auto& lib = getScaleLibrary();
    int si = std::clamp(opts.scaleIndex, 0, static_cast<int>(lib.size()) - 1);
    const auto& scDef = lib[static_cast<size_t>(si)];
    int rootPc = ((opts.rootPc % 12) + 12) % 12;
    auto scaleIvs = extractScaleIntervals(si);

    juce::StringArray scaleNotes;
    for (int iv : scaleIvs)
        scaleNotes.add(pitchClassNameSharp((rootPc + iv) % 12));

    juce::String instRole = track.isOud ? "Turkish/Arabic Fretless Oud (Ud)"
        : (track.clef == ClefType::Bass ? "Bass Guitar" : "Electric/Acoustic Guitar");

    juce::String prompt;
    prompt << "You are a world-class session musician & Guitar Pro composer specializing in " << instRole << ".\n";
    prompt << "Generate an original, catchy, ergonomic RIFF for ONLY the target measures below.\n\n";
    prompt << "=== INSTRUMENT & TUNING ===\n";
    prompt << "Instrument: " << instRole << " (" << track.name << ")\n";
    prompt << "Tempo: " << juce::String(song.tempo, 1) << " BPM\n";
    prompt << "Strings: " << track.getStringCount() << " (fret range 0.." << track.fretCount << ", capo " << track.capo << ")\n";
    for (int s = 0; s < track.getStringCount(); ++s) {
        int om = track.stringTuning[static_cast<size_t>(s)] + track.capo;
        prompt << "  string " << s << " = " << midiNoteToName(om) << " (MIDI " << om << ")\n";
    }

    prompt << "\n=== REQUIRED KEY & SCALE / MAKAM ===\n";
    prompt << "Root Key: " << pitchClassNameSharp(rootPc) << "\n";
    prompt << "Scale / Makam: " << scDef.nameEn << " (" << juce::String::fromUTF8(scDef.nameTr) << ")\n";
    prompt << "Allowed Scale Notes: " << scaleNotes.joinIntoString(", ") << "\n";
    prompt << "Riff Style: " << opts.riffStyle << "\n";
    prompt << "Rhythmic Density: " << (opts.densityLevel == 0 ? "Sparse / Groovy" : (opts.densityLevel == 2 ? "Dense / Fast / Virtuosic" : "Balanced")) << "\n";

    if (opts.followCompanionTracks && song.tracks.size() > 1) {
        prompt << "\n=== COMPANION TRACKS IN THIS SONG (MUST LOCK HARMONICALLY & RHYTHMICALLY!) ===\n";
        for (size_t ti = 0; ti < song.tracks.size(); ++ti) {
            if (static_cast<int>(ti) == opts.trackIndex) continue;
            const auto& other = song.tracks[ti];
            bool anyWritten = false;
            for (int tm : targetSet)
                if (tm < static_cast<int>(other.measures.size()) && !isMeasureEmpty(other.measures[static_cast<size_t>(tm)]))
                    anyWritten = true;
            if (!anyWritten) continue;
            prompt << "Companion Track \"" << other.name << "\":\n";
            for (int tm : targetSet) {
                if (tm < static_cast<int>(other.measures.size()) && !isMeasureEmpty(other.measures[static_cast<size_t>(tm)]))
                    prompt << "  " << serializeMeasureContext(other, tm, false) << "\n";
            }
        }
        prompt << "CRITICAL: Follow the chord roots, harmony, and drum/rhythm groove of the companion tracks above in every bar!\n";
    }

    prompt << "\n=== TARGET MEASURES (1-BASED) ===\n";
    for (int tm : targetSet) {
        const auto& meas = track.measures[static_cast<size_t>(tm)];
        prompt << "- measureNumber " << (tm + 1) << " (" << meas.timeSigNumerator << "/" << meas.timeSigDenominator
               << ", EXACT capacity = " << juce::String(meas.getCapacityInQuarters(), 3) << " quarters)\n";
    }

    if (opts.userPrompt.trim().isNotEmpty())
        prompt << "\nUser Direction: " << opts.userPrompt.trim() << "\n";

    prompt << "\n=== STRICT RULES ===\n";
    prompt << "1. Stay strictly inside the chosen scale/makam notes (" << scaleNotes.joinIntoString(", ") << ") and lock to companion chords if present.\n";
    prompt << "2. EXACT time signature capacity per bar. Playable string indices 0.." << (track.getStringCount() - 1) << ", frets 0.." << track.fretCount << ".\n";
    if (track.isOud)
        prompt << "3. Write idiomatic fretless Oud phrasing (conjunct makam seyr, expressive slides, ornaments, open-course resonance, fret positions 0..12).\n";
    else if (track.clef == ClefType::Bass)
        prompt << "3. Write idiomatic Bassline phrasing (strong chord roots on downbeats/kicks, fifths/octaves, smooth scale passing tones into next bar's root).\n";
    else
        prompt << "3. Write idiomatic Guitar riff phrasing (catchy rhythmic motif, palm mutes/H-P/slides/vibrato where fitting).\n";
    prompt << "4. Return ONLY valid JSON (no markdown):\n"
              "{\n"
              "  \"explanation\": \"Short 1-2 sentence explanation\",\n"
              "  \"measures\": [\n"
              "    { \"measureNumber\": 1, \"beats\": [\n"
              "      { \"duration\": 8, \"dotted\": false, \"triplet\": false, \"rest\": false, \"downstroke\": false, \"upstroke\": false, \"chord\": \"\",\n"
              "        \"notes\": [ { \"string\": 5, \"fret\": 0, \"pm\": false, \"dead\": false, \"hopo\": false, \"slide\": false, \"bend\": 0, \"vibrato\": false, \"harmonic\": \"\", \"letring\": false, \"ghost\": false, \"tie\": false } ]\n"
              "      } ] }\n"
              "  ]\n}\n";

    juce::String llmText, modelTag, errMsg;
    if (!callLlmTextEndpoint(opts.provider, opts.geminiApiKey, opts.modelId, opts.customEndpointUrl, opts.customModelName,
                             opts.temperature, prompt, llmText, modelTag, errMsg)) {
        res.errorMessage = errMsg;
        return res;
    }

    if (!parseJsonMeasuresToResult(llmText, track, targetSet, res))
        return res;

    res.summary = "AI Riff (" + modelTag + "): " + juce::String(res.filledMeasures.size()) + " olcu, "
                + juce::String(res.totalNotesGenerated) + " nota.";
    return res;
}

AiTabComposer::Result AiTabComposer::generateStrum(const Song& song, const StrumOptions& opts) {
    Result res;
    if (song.tracks.empty() || opts.trackIndex < 0 || opts.trackIndex >= static_cast<int>(song.tracks.size())) {
        res.errorMessage = "Gecerli bir kanal secilmedi.";
        return res;
    }
    const auto& track = song.tracks[static_cast<size_t>(opts.trackIndex)];
    if (track.isPercussion) {
        res.errorMessage = "AI Strum Generator Gitar, Bas ve Ud kanallari icindir.";
        return res;
    }
    std::set<int> targetSet;
    for (int m : opts.targetMeasures)
        if (m >= 0 && m < static_cast<int>(track.measures.size()))
            targetSet.insert(m);
    if (targetSet.empty()) {
        res.errorMessage = "Hedef olcu bulunamadi.";
        return res;
    }

    if (opts.provider == Provider::OfflineSmart)
        return runOfflineStrumGenerator(song, track, targetSet, opts);

    // Build specialized AI Strum & Chord Progression prompt for Gemini / Ollama
    const auto& lib = getScaleLibrary();
    int si = std::clamp(opts.scaleIndex, 0, static_cast<int>(lib.size()) - 1);
    const auto& scDef = lib[static_cast<size_t>(si)];
    int rootPc = ((opts.rootPc % 12) + 12) % 12;
    auto scaleIvs = extractScaleIntervals(si);

    juce::StringArray scaleNotes;
    for (int iv : scaleIvs)
        scaleNotes.add(pitchClassNameSharp((rootPc + iv) % 12));

    juce::String prompt;
    prompt << "You are a world-class rhythm guitarist & songwriter creating a Guitar Pro chord progression + rhythmic strumming arrangement.\n\n";
    prompt << "=== TRACK & TUNING ===\n";
    prompt << "Track: " << track.name << ", Tempo: " << juce::String(song.tempo, 1) << " BPM\n";
    prompt << "Strings: " << track.getStringCount() << " (frets 0.." << track.fretCount << ", capo " << track.capo << ")\n";
    for (int s = 0; s < track.getStringCount(); ++s) {
        int om = track.stringTuning[static_cast<size_t>(s)] + track.capo;
        prompt << "  string " << s << " = " << midiNoteToName(om) << " (MIDI " << om << ")\n";
    }

    prompt << "\n=== SCALE, PROGRESSION & STRUMMING SPEC ===\n";
    prompt << "Key: " << pitchClassNameSharp(rootPc) << " " << scDef.nameEn << " (" << scaleNotes.joinIntoString(", ") << ")\n";
    prompt << "Progression Vibe: " << opts.progressionVibe << "\n";
    prompt << "Chord Change Rate: " << (opts.chordsPerBar == 2 ? "2 chords per bar (change on beat 3)" : (opts.chordsPerBar == 0 ? "1 chord per bar with occasional half-bar turnaround" : "1 chord per bar")) << "\n";
    if (opts.customProgression.trim().isNotEmpty())
        prompt << "REQUIRED Custom Chord Progression: " << opts.customProgression.trim() << "\n";
    prompt << "Strumming Rhythm Pattern: " << opts.strumPattern << "\n";
    prompt << "Voicing Style: " << (opts.voicingStyle == 2 ? "Power Chords" : (opts.voicingStyle == 1 ? "Barre / Movable Chords" : "Open / Acoustic Chords")) << "\n";
    prompt << "Strum Brush Speed (strumDuration): " << opts.strumDuration << " (1/" << opts.strumDuration << " note sweep)\n";

    bool injectedCompanionContext = false;
    if (opts.followCompanionTracks && song.tracks.size() > 1) {
        juce::String compBlock;
        const auto vibeLow = opts.progressionVibe.toLowerCase();
        const bool wantPower   = (opts.voicingStyle == 2) || vibeLow.contains("metal");
        const bool wantSeventh = vibeLow.contains("jazz") || vibeLow.contains("caz") || vibeLow.contains("neo-soul") || vibeLow.contains("funk");
        const bool isBallad    = vibeLow.contains("ballad") || vibeLow.contains("emotional") || vibeLow.contains("duygusal");

        for (size_t ti = 0; ti < song.tracks.size(); ++ti) {
            if (static_cast<int>(ti) == opts.trackIndex) continue;
            const auto& other = song.tracks[ti];
            bool anyWritten = false;
            for (int tm : targetSet)
                if (tm < static_cast<int>(other.measures.size()) && !isMeasureEmpty(other.measures[static_cast<size_t>(tm)]))
                    anyWritten = true;
            if (!anyWritten) continue;
            compBlock << "Companion Track \"" << other.name << "\":\n";
            for (int tm : targetSet) {
                if (tm < static_cast<int>(other.measures.size()) && !isMeasureEmpty(other.measures[static_cast<size_t>(tm)]))
                    compBlock << "  " << serializeMeasureContext(other, tm, false) << "\n";
            }
        }

        if (compBlock.isNotEmpty()) {
            injectedCompanionContext = true;
            prompt << "\n=== COMPANION TRACKS IN TARGET MEASURES (HARMONIZE CHORD PROGRESSION TO THESE NOTES!) ===\n";
            prompt << compBlock;
            prompt << "Detected Harmonic Guide per Measure (from companion bass/melody notes):\n";
            for (int tm : targetSet) {
                const double capQ = track.measures[static_cast<size_t>(tm)].getCapacityInQuarters();
                if (opts.chordsPerBar == 2 && capQ >= 3.0) {
                    bool hasA = false, hasB = false;
                    auto cA = inferCompanionChordForWindow(song, opts.trackIndex, tm, 0.0, capQ * 0.5,
                                                           rootPc, scDef.mask, wantPower, wantSeventh, isBallad, hasA);
                    auto cB = inferCompanionChordForWindow(song, opts.trackIndex, tm, capQ * 0.5, capQ,
                                                           rootPc, scDef.mask, wantPower, wantSeventh, isBallad, hasB);
                    if (hasA || hasB) {
                        prompt << "  Measure " << (tm + 1) << ": "
                               << (hasA ? cA.name : cB.name) << " -> " << (hasB ? cB.name : cA.name) << "\n";
                    }
                } else {
                    bool hasC = false;
                    auto c = inferCompanionChordForWindow(song, opts.trackIndex, tm, 0.0, capQ,
                                                          rootPc, scDef.mask, wantPower, wantSeventh, isBallad, hasC);
                    if (hasC)
                        prompt << "  Measure " << (tm + 1) << ": " << c.name << "\n";
                }
            }
            prompt << "CRITICAL HARMONIC LOCK: Unless a Custom Chord Progression overrides it, choose chords in every measure that harmonize cleanly with the companion tracks' bass/melody notes above (avoiding 3rd/semitone clashes)!\n";
        }
    }

    prompt << "\n=== TARGET MEASURES (1-BASED) ===\n";
    for (int tm : targetSet) {
        const auto& meas = track.measures[static_cast<size_t>(tm)];
        prompt << "- measureNumber " << (tm + 1) << " (" << meas.timeSigNumerator << "/" << meas.timeSigDenominator
               << ", EXACT capacity = " << juce::String(meas.getCapacityInQuarters(), 3) << " quarters)\n";
    }

    if (opts.userPrompt.trim().isNotEmpty())
        prompt << "\nUser Direction: " << opts.userPrompt.trim() << "\n";

    prompt << "\n=== CRITICAL RHYTHMIC STRUMMING RULES ===\n";
    if (injectedCompanionContext && opts.customProgression.trim().isEmpty())
        prompt << "0. HARMONIZE TO COMPANION TRACKS: Your chord progression MUST fit the companion tracks' notes & bass movement in each target bar.\n";
    prompt << "1. DO NOT output just 1 or 2 static whole/half chords per bar! Every 4/4 bar MUST contain a full, lively 6-to-12 beat rhythmic strumming groove (8th and/or 16th notes) matching '" << opts.strumPattern << "'.\n";
    prompt << "2. Use realistic guitar strumming articulation:\n"
              "   - Full bass-to-treble chords on accented downstrokes (\"downstroke\": true)\n"
              "   - Lighter top 3-4 treble strings on upstrokes (\"upstroke\": true)\n"
              "   - Percussive muted chucks (\"dead\": true) or syncopated held ties (\"tie\": true) or single bass-note plucks where appropriate\n"
              "   - Include a lively rhythmic variation / turnaround fill on the final bar!\n";
    prompt << "3. Put the chord name (e.g. \"Em\", \"C\", \"G\", \"D\") in \"chord\" on the first beat of each chord change.\n";
    prompt << "4. EXACT time signature capacity per bar. Return ONLY valid JSON (no markdown) following this FULL MULTI-BEAT example:\n"
              "{\n"
              "  \"explanation\": \"Chord progression & strumming groove explanation\",\n"
              "  \"measures\": [\n"
              "    { \"measureNumber\": 1, \"beats\": [\n"
              "      { \"duration\": 4, \"downstroke\": true, \"strumDuration\": 32, \"chord\": \"Em\", \"notes\": [ {\"string\":5,\"fret\":0}, {\"string\":4,\"fret\":2}, {\"string\":3,\"fret\":2}, {\"string\":2,\"fret\":0}, {\"string\":1,\"fret\":0}, {\"string\":0,\"fret\":0} ] },\n"
              "      { \"duration\": 8, \"downstroke\": true, \"strumDuration\": 32, \"notes\": [ {\"string\":5,\"fret\":0}, {\"string\":4,\"fret\":2}, {\"string\":3,\"fret\":2}, {\"string\":2,\"fret\":0} ] },\n"
              "      { \"duration\": 8, \"upstroke\": true, \"strumDuration\": 32, \"notes\": [ {\"string\":2,\"fret\":0}, {\"string\":1,\"fret\":0}, {\"string\":0,\"fret\":0} ] },\n"
              "      { \"duration\": 8, \"downstroke\": true, \"strumDuration\": 64, \"notes\": [ {\"string\":3,\"fret\":2,\"dead\":true}, {\"string\":2,\"fret\":0,\"dead\":true}, {\"string\":1,\"fret\":0,\"dead\":true}, {\"string\":0,\"fret\":0,\"dead\":true} ] },\n"
              "      { \"duration\": 8, \"upstroke\": true, \"strumDuration\": 32, \"notes\": [ {\"string\":3,\"fret\":2}, {\"string\":2,\"fret\":0}, {\"string\":1,\"fret\":0}, {\"string\":0,\"fret\":0} ] },\n"
              "      { \"duration\": 8, \"downstroke\": true, \"strumDuration\": 32, \"notes\": [ {\"string\":5,\"fret\":0}, {\"string\":4,\"fret\":2}, {\"string\":3,\"fret\":2}, {\"string\":2,\"fret\":0}, {\"string\":1,\"fret\":0}, {\"string\":0,\"fret\":0} ] },\n"
              "      { \"duration\": 8, \"upstroke\": true, \"strumDuration\": 32, \"notes\": [ {\"string\":2,\"fret\":0}, {\"string\":1,\"fret\":0}, {\"string\":0,\"fret\":0} ] }\n"
              "    ] }\n"
              "  ]\n}\n";

    juce::String llmText, modelTag, errMsg;
    if (!callLlmTextEndpoint(opts.provider, opts.geminiApiKey, opts.modelId, opts.customEndpointUrl, opts.customModelName,
                             opts.temperature, prompt, llmText, modelTag, errMsg)) {
        res.errorMessage = errMsg;
        return res;
    }

    if (!parseJsonMeasuresToResult(llmText, track, targetSet, res))
        return res;

    // Hybrid Rhythmic Safety Net:
    // If an LLM lazily returned only 1-3 static block chords per bar instead of a real rhythmic strum groove,
    // extract the LLM's chord progression and rhythmize it cleanly with our 10-pattern strumming engine!
    int lazyBars = 0;
    juce::StringArray extractedChords;
    for (const auto& pair : res.filledMeasures) {
        int audibleStrums = 0;
        juce::String lastChordInBar;
        for (const auto& b : pair.second.beats) {
            if (!b.isRest && !b.notes.empty()) {
                audibleStrums++;
                if (b.chordName.isNotEmpty() && b.chordName != lastChordInBar) {
                    lastChordInBar = b.chordName;
                    extractedChords.add(b.chordName);
                }
            }
        }
        if (pair.second.getCapacityInQuarters() >= 3.5 && audibleStrums <= 3)
            lazyBars++;
    }

    if (lazyBars > 0 && lazyBars >= static_cast<int>(res.filledMeasures.size()) / 2) {
        StrumOptions fallbackOpts = opts;
        if (fallbackOpts.customProgression.trim().isEmpty() && !extractedChords.isEmpty())
            fallbackOpts.customProgression = extractedChords.joinIntoString(" - ");
        auto rhythmized = runOfflineStrumGenerator(song, track, targetSet, fallbackOpts);
        if (rhythmized.success) {
            if (res.musicalExplanation.isNotEmpty())
                rhythmized.musicalExplanation = res.musicalExplanation + " [" + opts.strumPattern + "]";
            rhythmized.summary = "AI Strum (" + modelTag + " + Rhythm Engine): "
                               + juce::String(rhythmized.filledMeasures.size()) + " olcu, "
                               + juce::String(rhythmized.totalNotesGenerated) + " nota.";
            return rhythmized;
        }
    }

    // Auto-populate chord diagrams & enforce requested strumDuration cleanly on generated beats!
    for (auto& pair : res.filledMeasures) {
        for (auto& beat : pair.second.beats) {
            if (!beat.isRest && !beat.notes.empty()) {
                if (beat.downstroke || beat.upstroke)
                    beat.strumDuration = std::clamp(opts.strumDuration, 4, 128);
                if (opts.showChordDiagrams && beat.chordName.isNotEmpty() && beat.chordDiagramFrets.empty()) {
                    beat.chordDiagramFrets.assign(static_cast<size_t>(track.getStringCount()), -1);
                    for (const auto& n : beat.notes)
                        if (n.stringIndex >= 0 && n.stringIndex < track.getStringCount() && !n.isDead)
                            beat.chordDiagramFrets[static_cast<size_t>(n.stringIndex)] = n.fret;
                }
            }
        }
    }

    res.summary = "AI Strum (" + modelTag + "): " + juce::String(res.filledMeasures.size()) + " olcu, "
                + juce::String(res.totalNotesGenerated) + " nota.";
    return res;
}

} // namespace notate
