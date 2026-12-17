#include "DrumRack.h"
#include "BuiltInFx.h"
#include "../ui/Theme.h"
#include "../ui/Localization.h"
#include "../model/TabModel.h"
#include <cmath>
#include <algorithm>

namespace notate {

//==============================================================================
// Pad Definitions (4 Pages x 8 Pads = 32 Pads mapped directly to Drum TAB numbers)
//==============================================================================
const std::array<DrumRackProcessor::PadDefinition, DrumRackProcessor::kNumPads>&
DrumRackProcessor::getPadDefinitions() {
    static const std::array<PadDefinition, kNumPads> defs = {{
        // Page 1: Core Kit (8 Pads)
        { 36, "Kick",       "Bass Drum 1 (Kick)",    "Bas Davul 1 (Kick)",      DrumCategory::Kick,       0 },
        { 35, "Ac. Kick",   "Acoustic Bass Drum",    "Akustik Kick",            DrumCategory::Kick,       0 },
        { 38, "Snare",      "Acoustic Snare",        "Akustik Trampet",         DrumCategory::Snare,      0 },
        { 37, "Side Stick", "Side Stick (Rim)",      "Side Stick (Kasnak)",     DrumCategory::Snare,      0 },
        { 42, "Closed HH",  "Closed Hi-Hat",         "Kapali Hi-Hat",           DrumCategory::HiHat,      1 },
        { 44, "Pedal HH",   "Pedal Hi-Hat",          "Pedal Hi-Hat",            DrumCategory::HiHat,      1 },
        { 46, "Open HH",    "Open Hi-Hat",           "Acik Hi-Hat",             DrumCategory::HiHat,      1 },
        { 49, "Crash 1",    "Crash Cymbal 1",        "Crash Zil 1",             DrumCategory::Cymbals,    0 },

        // Page 2: Toms & Ride (8 Pads)
        { 50, "High Tom",   "High Tom",              "Yuksek Tom",              DrumCategory::Toms,       0 },
        { 48, "Hi-Mid Tom", "Hi-Mid Tom",            "Orta-Ust Tom",            DrumCategory::Toms,       0 },
        { 47, "Lo-Mid Tom", "Low-Mid Tom",           "Orta-Alt Tom",            DrumCategory::Toms,       0 },
        { 45, "Low Tom",    "Low Tom",               "Alcak Tom",               DrumCategory::Toms,       0 },
        { 43, "Hi Floor",   "High Floor Tom",        "Ust Floor Tom",           DrumCategory::Toms,       0 },
        { 41, "Lo Floor",   "Low Floor Tom",         "Alt Floor Tom",           DrumCategory::Toms,       0 },
        { 51, "Ride 1",     "Ride Cymbal 1",         "Ride Zil 1",              DrumCategory::Cymbals,    0 },
        { 53, "Ride Bell",  "Ride Bell",             "Ride Gobek (Bell)",       DrumCategory::Cymbals,    0 },

        // Page 3: Cymbals & Percussion (8 Pads)
        { 57, "Crash 2",    "Crash Cymbal 2",        "Crash Zil 2",             DrumCategory::Cymbals,    0 },
        { 52, "China",      "Chinese Cymbal",        "China Zil",               DrumCategory::Cymbals,    0 },
        { 55, "Splash",     "Splash Cymbal",         "Splash Zil",              DrumCategory::Cymbals,    0 },
        { 59, "Ride 2",     "Ride Cymbal 2",         "Ride Zil 2",              DrumCategory::Cymbals,    0 },
        { 40, "El. Snare",  "Electric Snare",        "Elektro Trampet",         DrumCategory::Snare,      0 },
        { 39, "Hand Clap",  "Hand Clap",             "El Cirpma (Clap)",        DrumCategory::Snare,      0 },
        { 54, "Tambourine", "Tambourine",            "Tef (Tambourine)",        DrumCategory::Percussion, 0 },
        { 56, "Cowbell",    "Cowbell",               "Can (Cowbell)",           DrumCategory::Percussion, 0 },

        // Page 4: Extra Percussion & Latin (8 Pads)
        { 75, "Claves",     "Claves",                "Klaves (Claves)",         DrumCategory::Percussion, 0 },
        { 60, "Hi Bongo",   "High Bongo",            "Ust Bongo",               DrumCategory::Percussion, 0 },
        { 61, "Lo Bongo",   "Low Bongo",             "Alt Bongo",               DrumCategory::Percussion, 0 },
        { 62, "Mute Conga", "Mute Hi Conga",         "Kapali Conga",            DrumCategory::Percussion, 0 },
        { 63, "Open Conga", "Open Hi Conga",         "Acik Conga",              DrumCategory::Percussion, 0 },
        { 64, "Lo Conga",   "Low Conga",             "Alt Conga",               DrumCategory::Percussion, 0 },
        { 69, "Cabasa",     "Cabasa",                "Cabasa",                  DrumCategory::Percussion, 0 },
        { 70, "Maracas",    "Maracas",               "Marakas",                 DrumCategory::Percussion, 0 }
    }};
    return defs;
}

juce::String DrumRackProcessor::getPageTitle(int pageIndex) {
    switch (pageIndex) {
        case 0: return i18n::tr("1: Core Kit",      "1: Ana Kit");
        case 1: return i18n::tr("2: Toms & Ride",   "2: Tom & Ride");
        case 2: return i18n::tr("3: Cymbals & Perc","3: Zil & Perk");
        case 3: return i18n::tr("4: Extra Perc",    "4: Ek Perk");
        default: return "Page";
    }
}

//==============================================================================
// DrumRackProcessor — Sampler Engine
//==============================================================================
DrumRackProcessor::DrumRackProcessor()
    : juce::AudioPluginInstance(BusesProperties()
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    formatManager.registerBasicFormats();
    midiToPadLut.fill(-1);

    const auto& defs = getPadDefinitions();
    for (int i = 0; i < kNumPads; ++i) {
        int note = defs[static_cast<size_t>(i)].tabMidiNote;
        if (note >= 0 && note < 128)
            midiToPadLut[static_cast<size_t>(note)] = i;
        padStates[static_cast<size_t>(i)].chokeGroup.store(defs[static_cast<size_t>(i)].defaultChokeGroup,
                                                           std::memory_order_relaxed);
    }
    pendingUiTriggers.reserve(32);
}

void DrumRackProcessor::fillInPluginDescription(juce::PluginDescription& desc) const {
    auto all = BuiltInFxRegistry::getInstrumentDescriptions();
    if (!all.isEmpty())
        desc = all[0];
}

int DrumRackProcessor::findPadIndexForMidiNote(int midiNote) const {
    if (midiNote < 0 || midiNote >= 128)
        return -1;
    return midiToPadLut[static_cast<size_t>(midiNote)];
}

void DrumRackProcessor::prepareToPlay(double sampleRate, int) {
    currentSampleRate = std::max(8000.0, sampleRate);
    for (auto& v : voices) {
        v.active = false;
        v.sample.reset();
    }
    previewVoice.active = false;
    previewVoice.sample.reset();
    previewActive.store(false, std::memory_order_relaxed);
}

void DrumRackProcessor::releaseResources() {
    for (auto& v : voices) {
        v.active = false;
        v.sample.reset();
    }
    previewVoice.active = false;
    previewVoice.sample.reset();
    previewActive.store(false, std::memory_order_relaxed);
}

bool DrumRackProcessor::previewSampleFile(const juce::File& file) {
    if (!file.existsAsFile())
        return false;

    const juce::String key = file.getFullPathName().toLowerCase();
    std::shared_ptr<const SampleAsset> asset;

    // 1) Check LRU cache first so hovering back and forth between samples is 0 ms instant!
    for (size_t i = 0; i < previewCache.size(); ++i) {
        if (previewCache[i].first == key) {
            asset = previewCache[i].second;
            // Move to front
            if (i > 0) {
                auto entry = std::move(previewCache[i]);
                previewCache.erase(previewCache.begin() + static_cast<ptrdiff_t>(i));
                previewCache.insert(previewCache.begin(), std::move(entry));
            }
            break;
        }
    }

    if (!asset) {
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (!reader)
            return false;

        // Cap browser hover-preview to first 4 seconds so big files stay instant & lightweight
        int maxLen = static_cast<int>(std::min<int64_t>(reader->lengthInSamples,
                                                        static_cast<int64_t>(std::max(8000.0, reader->sampleRate) * 4.0)));
        if (maxLen <= 0)
            return false;

        auto loaded = std::make_shared<SampleAsset>();
        loaded->sourceFile = file;
        loaded->displayName = file.getFileNameWithoutExtension();
        loaded->sampleRate = std::max(8000.0, reader->sampleRate);

        juce::AudioBuffer<float> temp(static_cast<int>(std::max<unsigned int>(1u, reader->numChannels)), maxLen);
        reader->read(&temp, 0, maxLen, 0, true, true);

        loaded->audio.setSize(2, maxLen);
        loaded->audio.copyFrom(0, 0, temp, 0, 0, maxLen);
        if (temp.getNumChannels() > 1)
            loaded->audio.copyFrom(1, 0, temp, 1, 0, maxLen);
        else
            loaded->audio.copyFrom(1, 0, temp, 0, 0, maxLen);

        asset = std::move(loaded);
        previewCache.insert(previewCache.begin(), { key, asset });
        if (previewCache.size() > 20)
            previewCache.resize(20);
    }

    {
        const juce::SpinLock::ScopedLockType sl(previewLock);
        pendingPreviewAsset = std::move(asset);
        pendingPreviewStart = true;
        pendingPreviewStop = false;
    }
    return true;
}

void DrumRackProcessor::stopPreview() {
    const juce::SpinLock::ScopedLockType sl(previewLock);
    pendingPreviewStart = false;
    pendingPreviewStop = true;
    pendingPreviewAsset.reset();
}

bool DrumRackProcessor::loadSampleForPad(int padIndex, const juce::File& file, juce::String& errorOut) {
    if (padIndex < 0 || padIndex >= kNumPads) {
        errorOut = "Invalid pad index.";
        return false;
    }
    if (!file.existsAsFile()) {
        errorOut = "Audio file not found: " + file.getFullPathName();
        return false;
    }

    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (!reader) {
        errorOut = i18n::tr("Unsupported audio format (use WAV, AIFF, FLAC, OGG, MP3): ",
                            "Desteklenmeyen ses formatı (WAV, AIFF, FLAC, OGG, MP3 kullanın): ") + file.getFileName();
        return false;
    }

    // Cap single drum one-shot to 15 seconds to keep memory snappy
    int maxLen = static_cast<int>(std::min<int64_t>(reader->lengthInSamples,
                                                    static_cast<int64_t>(std::max(8000.0, reader->sampleRate) * 15.0)));
    if (maxLen <= 0) {
        errorOut = "Empty audio sample: " + file.getFileName();
        return false;
    }

    auto asset = std::make_shared<SampleAsset>();
    asset->sourceFile = file;
    asset->displayName = file.getFileNameWithoutExtension();
    asset->sampleRate = std::max(8000.0, reader->sampleRate);

    juce::AudioBuffer<float> temp(static_cast<int>(std::max<unsigned int>(1u, reader->numChannels)), maxLen);
    reader->read(&temp, 0, maxLen, 0, true, true);

    asset->audio.setSize(2, maxLen);
    asset->audio.copyFrom(0, 0, temp, 0, 0, maxLen);
    if (temp.getNumChannels() > 1)
        asset->audio.copyFrom(1, 0, temp, 1, 0, maxLen);
    else
        asset->audio.copyFrom(1, 0, temp, 0, 0, maxLen);

    // Precompute 128 waveform display bins for ultra-fast Ableton Simpler waveform rendering
    const int bins = static_cast<int>(asset->waveformPeaks.size());
    const float* lPtr = asset->audio.getReadPointer(0);
    const float* rPtr = asset->audio.getReadPointer(1);
    float globalMax = 0.001f;
    for (int b = 0; b < bins; ++b) {
        int s0 = static_cast<int>((static_cast<int64_t>(b) * maxLen) / bins);
        int s1 = static_cast<int>((static_cast<int64_t>(b + 1) * maxLen) / bins);
        s1 = std::max(s0 + 1, std::min(s1, maxLen));
        float pk = 0.0f;
        for (int s = s0; s < s1; ++s)
            pk = std::max(pk, std::max(std::abs(lPtr[s]), std::abs(rPtr[s])));
        asset->waveformPeaks[static_cast<size_t>(b)] = pk;
        globalMax = std::max(globalMax, pk);
    }
    if (globalMax > 0.001f) {
        for (float& v : asset->waveformPeaks)
            v = std::clamp(v / globalMax, 0.0f, 1.0f);
    }

    {
        const juce::SpinLock::ScopedLockType sl(sampleLock);
        padSamples[static_cast<size_t>(padIndex)] = std::move(asset);
    }
    uiSyncRevision.fetch_add(1, std::memory_order_release);
    return true;
}

void DrumRackProcessor::clearSampleForPad(int padIndex) {
    if (padIndex < 0 || padIndex >= kNumPads) return;
    {
        const juce::SpinLock::ScopedLockType sl(sampleLock);
        padSamples[static_cast<size_t>(padIndex)].reset();
    }
    uiSyncRevision.fetch_add(1, std::memory_order_release);
}

void DrumRackProcessor::clearAllSamples() {
    {
        const juce::SpinLock::ScopedLockType sl(sampleLock);
        for (auto& s : padSamples)
            s.reset();
    }
    uiSyncRevision.fetch_add(1, std::memory_order_release);
}

std::shared_ptr<const DrumRackProcessor::SampleAsset> DrumRackProcessor::getSampleForPad(int padIndex) const {
    if (padIndex < 0 || padIndex >= kNumPads) return nullptr;
    const juce::SpinLock::ScopedLockType sl(sampleLock);
    return padSamples[static_cast<size_t>(padIndex)];
}

void DrumRackProcessor::triggerPadAudition(int padIndex, int velocity) {
    if (padIndex < 0 || padIndex >= kNumPads) return;
    const juce::SpinLock::ScopedLockType sl(triggerLock);
    if (pendingUiTriggers.size() < 64)
        pendingUiTriggers.push_back({ padIndex, std::clamp(velocity, 1, 127) });
}

void DrumRackProcessor::triggerPadVoice(int padIndex, int velocity, int sampleOffset, bool anySoloActive) {
    if (padIndex < 0 || padIndex >= kNumPads) return;

    auto& ps = padStates[static_cast<size_t>(padIndex)];
    ps.hitFlash.store(1.0f, std::memory_order_relaxed);

    if (ps.muted.load(std::memory_order_relaxed))
        return;
    if (anySoloActive && !ps.soloed.load(std::memory_order_relaxed))
        return;

    std::shared_ptr<const SampleAsset> sample;
    {
        const juce::SpinLock::ScopedLockType sl(sampleLock);
        sample = padSamples[static_cast<size_t>(padIndex)];
    }
    if (!sample || sample->audio.getNumSamples() <= 0)
        return;

    const int chokeGrp = ps.chokeGroup.load(std::memory_order_relaxed);
    if (chokeGrp > 0) {
        // Smoothly choke any ringing voices in the same choke group (e.g., Closed HH chokes Open HH!)
        for (auto& v : voices) {
            if (v.active && v.chokeGroup == chokeGrp)
                v.choking = true;
        }
    }

    // Find an inactive voice, or steal the quietest / oldest voice
    Voice* slot = nullptr;
    for (auto& v : voices) {
        if (!v.active) { slot = &v; break; }
    }
    if (!slot) {
        double maxProgress = -1.0;
        for (auto& v : voices) {
            if (v.choking) { slot = &v; break; }
            if (v.samplePos > maxProgress) { maxProgress = v.samplePos; slot = &v; }
        }
    }
    if (!slot) slot = &voices[0];

    const float velNorm = std::clamp(static_cast<float>(velocity) / 127.0f, 0.05f, 1.0f);
    const float vSens   = ps.velSens.load(std::memory_order_relaxed);
    const float velGain = (1.0f - vSens) + vSens * (velNorm * velNorm * 0.55f + velNorm * 0.45f);
    const float padGain = juce::Decibels::decibelsToGain(ps.volumeDb.load(std::memory_order_relaxed)) * velGain;
    const float pan     = std::clamp(ps.pan.load(std::memory_order_relaxed), -1.0f, 1.0f);
    const float angle   = (pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;

    const float pitchSemi = ps.pitchSemi.load(std::memory_order_relaxed);
    const double ratio = (sample->sampleRate / std::max(8000.0, currentSampleRate))
                       * std::pow(2.0, static_cast<double>(pitchSemi) / 12.0);

    const float decayParam = std::clamp(ps.decay.load(std::memory_order_relaxed), 0.05f, 1.0f);
    float decayPerSample = 1.0f;
    if (decayParam < 0.995f) {
        // Exponential decay time from ~55 ms (5%) up to ~2.4 s (99%)
        double tauSec = 0.045 * std::pow(55.0, static_cast<double>(decayParam));
        decayPerSample = static_cast<float>(std::exp(-1.0 / std::max(1.0, tauSec * currentSampleRate)));
    }

    slot->active = true;
    slot->padIndex = padIndex;
    slot->chokeGroup = chokeGrp;
    slot->sample = std::move(sample);
    slot->samplePos = 0.0;
    slot->phaseInc = std::clamp(ratio, 0.25, 4.0);
    slot->gainL = padGain * std::cos(angle) * 1.41421356f;
    slot->gainR = padGain * std::sin(angle) * 1.41421356f;
    slot->envGain = 1.0f;
    slot->decayRate = decayPerSample;
    slot->choking = false;
    slot->startSampleOffset = std::max(0, sampleOffset);
}

void DrumRackProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    buffer.clear();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    bool anySolo = false;
    for (int i = 0; i < kNumPads; ++i) {
        if (padStates[static_cast<size_t>(i)].soloed.load(std::memory_order_relaxed)) {
            anySolo = true;
            break;
        }
    }

    // 1) Drain UI pad click audition triggers
    {
        const juce::SpinLock::ScopedLockType sl(triggerLock);
        for (const auto& trig : pendingUiTriggers)
            triggerPadVoice(trig.padIndex, trig.velocity, 0, anySolo);
        pendingUiTriggers.clear();
    }

    // 2) Process incoming MIDI NoteOn events from the drum tab / playhead
    for (const auto meta : midiMessages) {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn() && msg.getVelocity() > 0) {
            int padIdx = findPadIndexForMidiNote(msg.getNoteNumber());
            if (padIdx >= 0)
                triggerPadVoice(padIdx, msg.getVelocity(), std::clamp(meta.samplePosition, 0, numSamples - 1), anySolo);
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            for (auto& v : voices)
                v.choking = true;
        }
    }

    // 3) Render active polyphonic voices with linear interpolation & smooth choke fade (~12 ms)
    float* outL = buffer.getWritePointer(0);
    float* outR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;
    const float chokeCoeff = static_cast<float>(std::exp(-1.0 / std::max(1.0, 0.004 * currentSampleRate)));

    for (auto& v : voices) {
        if (!v.active || !v.sample) continue;

        const int len = v.sample->audio.getNumSamples();
        const float* srcL = v.sample->audio.getReadPointer(0);
        const float* srcR = v.sample->audio.getReadPointer(1);
        const int startS = v.startSampleOffset;
        v.startSampleOffset = 0;

        for (int s = startS; s < numSamples; ++s) {
            int i0 = static_cast<int>(v.samplePos);
            if (i0 >= len - 1) {
                v.active = false;
                v.sample.reset();
                break;
            }
            float frac = static_cast<float>(v.samplePos - static_cast<double>(i0));
            float sL = srcL[i0] * (1.0f - frac) + srcL[i0 + 1] * frac;
            float sR = srcR[i0] * (1.0f - frac) + srcR[i0 + 1] * frac;

            float g = v.envGain;
            outL[s] += sL * v.gainL * g;
            if (outR) outR[s] += sR * v.gainR * g;

            v.samplePos += v.phaseInc;
            v.envGain *= (v.choking ? chokeCoeff : v.decayRate);
            if (v.envGain < 0.0004f) {
                v.active = false;
                v.sample.reset();
                break;
            }
        }
    }

    // 3b) Render Built-in Browser Hover/Click Preview Voice (zero-glitch stereo audition)
    {
        std::shared_ptr<const SampleAsset> newPrev;
        bool doStart = false;
        bool doStop = false;
        {
            const juce::SpinLock::ScopedTryLockType sl(previewLock);
            if (sl.isLocked()) {
                if (pendingPreviewStart && pendingPreviewAsset) {
                    newPrev = std::move(pendingPreviewAsset);
                    pendingPreviewStart = false;
                    doStart = true;
                }
                if (pendingPreviewStop) {
                    pendingPreviewStop = false;
                    doStop = true;
                }
            }
        }
        if (doStart && newPrev && newPrev->audio.getNumSamples() > 1) {
            previewVoice.active = true;
            previewVoice.sample = std::move(newPrev);
            previewVoice.samplePos = 0.0;
            previewVoice.phaseInc = std::clamp(previewVoice.sample->sampleRate / std::max(8000.0, currentSampleRate), 0.25, 4.0);
            previewVoice.envGain = 1.0f;
            previewVoice.choking = false;
        } else if (doStop && previewVoice.active) {
            previewVoice.choking = true;
        }

        if (previewVoice.active && previewVoice.sample) {
            const int len = previewVoice.sample->audio.getNumSamples();
            const float* srcL = previewVoice.sample->audio.getReadPointer(0);
            const float* srcR = previewVoice.sample->audio.getReadPointer(1);
            const float pGain = previewGain.load(std::memory_order_relaxed);
            for (int s = 0; s < numSamples; ++s) {
                int i0 = static_cast<int>(previewVoice.samplePos);
                if (i0 >= len - 1) {
                    previewVoice.active = false;
                    previewVoice.sample.reset();
                    break;
                }
                float frac = static_cast<float>(previewVoice.samplePos - static_cast<double>(i0));
                float sL = srcL[i0] * (1.0f - frac) + srcL[i0 + 1] * frac;
                float sR = srcR[i0] * (1.0f - frac) + srcR[i0 + 1] * frac;
                float g = previewVoice.envGain * pGain;
                outL[s] += sL * g;
                if (outR) outR[s] += sR * g;
                previewVoice.samplePos += previewVoice.phaseInc;
                if (previewVoice.choking) {
                    previewVoice.envGain *= chokeCoeff;
                    if (previewVoice.envGain < 0.0005f) {
                        previewVoice.active = false;
                        previewVoice.sample.reset();
                        break;
                    }
                }
            }
        }
        previewActive.store(previewVoice.active, std::memory_order_relaxed);
    }

    // 4) Master output gain + soft protection + stereo metering
    const float mGain = juce::Decibels::decibelsToGain(masterGainDb.load(std::memory_order_relaxed));
    float pkL = 0.0f, pkR = 0.0f;
    for (int s = 0; s < numSamples; ++s) {
        float l = std::tanh(outL[s] * mGain * 0.92f) * 1.08f;
        outL[s] = l;
        pkL = std::max(pkL, std::abs(l));
        if (outR) {
            float r = std::tanh(outR[s] * mGain * 0.92f) * 1.08f;
            outR[s] = r;
            pkR = std::max(pkR, std::abs(r));
        } else {
            pkR = pkL;
        }
    }
    masterPeakL.store(std::max(pkL, masterPeakL.load(std::memory_order_relaxed) * 0.84f), std::memory_order_relaxed);
    masterPeakR.store(std::max(pkR, masterPeakR.load(std::memory_order_relaxed) * 0.84f), std::memory_order_relaxed);

    // Decay UI pad trigger flashes smoothly
    const float flashDecay = static_cast<float>(std::exp(-static_cast<double>(numSamples) / std::max(1.0, 0.14 * currentSampleRate)));
    for (int i = 0; i < kNumPads; ++i) {
        float f = padStates[static_cast<size_t>(i)].hitFlash.load(std::memory_order_relaxed);
        if (f > 0.005f)
            padStates[static_cast<size_t>(i)].hitFlash.store(f * flashDecay, std::memory_order_relaxed);
        else if (f > 0.0f)
            padStates[static_cast<size_t>(i)].hitFlash.store(0.0f, std::memory_order_relaxed);
    }
}

std::unique_ptr<juce::XmlElement> DrumRackProcessor::createKitXml() const {
    auto xml = std::make_unique<juce::XmlElement>("TabIoDrumRack");
    xml->setAttribute("version", 1);
    xml->setAttribute("masterGainDb", static_cast<double>(getMasterGainDb()));
    xml->setAttribute("currentPage", getCurrentPage());

    for (int i = 0; i < kNumPads; ++i) {
        auto sample = getSampleForPad(i);
        const auto& ps = padStates[static_cast<size_t>(i)];
        auto* pe = xml->createNewChildElement("Pad");
        pe->setAttribute("index", i);
        pe->setAttribute("tabNote", getPadDefinitions()[static_cast<size_t>(i)].tabMidiNote);
        if (sample && sample->sourceFile != juce::File())
            pe->setAttribute("file", sample->sourceFile.getFullPathName());
        pe->setAttribute("volDb", static_cast<double>(ps.volumeDb.load(std::memory_order_relaxed)));
        pe->setAttribute("pan", static_cast<double>(ps.pan.load(std::memory_order_relaxed)));
        pe->setAttribute("pitch", static_cast<double>(ps.pitchSemi.load(std::memory_order_relaxed)));
        pe->setAttribute("decay", static_cast<double>(ps.decay.load(std::memory_order_relaxed)));
        pe->setAttribute("velSens", static_cast<double>(ps.velSens.load(std::memory_order_relaxed)));
        pe->setAttribute("choke", ps.chokeGroup.load(std::memory_order_relaxed));
        pe->setAttribute("muted", ps.muted.load(std::memory_order_relaxed));
        pe->setAttribute("soloed", ps.soloed.load(std::memory_order_relaxed));
    }
    return xml;
}

void DrumRackProcessor::loadKitFromXml(const juce::XmlElement& xml) {
    if (!xml.hasTagName("TabIoDrumRack"))
        return;

    setMasterGainDb(static_cast<float>(xml.getDoubleAttribute("masterGainDb", 0.0)));
    setCurrentPage(xml.getIntAttribute("currentPage", 0));

    for (auto* pe : xml.getChildWithTagNameIterator("Pad")) {
        int idx = pe->getIntAttribute("index", -1);
        if (idx < 0 || idx >= kNumPads) continue;
        auto& ps = padStates[static_cast<size_t>(idx)];
        ps.volumeDb.store(static_cast<float>(pe->getDoubleAttribute("volDb", 0.0)), std::memory_order_relaxed);
        ps.pan.store(static_cast<float>(pe->getDoubleAttribute("pan", 0.0)), std::memory_order_relaxed);
        ps.pitchSemi.store(static_cast<float>(pe->getDoubleAttribute("pitch", 0.0)), std::memory_order_relaxed);
        ps.decay.store(static_cast<float>(pe->getDoubleAttribute("decay", 1.0)), std::memory_order_relaxed);
        ps.velSens.store(static_cast<float>(pe->getDoubleAttribute("velSens", 0.85)), std::memory_order_relaxed);
        ps.chokeGroup.store(pe->getIntAttribute("choke", getPadDefinitions()[static_cast<size_t>(idx)].defaultChokeGroup), std::memory_order_relaxed);
        ps.muted.store(pe->getBoolAttribute("muted", false), std::memory_order_relaxed);
        ps.soloed.store(pe->getBoolAttribute("soloed", false), std::memory_order_relaxed);

        juce::String filePath = pe->getStringAttribute("file");
        if (filePath.isNotEmpty()) {
            juce::String err;
            loadSampleForPad(idx, juce::File(filePath), err);
        } else {
            clearSampleForPad(idx);
        }
    }
    uiSyncRevision.fetch_add(1, std::memory_order_release);
}

void DrumRackProcessor::getStateInformation(juce::MemoryBlock& destData) {
    if (auto xml = createKitXml())
        copyXmlToBinary(*xml, destData);
}

void DrumRackProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        loadKitFromXml(*xml);
}

//==============================================================================
// Ableton-Style Paginated 8-Pad Drum Rack Editor UI
//==============================================================================
namespace {

class AbletonKnobLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float pos, float startA, float endA, juce::Slider& s) override {
        auto r = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                        static_cast<float>(width), static_cast<float>(height)).reduced(3.0f);
        float cx = r.getCentreX();
        float cy = r.getCentreY();
        float rad = std::min(r.getWidth(), r.getHeight()) * 0.5f;
        float angle = startA + pos * (endA - startA);

        juce::Path bgArc, valArc;
        bgArc.addCentredArc(cx, cy, rad - 1.5f, rad - 1.5f, 0.0f, startA, endA, true);
        g.setColour(juce::Colour(0xff2d3138));
        g.strokePath(bgArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        auto accent = s.findColour(juce::Slider::rotarySliderFillColourId);
        if (accent.isTransparent()) accent = juce::Colour(0xfff59e0b);
        valArc.addCentredArc(cx, cy, rad - 1.5f, rad - 1.5f, 0.0f, startA, angle, true);
        g.setColour(s.isEnabled() ? accent : accent.withAlpha(0.3f));
        g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        float kr = rad - 5.5f;
        g.setColour(juce::Colour(0xff1e2126));
        g.fillEllipse(cx - kr, cy - kr, kr * 2.0f, kr * 2.0f);
        g.setColour(juce::Colour(0xff4b515c));
        g.drawEllipse(cx - kr, cy - kr, kr * 2.0f, kr * 2.0f, 1.0f);

        juce::Path ptr;
        ptr.addRoundedRectangle(-1.2f, -kr + 2.0f, 2.4f, kr * 0.65f, 1.0f);
        ptr.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
        g.setColour(juce::Colours::white.withAlpha(s.isEnabled() ? 0.92f : 0.35f));
        g.fillPath(ptr);
    }
};

//==============================================================================
// Ableton-Style Integrated Sample Browser (Hover-to-Preview + Drag-to-Pad)
//==============================================================================
class SampleBrowserPanel : public juce::Component,
                           public juce::ListBoxModel,
                           private juce::Timer {
public:
    struct Entry {
        juce::File file;
        bool isDirectory = false;
        juce::String extUpper;
    };

    SampleBrowserPanel(DrumRackProcessor& rackRef)
        : rack(rackRef) {
        upBtn.setButtonText("^");
        upBtn.setTooltip(i18n::tr("Parent folder", "Üst klasör"));
        upBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff262b34));
        upBtn.onClick = [this]() {
            auto parent = currentDir.getParentDirectory();
            if (parent.isDirectory() && parent != currentDir)
                navigateTo(parent);
        };
        addAndMakeVisible(upBtn);

        addFolderBtn.setButtonText(i18n::tr("+ Folder", "+ Klasör"));
        addFolderBtn.setTooltip(i18n::tr("Add sample pack folder to Places", "Sample klasörü ekle ve aç"));
        addFolderBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.35f));
        addFolderBtn.onClick = [this]() { browseAddFolder(); };
        addAndMakeVisible(addFolderBtn);

        placesCombo.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1b1f27));
        placesCombo.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff333a47));
        placesCombo.onChange = [this]() {
            int id = placesCombo.getSelectedId();
            if (id >= 1 && id <= static_cast<int>(placeDirs.size()))
                navigateTo(placeDirs[static_cast<size_t>(id - 1)], false);
        };
        addAndMakeVisible(placesCombo);

        searchBox.setTextToShowWhenEmpty(i18n::tr("Filter samples...", "Sample filtrele..."), juce::Colour(0xff64748b));
        searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff14171d));
        searchBox.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff2e3440));
        searchBox.onTextChange = [this]() { rebuildEntries(); };
        addAndMakeVisible(searchBox);

        listBox.setModel(this);
        listBox.setRowHeight(24);
        listBox.setColour(juce::ListBox::backgroundColourId, juce::Colour(0xff13161c));
        listBox.setColour(juce::ListBox::outlineColourId, juce::Colour(0xff2c323e));
        listBox.setOutlineThickness(1);
        listBox.addMouseListener(this, true);
        addAndMakeVisible(listBox);

        hoverPreviewBtn.setButtonText(i18n::tr("Hover", "Hover"));
        hoverPreviewBtn.setClickingTogglesState(true);
        hoverPreviewBtn.setToggleState(true, juce::dontSendNotification);
        hoverPreviewBtn.setTooltip(i18n::tr("Auto-play audio files on mouse hover (Ableton style)",
                                            "Fare ile ses dosyalarının üzerine gelince otomatik çal (Ableton tarzı)"));
        hoverPreviewBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff252932));
        hoverPreviewBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffd97706));
        hoverPreviewBtn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible(hoverPreviewBtn);

        stopPrevBtn.setButtonText("Stop");
        stopPrevBtn.setTooltip(i18n::tr("Stop preview", "Önizlemeyi durdur"));
        stopPrevBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff38252a));
        stopPrevBtn.onClick = [this]() {
            rack.stopPreview();
            playingRow = -1;
            listBox.repaint();
        };
        addAndMakeVisible(stopPrevBtn);

        prevVolSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        prevVolSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        prevVolSlider.setRange(0.0, 1.2, 0.02);
        prevVolSlider.setValue(rack.getPreviewGain(), juce::dontSendNotification);
        prevVolSlider.setTooltip(i18n::tr("Preview volume", "Önizleme sesi"));
        prevVolSlider.onValueChange = [this]() {
            rack.setPreviewGain(static_cast<float>(prevVolSlider.getValue()));
        };
        addAndMakeVisible(prevVolSlider);

        assignBtn.setButtonText(i18n::tr("-> Pad", "-> Pad"));
        assignBtn.setTooltip(i18n::tr("Load selected sample onto active pad", "Seçili sample'ı aktif pad'e yükle"));
        assignBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.35f));
        assignBtn.onClick = [this]() {
            int r = listBox.getSelectedRow();
            if (r >= 0 && r < static_cast<int>(entries.size()) && !entries[static_cast<size_t>(r)].isDirectory) {
                if (onLoadToSelectedPad) onLoadToSelectedPad(entries[static_cast<size_t>(r)].file);
            }
        };
        addAndMakeVisible(assignBtn);

        loadBrowserPrefs();
        rebuildPlacesCombo();
        if (!currentDir.isDirectory())
            currentDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
        navigateTo(currentDir, false);
        startTimerHz(30);
    }

    ~SampleBrowserPanel() override {
        stopTimer();
        listBox.removeMouseListener(this);
    }

    std::function<void(const juce::File&)> onLoadToSelectedPad;
    std::function<void(const juce::File&, juce::Point<int> screenPos)> onDragSampleMove;
    std::function<void(const juce::File&, juce::Point<int> screenPos)> onDragSampleDrop;
    std::function<void()> onDragSampleCancel;

    static bool isAudioFile(const juce::File& f) {
        auto ext = f.getFileExtension().toLowerCase();
        return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3";
    }

    void navigateTo(const juce::File& dir, bool savePrefs = true) {
        if (!dir.isDirectory()) return;
        currentDir = dir;
        hoveredRow = -1;
        pendingHoverRow = -1;
        playingRow = -1;
        rebuildEntries();
        if (savePrefs)
            saveBrowserPrefs();
        repaint();
    }

    int getNumRows() override { return static_cast<int>(entries.size()); }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override {
        if (row < 0 || row >= static_cast<int>(entries.size())) return;
        const auto& ent = entries[static_cast<size_t>(row)];
        const bool isHover = (row == hoveredRow);
        const bool isPlaying = (row == playingRow && rack.isPreviewPlaying());

        juce::Colour bg = selected ? theme::accentBlue.withAlpha(0.32f)
            : (isHover ? juce::Colour(0xff262d3a)
                       : (row % 2 == 0 ? juce::Colour(0xff141820) : juce::Colour(0xff181c25)));
        g.fillAll(bg);

        if (isPlaying) {
            g.setColour(theme::accentGreen.withAlpha(0.18f));
            g.fillRect(0, 0, width, height);
            g.setColour(theme::accentGreen);
            g.fillRect(0, 2, 3, height - 4);
        }

        if (ent.isDirectory) {
            // Crisp amber folder icon
            auto ic = juce::Rectangle<float>(8.0f, static_cast<float>(height) * 0.5f - 5.0f, 12.0f, 9.5f);
            g.setColour(theme::accentAmber);
            g.fillRoundedRectangle(ic.getX(), ic.getY() - 2.0f, 5.5f, 3.0f, 1.0f);
            g.fillRoundedRectangle(ic, 1.8f);

            g.setColour(juce::Colour(0xfffde68a));
            g.setFont(juce::Font(11.5f, juce::Font::bold));
            g.drawText(ent.file.getFileName(), 26, 0, width - 32, height, juce::Justification::centredLeft, true);
        } else {
            // Audio play/wave icon
            if (isPlaying) {
                juce::Path tri;
                float cy = static_cast<float>(height) * 0.5f;
                tri.addTriangle(9.0f, cy - 4.5f, 9.0f, cy + 4.5f, 17.5f, cy);
                g.setColour(theme::accentGreen);
                g.fillPath(tri);
            } else {
                float cy = static_cast<float>(height) * 0.5f;
                g.setColour(isHover ? theme::accentCyan : juce::Colour(0xff64748b));
                g.fillRect(9.0f, cy - 2.5f, 2.0f, 5.0f);
                g.fillRect(12.5f, cy - 5.0f, 2.0f, 10.0f);
                g.fillRect(16.0f, cy - 3.0f, 2.0f, 6.0f);
            }

            // Extension badge on right (WAV / MP3 / FLAC)
            auto badge = juce::Rectangle<float>(static_cast<float>(width - 38), 4.0f, 32.0f, static_cast<float>(height - 8));
            g.setColour(juce::Colour(0xff232936));
            g.fillRoundedRectangle(badge, 3.0f);
            g.setColour(isPlaying ? theme::accentGreen : juce::Colour(0xff94a3b8));
            g.setFont(juce::Font(8.5f, juce::Font::bold));
            g.drawText(ent.extUpper, badge, juce::Justification::centred);

            g.setColour(isPlaying ? juce::Colours::white : (isHover ? juce::Colour(0xfff1f5f9) : juce::Colour(0xffcbd5e1)));
            g.setFont(juce::Font(11.3f, isPlaying ? juce::Font::bold : juce::Font::plain));
            g.drawText(ent.file.getFileNameWithoutExtension(), 24, 0, width - 66, height, juce::Justification::centredLeft, true);
        }
    }

    void listBoxItemClicked(int row, const juce::MouseEvent& e) override {
        if (row < 0 || row >= static_cast<int>(entries.size())) return;
        const auto& ent = entries[static_cast<size_t>(row)];
        if (e.mods.isRightButtonDown()) {
            if (!ent.isDirectory) {
                juce::PopupMenu menu;
                menu.addItem(1, i18n::tr("Load onto Selected Pad", "Seçili Pad'e Yükle"));
                menu.addItem(2, i18n::tr("Preview Sound", "Sesi Önizle"));
                menu.addSeparator();
                menu.addItem(3, i18n::tr("Reveal in Explorer", "Klasörde Göster"));
                auto f = ent.file;
                menu.showMenuAsync(juce::PopupMenu::Options(), [this, row, f](int res) {
                    if (res == 1 && onLoadToSelectedPad) onLoadToSelectedPad(f);
                    else if (res == 2) triggerRowPreview(row);
                    else if (res == 3) f.revealToUser();
                });
            }
            return;
        }
        if (!ent.isDirectory)
            triggerRowPreview(row);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override {
        if (row < 0 || row >= static_cast<int>(entries.size())) return;
        const auto& ent = entries[static_cast<size_t>(row)];
        if (ent.isDirectory) {
            navigateTo(ent.file);
        } else if (onLoadToSelectedPad) {
            rack.stopPreview();
            onLoadToSelectedPad(ent.file);
        }
    }

    void selectedRowsChanged(int lastRowSelected) override {
        if (lastRowSelected >= 0 && lastRowSelected < static_cast<int>(entries.size())) {
            const auto& ent = entries[static_cast<size_t>(lastRowSelected)];
            if (!ent.isDirectory && hoverPreviewBtn.getToggleState())
                triggerRowPreview(lastRowSelected);
        }
    }

    void returnKeyPressed(int lastRowSelected) override {
        if (lastRowSelected >= 0 && lastRowSelected < static_cast<int>(entries.size())) {
            const auto& ent = entries[static_cast<size_t>(lastRowSelected)];
            if (ent.isDirectory) navigateTo(ent.file);
            else if (onLoadToSelectedPad) { rack.stopPreview(); onLoadToSelectedPad(ent.file); }
        }
    }

    // Hover-to-preview & drag-from-browser-to-pad mouse tracking on listBox
    void mouseMove(const juce::MouseEvent& e) override {
        if (e.eventComponent == &listBox.getVerticalScrollBar()
            || e.eventComponent == &listBox.getHorizontalScrollBar())
            return;

        auto rel = e.getEventRelativeTo(&listBox);
        if (!listBox.getLocalBounds().contains(rel.getPosition()))
            return;

        int row = listBox.getRowContainingPosition(rel.x, rel.y);
        if (row != hoveredRow) {
            hoveredRow = row;
            if (hoverPreviewBtn.getToggleState() && row >= 0 && row < static_cast<int>(entries.size())
                && !entries[static_cast<size_t>(row)].isDirectory) {
                pendingHoverRow = row;
                hoverTriggerAtMs = juce::Time::getMillisecondCounterHiRes() + 55.0; // crisp 55 ms debounce!
            } else {
                pendingHoverRow = -1;
            }
            listBox.repaint();
        }
    }

    void mouseExit(const juce::MouseEvent& e) override {
        if (e.eventComponent == &listBox && !isDraggingSample) {
            hoveredRow = -1;
            pendingHoverRow = -1;
            listBox.repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!e.mods.isLeftButtonDown() || e.mods.isRightButtonDown()) return;
        if (e.eventComponent == &listBox.getVerticalScrollBar()
            || e.eventComponent == &listBox.getHorizontalScrollBar())
            return;

        auto rel = e.getEventRelativeTo(&listBox);
        int row = listBox.getRowContainingPosition(rel.x, rel.y);
        if (row >= 0 && row < static_cast<int>(entries.size()) && !entries[static_cast<size_t>(row)].isDirectory) {
            dragCandidateFile = entries[static_cast<size_t>(row)].file;
            dragStartScreenPos = e.getScreenPosition();
            isDraggingSample = false;
        } else {
            dragCandidateFile = juce::File();
            isDraggingSample = false;
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragCandidateFile == juce::File() || !e.mods.isLeftButtonDown()) return;
        auto scr = e.getScreenPosition();
        if (!isDraggingSample && scr.getDistanceFrom(dragStartScreenPos) >= 6) {
            isDraggingSample = true;
            pendingHoverRow = -1;
        }
        if (isDraggingSample && onDragSampleMove)
            onDragSampleMove(dragCandidateFile, scr);
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (isDraggingSample) {
            auto f = dragCandidateFile;
            auto scr = e.getScreenPosition();
            isDraggingSample = false;
            dragCandidateFile = juce::File();
            if (onDragSampleDrop)
                onDragSampleDrop(f, scr);
        } else {
            dragCandidateFile = juce::File();
        }
    }

    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff1b1f27));
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(juce::Colour(0xff303644));
        g.drawRoundedRectangle(r, 6.0f, 1.0f);

        g.setColour(theme::accentAmber);
        g.setFont(juce::Font(11.0f, juce::Font::bold));
        g.drawText(i18n::tr("SAMPLE BROWSER", "SAMPLE TARAYICI"), 10, 8, getWidth() - 92, 18, juce::Justification::centredLeft);

        // Current path breadcrumb
        g.setColour(juce::Colour(0xff94a3b8));
        g.setFont(juce::Font(9.8f));
        juce::String p = currentDir.getFullPathName();
        if (p.length() > 36)
            p = "..." + p.substring(p.length() - 34);
        g.drawText(p, 10, 62, getWidth() - 20, 15, juce::Justification::centredLeft, true);
    }

    void resized() override {
        auto r = getLocalBounds().reduced(8, 6);
        // Header row
        auto topR = r.removeFromTop(24);
        addFolderBtn.setBounds(topR.removeFromRight(76));
        r.removeFromTop(6);

        // Places + Up button row
        auto navR = r.removeFromTop(24);
        upBtn.setBounds(navR.removeFromLeft(26));
        navR.removeFromLeft(4);
        placesCombo.setBounds(navR);
        r.removeFromTop(18); // Space for current folder path text

        // Search box
        searchBox.setBounds(r.removeFromTop(24));
        r.removeFromTop(6);

        // Footer preview strip
        auto foot1 = r.removeFromBottom(24);
        assignBtn.setBounds(foot1.removeFromRight(58));
        foot1.removeFromRight(4);
        stopPrevBtn.setBounds(foot1.removeFromRight(40));
        foot1.removeFromRight(4);
        hoverPreviewBtn.setBounds(foot1.removeFromLeft(54));
        foot1.removeFromLeft(4);
        prevVolSlider.setBounds(foot1);
        r.removeFromBottom(6);

        listBox.setBounds(r);
    }

private:
    void timerCallback() override {
        if (pendingHoverRow >= 0 && juce::Time::getMillisecondCounterHiRes() >= hoverTriggerAtMs) {
            int r = pendingHoverRow;
            pendingHoverRow = -1;
            if (r == hoveredRow && hoverPreviewBtn.getToggleState())
                triggerRowPreview(r);
        }
        bool nowPlaying = rack.isPreviewPlaying();
        if (nowPlaying != wasPlaying) {
            wasPlaying = nowPlaying;
            if (!nowPlaying) playingRow = -1;
            listBox.repaint();
        }
    }

    void triggerRowPreview(int row) {
        if (row < 0 || row >= static_cast<int>(entries.size())) return;
        const auto& ent = entries[static_cast<size_t>(row)];
        if (ent.isDirectory) return;
        if (rack.previewSampleFile(ent.file)) {
            playingRow = row;
            wasPlaying = true;
            listBox.repaint();
        }
    }

    void rebuildEntries() {
        entries.clear();
        if (!currentDir.isDirectory()) {
            listBox.updateContent();
            return;
        }
        const auto filterQ = searchBox.getText().trim().toLowerCase();

        auto subDirs = currentDir.findChildFiles(juce::File::findDirectories, false);
        subDirs.sort();
        for (const auto& d : subDirs) {
            if (d.isHidden()) continue;
            if (filterQ.isNotEmpty() && !d.getFileName().toLowerCase().contains(filterQ))
                continue;
            entries.push_back({ d, true, {} });
        }

        auto files = currentDir.findChildFiles(juce::File::findFiles, false);
        files.sort();
        for (const auto& f : files) {
            if (f.isHidden() || !isAudioFile(f)) continue;
            if (filterQ.isNotEmpty() && !f.getFileName().toLowerCase().contains(filterQ))
                continue;
            auto ext = f.getFileExtension().trimCharactersAtStart(".").toUpperCase();
            entries.push_back({ f, false, ext });
        }

        listBox.updateContent();
        listBox.repaint();
    }

    void rebuildPlacesCombo() {
        placesCombo.clear(juce::dontSendNotification);
        placeDirs.clear();

        auto addPlace = [&](const juce::String& label, const juce::File& dir) {
            if (!dir.isDirectory()) return;
            for (const auto& existing : placeDirs)
                if (existing == dir) return;
            placeDirs.push_back(dir);
            placesCombo.addItem(label, static_cast<int>(placeDirs.size()));
        };

        for (const auto& fav : favoriteFolders)
            addPlace("* " + fav.getFileName(), fav);

        addPlace(i18n::tr("Music", "Müzik"), juce::File::getSpecialLocation(juce::File::userMusicDirectory));
        addPlace(i18n::tr("Desktop", "Masaüstü"), juce::File::getSpecialLocation(juce::File::userDesktopDirectory));
        addPlace(i18n::tr("Documents", "Belgeler"), juce::File::getSpecialLocation(juce::File::userDocumentsDirectory));
        auto dl = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");
        if (dl.isDirectory()) addPlace(i18n::tr("Downloads", "İndirilenler"), dl);

        int selId = 0;
        for (size_t i = 0; i < placeDirs.size(); ++i) {
            if (placeDirs[i] == currentDir) { selId = static_cast<int>(i) + 1; break; }
        }
        if (selId > 0) placesCombo.setSelectedId(selId, juce::dontSendNotification);
        else placesCombo.setText(currentDir.getFileName(), juce::dontSendNotification);
    }

    void browseAddFolder() {
        folderChooser = std::make_unique<juce::FileChooser>(
            i18n::tr("Select Drum Sample Pack Folder", "Davul Sample Klasörü Seçin"),
            currentDir);
        folderChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& fc) {
                auto dir = fc.getResult();
                if (!dir.isDirectory()) return;
                bool exists = false;
                for (const auto& f : favoriteFolders)
                    if (f == dir) { exists = true; break; }
                if (!exists)
                    favoriteFolders.insert(favoriteFolders.begin(), dir);
                if (favoriteFolders.size() > 12)
                    favoriteFolders.resize(12);
                currentDir = dir;
                rebuildPlacesCombo();
                navigateTo(dir, true);
            });
    }

    static juce::File getPrefsFile() {
        auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("tab.io");
        dir.createDirectory();
        return dir.getChildFile("drum_rack_browser.xml");
    }

    void loadBrowserPrefs() {
        auto f = getPrefsFile();
        if (!f.existsAsFile()) return;
        if (auto xml = juce::XmlDocument::parse(f)) {
            juce::File last(xml->getStringAttribute("lastDir"));
            if (last.isDirectory()) currentDir = last;
            for (auto* c : xml->getChildWithTagNameIterator("Place")) {
                juce::File pf(c->getStringAttribute("path"));
                if (pf.isDirectory()) favoriteFolders.push_back(pf);
            }
        }
    }

    void saveBrowserPrefs() const {
        juce::XmlElement xml("DrumRackBrowser");
        xml.setAttribute("lastDir", currentDir.getFullPathName());
        for (const auto& pf : favoriteFolders) {
            auto* c = xml.createNewChildElement("Place");
            c->setAttribute("path", pf.getFullPathName());
        }
        xml.writeTo(getPrefsFile());
    }

    DrumRackProcessor& rack;
    juce::File currentDir { juce::File::getSpecialLocation(juce::File::userMusicDirectory) };
    std::vector<juce::File> favoriteFolders;
    std::vector<juce::File> placeDirs;
    std::vector<Entry> entries;

    int hoveredRow = -1;
    int pendingHoverRow = -1;
    double hoverTriggerAtMs = 0.0;
    int playingRow = -1;
    bool wasPlaying = false;

    juce::File dragCandidateFile;
    juce::Point<int> dragStartScreenPos;
    bool isDraggingSample = false;

    juce::TextButton upBtn, addFolderBtn, hoverPreviewBtn, stopPrevBtn, assignBtn;
    juce::ComboBox placesCombo;
    juce::TextEditor searchBox;
    juce::ListBox listBox;
    juce::Slider prevVolSlider;
    std::unique_ptr<juce::FileChooser> folderChooser;
};

class DrumRackEditor : public juce::AudioProcessorEditor,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer {
public:
    explicit DrumRackEditor(DrumRackProcessor& proc)
        : juce::AudioProcessorEditor(&proc), rack(proc), browserPanel(proc) {
        setLookAndFeel(&knobLaf);

        // Integrated Ableton-style Left Sample Browser
        browserToggleBtn.setButtonText(i18n::tr("Browser", "Tarayıcı"));
        browserToggleBtn.setClickingTogglesState(true);
        browserToggleBtn.setToggleState(true, juce::dontSendNotification);
        browserToggleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff262b35));
        browserToggleBtn.setColour(juce::TextButton::buttonOnColourId, theme::accentBlue.darker(0.30f));
        browserToggleBtn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
        browserToggleBtn.onClick = [this]() {
            showBrowser = browserToggleBtn.getToggleState();
            browserPanel.setVisible(showBrowser);
            setSize(showBrowser ? 1140 : 860, 568);
            resized();
            repaint();
        };
        addAndMakeVisible(browserToggleBtn);

        browserPanel.onLoadToSelectedPad = [this](const juce::File& f) {
            juce::String err;
            if (rack.loadSampleForPad(selectedPad, f, err)) {
                statusText = i18n::tr("Loaded onto TAB ", "Yüklendi - TAB ")
                    + juce::String(DrumRackProcessor::getPadDefinitions()[static_cast<size_t>(selectedPad)].tabMidiNote)
                    + ": " + f.getFileName();
                syncInspectorFromSelectedPad();
                rack.triggerPadAudition(selectedPad, 114);
            } else {
                statusText = err;
            }
            repaint();
        };
        browserPanel.onDragSampleMove = [this](const juce::File& f, juce::Point<int> screenPos) {
            auto local = getLocalPoint(nullptr, screenPos);
            internalDragFile = f;
            internalDragPos = local;
            dragHoverSlot = findPadSlotAt(local.x, local.y);
            repaint();
        };
        browserPanel.onDragSampleDrop = [this](const juce::File& f, juce::Point<int> screenPos) {
            auto local = getLocalPoint(nullptr, screenPos);
            int slot = findPadSlotAt(local.x, local.y);
            internalDragFile = juce::File();
            dragHoverSlot = -1;
            if (slot >= 0) {
                int padIdx = rack.getCurrentPage() * DrumRackProcessor::kPadsPerPage + slot;
                juce::String err;
                if (rack.loadSampleForPad(padIdx, f, err)) {
                    selectedPad = padIdx;
                    statusText = i18n::tr("Dropped onto TAB ", "Bırakıldı - TAB ")
                        + juce::String(DrumRackProcessor::getPadDefinitions()[static_cast<size_t>(padIdx)].tabMidiNote)
                        + ": " + f.getFileName();
                    syncInspectorFromSelectedPad();
                    rack.stopPreview();
                    rack.triggerPadAudition(padIdx, 114);
                } else {
                    statusText = err;
                }
            }
            repaint();
        };
        addAndMakeVisible(browserPanel);

        // 4 Page buttons (Ableton bank style)
        for (int p = 0; p < DrumRackProcessor::kNumPages; ++p) {
            auto& btn = pageBtns[static_cast<size_t>(p)];
            btn.setButtonText(DrumRackProcessor::getPageTitle(p));
            btn.setRadioGroupId(731);
            btn.setClickingTogglesState(true);
            btn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff252932));
            btn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffd97706));
            btn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffcbd5e1));
            btn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
            btn.onClick = [this, p]() { setActivePage(p); };
            addAndMakeVisible(btn);
        }

        prevPageBtn.setButtonText("<");
        prevPageBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff252932));
        prevPageBtn.onClick = [this]() {
            int p = (rack.getCurrentPage() + DrumRackProcessor::kNumPages - 1) % DrumRackProcessor::kNumPages;
            setActivePage(p);
        };
        addAndMakeVisible(prevPageBtn);

        nextPageBtn.setButtonText(">");
        nextPageBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff252932));
        nextPageBtn.onClick = [this]() {
            int p = (rack.getCurrentPage() + 1) % DrumRackProcessor::kNumPages;
            setActivePage(p);
        };
        addAndMakeVisible(nextPageBtn);

        loadKitBtn.setButtonText(i18n::tr("Load Kit", "Kit Yükle"));
        loadKitBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2b313c));
        loadKitBtn.onClick = [this]() { browseLoadKit(); };
        addAndMakeVisible(loadKitBtn);

        saveKitBtn.setButtonText(i18n::tr("Save Kit", "Kit Kaydet"));
        saveKitBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2b313c));
        saveKitBtn.onClick = [this]() { browseSaveKit(); };
        addAndMakeVisible(saveKitBtn);

        clearKitBtn.setButtonText(i18n::tr("Clear", "Temizle"));
        clearKitBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff452529));
        clearKitBtn.onClick = [this]() {
            rack.clearAllSamples();
            syncInspectorFromSelectedPad();
            repaint();
        };
        addAndMakeVisible(clearKitBtn);

        // Selected pad controls (Bottom Ableton Simpler Strip)
        padLoadBtn.setButtonText(i18n::tr("Load Sample...", "Sample Yükle..."));
        padLoadBtn.setColour(juce::TextButton::buttonColourId, theme::accentBlue.darker(0.32f));
        padLoadBtn.onClick = [this]() { browseSampleForPad(selectedPad); };
        addAndMakeVisible(padLoadBtn);

        padTestBtn.setButtonText(i18n::tr("Hit", "Çal"));
        padTestBtn.setColour(juce::TextButton::buttonColourId, theme::accentGreen.darker(0.35f));
        padTestBtn.onClick = [this]() { rack.triggerPadAudition(selectedPad, 114); };
        addAndMakeVisible(padTestBtn);

        padClearBtn.setButtonText(i18n::tr("Clear", "Sil"));
        padClearBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff4a2529));
        padClearBtn.onClick = [this]() {
            rack.clearSampleForPad(selectedPad);
            syncInspectorFromSelectedPad();
            repaint();
        };
        addAndMakeVisible(padClearBtn);

        padMuteBtn.setButtonText("M");
        padMuteBtn.setClickingTogglesState(true);
        padMuteBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2a2e37));
        padMuteBtn.setColour(juce::TextButton::buttonOnColourId, theme::accentRed);
        padMuteBtn.onClick = [this]() {
            rack.getPadState(selectedPad).muted.store(padMuteBtn.getToggleState(), std::memory_order_relaxed);
            repaint();
        };
        addAndMakeVisible(padMuteBtn);

        padSoloBtn.setButtonText("S");
        padSoloBtn.setClickingTogglesState(true);
        padSoloBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2a2e37));
        padSoloBtn.setColour(juce::TextButton::buttonOnColourId, theme::accentAmber);
        padSoloBtn.onClick = [this]() {
            rack.getPadState(selectedPad).soloed.store(padSoloBtn.getToggleState(), std::memory_order_relaxed);
            repaint();
        };
        addAndMakeVisible(padSoloBtn);

        chokeCombo.addItem(i18n::tr("Choke: Off", "Choke: Kapalı"), 1);
        chokeCombo.addItem(i18n::tr("Choke: Group 1 (HH)", "Choke: Grup 1 (HH)"), 2);
        chokeCombo.addItem(i18n::tr("Choke: Group 2", "Choke: Grup 2"), 3);
        chokeCombo.addItem(i18n::tr("Choke: Group 3", "Choke: Grup 3"), 4);
        chokeCombo.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1e222a));
        chokeCombo.onChange = [this]() {
            int id = chokeCombo.getSelectedId();
            if (id >= 1)
                rack.getPadState(selectedPad).chokeGroup.store(id - 1, std::memory_order_relaxed);
        };
        addAndMakeVisible(chokeCombo);

        auto setupKnob = [&](juce::Slider& s, juce::Label& lbl, juce::Label& val,
                             const juce::String& name, double lo, double hi, double step, double defVal,
                             juce::Colour col, std::function<void(double)> fn) {
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            s.setRange(lo, hi, step);
            s.setDoubleClickReturnValue(true, defVal);
            s.setColour(juce::Slider::rotarySliderFillColourId, col);
            s.onValueChange = [this, &s, cb = std::move(fn)]() {
                cb(s.getValue());
                updateKnobValueLabels();
            };
            addAndMakeVisible(s);

            lbl.setText(name, juce::dontSendNotification);
            lbl.setFont(juce::Font(9.5f, juce::Font::bold));
            lbl.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
            lbl.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(lbl);

            val.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::plain));
            val.setColour(juce::Label::textColourId, juce::Colour(0xffe2e8f0));
            val.setJustificationType(juce::Justification::centred);
            addAndMakeVisible(val);
        };

        setupKnob(volKnob,   volLbl,   volVal,   "VOL",   -24.0, 12.0, 0.2, 0.0,   theme::accentAmber,
                  [this](double v) { rack.getPadState(selectedPad).volumeDb.store(static_cast<float>(v), std::memory_order_relaxed); });
        setupKnob(panKnob,   panLbl,   panVal,   "PAN",   -1.0,  1.0,  0.02, 0.0,  theme::accentCyan,
                  [this](double v) { rack.getPadState(selectedPad).pan.store(static_cast<float>(v), std::memory_order_relaxed); });
        setupKnob(pitchKnob, pitchLbl, pitchVal, "PITCH", -12.0, 12.0, 0.1, 0.0,   theme::accentBlue,
                  [this](double v) { rack.getPadState(selectedPad).pitchSemi.store(static_cast<float>(v), std::memory_order_relaxed); });
        setupKnob(decayKnob, decayLbl, decayVal, "DECAY",  5.0,  100.0, 1.0, 100.0, juce::Colour(0xffc084fc),
                  [this](double v) { rack.getPadState(selectedPad).decay.store(static_cast<float>(v * 0.01), std::memory_order_relaxed); });
        setupKnob(velKnob,   velLbl,   velVal,   "VEL",    0.0,  100.0, 1.0, 85.0,  theme::accentGreen,
                  [this](double v) { rack.getPadState(selectedPad).velSens.store(static_cast<float>(v * 0.01), std::memory_order_relaxed); });

        masterKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        masterKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        masterKnob.setRange(-24.0, 12.0, 0.2);
        masterKnob.setDoubleClickReturnValue(true, 0.0);
        masterKnob.setColour(juce::Slider::rotarySliderFillColourId, theme::accentGreen);
        masterKnob.setTooltip("Master Output dB");
        masterKnob.onValueChange = [this]() { rack.setMasterGainDb(static_cast<float>(masterKnob.getValue())); repaint(); };
        addAndMakeVisible(masterKnob);

        setActivePage(rack.getCurrentPage());
        syncInspectorFromSelectedPad();
        setSize(1140, 568);
        startTimerHz(30);
    }

    ~DrumRackEditor() override {
        stopTimer();
        rack.stopPreview();
        setLookAndFeel(nullptr);
    }

    //==========================================================================
    // FileDragAndDropTarget — Drag WAV/AIFF/FLAC/OGG/MP3 right onto any of the 8 pads!
    //==========================================================================
    bool isInterestedInFileDrag(const juce::StringArray& files) override {
        for (const auto& f : files) {
            auto ext = juce::File(f).getFileExtension().toLowerCase();
            if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3")
                return true;
        }
        return false;
    }

    void fileDragMove(const juce::StringArray&, int x, int y) override {
        int slot = findPadSlotAt(x, y);
        if (slot != dragHoverSlot) {
            dragHoverSlot = slot;
            repaint();
        }
    }

    void fileDragExit(const juce::StringArray&) override {
        if (dragHoverSlot != -1) {
            dragHoverSlot = -1;
            repaint();
        }
    }

    void filesDropped(const juce::StringArray& files, int x, int y) override {
        int slot = findPadSlotAt(x, y);
        dragHoverSlot = -1;
        int page = rack.getCurrentPage();
        int startPad = (slot >= 0) ? (page * DrumRackProcessor::kPadsPerPage + slot) : selectedPad;

        int loaded = 0;
        juce::String lastErr;
        for (int i = 0; i < files.size(); ++i) {
            int targetPad = startPad + loaded;
            if (targetPad >= DrumRackProcessor::kNumPads) break;
            juce::File f(files[i]);
            auto ext = f.getFileExtension().toLowerCase();
            if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3") {
                if (rack.loadSampleForPad(targetPad, f, lastErr)) {
                    if (loaded == 0) {
                        selectedPad = targetPad;
                        rack.triggerPadAudition(targetPad, 114);
                    }
                    ++loaded;
                }
            }
        }
        if (loaded > 0) {
            statusText = juce::String(loaded) + i18n::tr(" sample(s) loaded.", " sample yüklendi.");
            syncInspectorFromSelectedPad();
        } else if (lastErr.isNotEmpty()) {
            statusText = lastErr;
        }
        repaint();
    }

    //==========================================================================
    // Pad Mouse Interaction (Click = Select & Hit, Mini '+' = Load, Mini 'x' = Clear, Double-click = Load)
    //==========================================================================
    void mouseDown(const juce::MouseEvent& e) override {
        int slot = findPadSlotAt(e.x, e.y);
        if (slot < 0) return;

        int padIdx = rack.getCurrentPage() * DrumRackProcessor::kPadsPerPage + slot;
        selectedPad = padIdx;
        syncInspectorFromSelectedPad();

        auto padR = padRects[static_cast<size_t>(slot)];
        auto loadIconR  = getPadLoadButtonRect(padR);
        auto clearIconR = getPadClearButtonRect(padR);

        if (e.mods.isRightButtonDown()) {
            juce::PopupMenu menu;
            menu.addItem(1, i18n::tr("Load Sample (WAV / AIFF / FLAC / MP3)...", "Sample Yükle (WAV / AIFF / FLAC / MP3)..."));
            menu.addItem(2, i18n::tr("Test Hit Pad", "Pad'i Çal"));
            menu.addSeparator();
            menu.addItem(3, i18n::tr("Clear Pad Sample", "Pad Sample'ını Sil"), rack.getSampleForPad(padIdx) != nullptr);
            menu.showMenuAsync(juce::PopupMenu::Options(), [this, padIdx](int res) {
                if (res == 1) browseSampleForPad(padIdx);
                else if (res == 2) rack.triggerPadAudition(padIdx, 114);
                else if (res == 3) { rack.clearSampleForPad(padIdx); syncInspectorFromSelectedPad(); repaint(); }
            });
            repaint();
            return;
        }

        if (loadIconR.contains(e.x, e.y)) {
            browseSampleForPad(padIdx);
            return;
        }
        if (clearIconR.contains(e.x, e.y) && rack.getSampleForPad(padIdx) != nullptr) {
            rack.clearSampleForPad(padIdx);
            syncInspectorFromSelectedPad();
            repaint();
            return;
        }

        // Hit the pad immediately! (Velocity varies slightly by vertical click position like Ableton!)
        float yNorm = 1.0f - std::clamp(static_cast<float>(e.y - padR.getY()) / std::max(1.0f, static_cast<float>(padR.getHeight())), 0.0f, 1.0f);
        int vel = std::clamp(static_cast<int>(std::round(65.0f + yNorm * 62.0f)), 50, 127);
        rack.triggerPadAudition(padIdx, vel);
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        int slot = findPadSlotAt(e.x, e.y);
        if (slot < 0) return;
        int padIdx = rack.getCurrentPage() * DrumRackProcessor::kPadsPerPage + slot;
        browseSampleForPad(padIdx);
    }

    //==========================================================================
    // Paint Ableton-Style Drum Rack + 8 Pads + Selected Pad Simpler Strip
    //==========================================================================
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff181b21));

        // Top Header Bar (Ableton Device Header)
        auto hdr = juce::Rectangle<float>(10.0f, 8.0f, static_cast<float>(getWidth() - 20), 42.0f);
        g.setColour(juce::Colour(0xff21252e));
        g.fillRoundedRectangle(hdr, 6.0f);
        g.setColour(juce::Colour(0xff343a46));
        g.drawRoundedRectangle(hdr, 6.0f, 1.0f);

        // Ableton-style orange device power dot + Title
        g.setColour(theme::accentAmber);
        g.fillEllipse(20.0f, 23.0f, 11.0f, 11.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(15.0f, juce::Font::bold));
        g.drawText("DRUM RACK", 38, 12, 110, 20, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff94a3b8));
        g.setFont(juce::Font(9.5f, juce::Font::bold));
        g.drawText("8-PAD SAMPLER  |  TAB.IO", 38, 30, 150, 14, juce::Justification::centredLeft);

        // Master output stereo LED meter next to masterKnob
        auto mBar = juce::Rectangle<float>(static_cast<float>(masterKnob.getRight() + 6), 14.0f, 12.0f, 30.0f);
        g.setColour(juce::Colour(0xff101318));
        g.fillRoundedRectangle(mBar, 2.5f);
        float hL = mBar.getHeight() * std::clamp(std::sqrt(rack.getMasterPeakL()), 0.0f, 1.0f);
        float hR = mBar.getHeight() * std::clamp(std::sqrt(rack.getMasterPeakR()), 0.0f, 1.0f);
        g.setColour(theme::accentGreen);
        g.fillRect(mBar.getX() + 1.5f, mBar.getBottom() - hL, 3.8f, hL);
        g.setColour(theme::accentCyan);
        g.fillRect(mBar.getX() + 6.5f, mBar.getBottom() - hR, 3.8f, hR);

        // Page Navigation Bar background (aligned with right rack area)
        auto pageBar = juce::Rectangle<float>(static_cast<float>(rackLeftX), 56.0f, static_cast<float>(getWidth() - rackLeftX - 10), 32.0f);
        g.setColour(juce::Colour(0xff1c2028));
        g.fillRoundedRectangle(pageBar, 5.0f);

        // 8-Pad Ableton Grid (4 columns x 2 rows)
        const int page = rack.getCurrentPage();
        const auto& defs = DrumRackProcessor::getPadDefinitions();
        for (int slot = 0; slot < DrumRackProcessor::kPadsPerPage; ++slot) {
            int padIdx = page * DrumRackProcessor::kPadsPerPage + slot;
            drawDrumPad(g, padRects[static_cast<size_t>(slot)], padIdx, defs[static_cast<size_t>(padIdx)], slot == dragHoverSlot);
        }

        // Bottom Ableton Simpler-Style Selected Pad Inspector Strip
        auto insp = inspectorRect.toFloat();
        g.setColour(juce::Colour(0xff20242d));
        g.fillRoundedRectangle(insp, 7.0f);
        g.setColour(juce::Colour(0xff353c4a));
        g.drawRoundedRectangle(insp, 7.0f, 1.1f);

        const auto& selDef = defs[static_cast<size_t>(selectedPad)];
        const auto selCol = getDrumCategoryColour(selDef.category);
        auto selSample = rack.getSampleForPad(selectedPad);

        // Selected pad header pill inside inspector
        auto badgeR = juce::Rectangle<float>(insp.getX() + 12.0f, insp.getY() + 10.0f, 64.0f, 22.0f);
        g.setColour(selCol.withAlpha(0.24f));
        g.fillRoundedRectangle(badgeR, 4.0f);
        g.setColour(selCol);
        g.drawRoundedRectangle(badgeR, 4.0f, 1.0f);
        g.setFont(juce::Font(11.0f, juce::Font::bold));
        g.drawText("TAB " + juce::String(selDef.tabMidiNote), badgeR, juce::Justification::centred);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(13.0f, juce::Font::bold));
        juce::String pieceTitle = i18n::tr(selDef.nameEn, selDef.nameTr);
        g.drawText(pieceTitle + "  (" + midiNoteToName(selDef.tabMidiNote) + ")",
                   static_cast<int>(badgeR.getRight() + 8), static_cast<int>(insp.getY() + 10),
                   240, 22, juce::Justification::centredLeft, true);

        // Waveform display box (Ableton Simpler style!)
        auto wf = waveformRect.toFloat();
        g.setColour(juce::Colour(0xff12151a));
        g.fillRoundedRectangle(wf, 5.0f);
        g.setColour(juce::Colour(0xff2e3542));
        g.drawRoundedRectangle(wf, 5.0f, 1.0f);

        if (selSample && selSample->audio.getNumSamples() > 0) {
            float midY = wf.getCentreY();
            float halfH = wf.getHeight() * 0.42f;
            float wInner = wf.getWidth() - 12.0f;
            float xStart = wf.getX() + 6.0f;

            // Center zero line
            g.setColour(juce::Colour(0xff2a303c));
            g.drawHorizontalLine(static_cast<int>(midY), xStart, xStart + wInner);

            const int nBins = static_cast<int>(selSample->waveformPeaks.size());
            float barW = std::max(1.2f, wInner / static_cast<float>(nBins));
            float flash = rack.getPadState(selectedPad).hitFlash.load(std::memory_order_relaxed);
            auto waveCol = selCol.interpolatedWith(juce::Colours::white, flash * 0.45f);
            g.setColour(waveCol.withAlpha(0.88f));

            for (int b = 0; b < nBins; ++b) {
                float pk = selSample->waveformPeaks[static_cast<size_t>(b)];
                float h = std::max(1.5f, pk * halfH);
                float bx = xStart + (static_cast<float>(b) / static_cast<float>(nBins)) * wInner;
                g.fillRect(bx, midY - h, std::max(1.0f, barW - 0.5f), h * 2.0f);
            }

            // Overlay filename & length in ms
            int ms = static_cast<int>(std::round(static_cast<double>(selSample->audio.getNumSamples()) * 1000.0 / std::max(8000.0, selSample->sampleRate)));
            g.setColour(juce::Colours::white.withAlpha(0.86f));
            g.setFont(juce::Font(10.5f, juce::Font::bold));
            g.drawText(selSample->displayName, wf.reduced(7.0f, 4.0f), juce::Justification::topLeft, true);
            g.setColour(juce::Colour(0xff94a3b8));
            g.setFont(juce::Font(9.5f));
            g.drawText(juce::String(ms) + " ms  |  " + juce::String(static_cast<int>(selSample->sampleRate)) + " Hz",
                       wf.reduced(7.0f, 4.0f), juce::Justification::bottomRight, true);
        } else {
            g.setColour(juce::Colour(0xff64748b));
            g.setFont(juce::Font(11.5f));
            juce::String emptyMsg = i18n::tr("No sample loaded on TAB ", "Yüklü sample yok - TAB ")
                + juce::String(selDef.tabMidiNote) + "\n"
                + i18n::tr("Drop WAV / AIFF / FLAC / MP3 onto any pad or click 'Load Sample...'",
                           "Herhangi bir pad'e WAV / AIFF / FLAC / MP3 sürükleyin veya 'Sample Yükle...' deyin");
            g.drawText(emptyMsg, wf.reduced(10.0f), juce::Justification::centred);
        }

        // Bottom status hint line
        if (statusText.isNotEmpty()) {
            g.setColour(theme::accentCyan);
            g.setFont(juce::Font(10.0f));
            g.drawText(statusText, static_cast<int>(insp.getX() + 14), getHeight() - 18, getWidth() - rackLeftX - 28, 14, juce::Justification::centredLeft, true);
        }
    }

    void paintOverChildren(juce::Graphics& g) override {
        // Floating translucent sample badge when dragging a sample from the left browser onto a pad
        if (internalDragFile != juce::File()) {
            auto name = internalDragFile.getFileNameWithoutExtension();
            auto pill = juce::Rectangle<float>(static_cast<float>(internalDragPos.x - 75),
                                               static_cast<float>(internalDragPos.y - 14),
                                               150.0f, 26.0f);
            g.setColour(theme::accentCyan.withAlpha(0.88f));
            g.fillRoundedRectangle(pill, 5.0f);
            g.setColour(juce::Colours::white);
            g.drawRoundedRectangle(pill, 5.0f, 1.2f);
            g.setColour(juce::Colour(0xff0b1120));
            g.setFont(juce::Font(11.0f, juce::Font::bold));
            g.drawText(name, pill.reduced(6.0f, 0.0f), juce::Justification::centred, true);
        }
    }

    void resized() override {
        // Header controls
        browserToggleBtn.setBounds(200, 16, 80, 26);
        masterKnob.setBounds(getWidth() - 62, 12, 34, 34);
        clearKitBtn.setBounds(getWidth() - 134, 16, 64, 26);
        saveKitBtn.setBounds(getWidth() - 216, 16, 76, 26);
        loadKitBtn.setBounds(getWidth() - 298, 16, 76, 26);

        // Left Sample Browser Sidebar
        const int browserW = 276;
        if (showBrowser) {
            browserPanel.setBounds(10, 56, browserW, getHeight() - 66);
            rackLeftX = 10 + browserW + 10;
        } else {
            rackLeftX = 10;
        }
        int rackW = getWidth() - rackLeftX - 10;

        // Page selector bar (y = 56..88)
        int py = 60, ph = 24;
        prevPageBtn.setBounds(rackLeftX + 6, py, 28, ph);
        nextPageBtn.setBounds(rackLeftX + rackW - 34, py, 28, ph);
        int availW = rackW - 76;
        int tabGap = 6;
        int tabW = (availW - tabGap * (DrumRackProcessor::kNumPages - 1)) / DrumRackProcessor::kNumPages;
        for (int p = 0; p < DrumRackProcessor::kNumPages; ++p)
            pageBtns[static_cast<size_t>(p)].setBounds(rackLeftX + 40 + p * (tabW + tabGap), py, tabW, ph);

        // 4 x 2 Ableton Pad Grid (y = 96 .. 382)
        int gridX = rackLeftX, gridY = 96, gridW = rackW, gridH = 286;
        int padGapX = 10, padGapY = 10;
        int padW = (gridW - padGapX * 3) / 4;
        int padH = (gridH - padGapY) / 2;
        for (int row = 0; row < 2; ++row) {
            for (int col = 0; col < 4; ++col) {
                int slot = row * 4 + col;
                padRects[static_cast<size_t>(slot)] = {
                    gridX + col * (padW + padGapX),
                    gridY + row * (padH + padGapY),
                    padW, padH
                };
            }
        }

        // Bottom Selected Pad Inspector Strip (y = 392 .. getHeight() - 22)
        inspectorRect = { rackLeftX, 392, rackW, getHeight() - 414 };
        auto inner = inspectorRect.reduced(12, 10);
        inner.removeFromTop(26);

        // Left button column (Load / Hit / Clear / M / S / Choke)
        auto leftCol = inner.removeFromLeft(178);
        auto r1 = leftCol.removeFromTop(26);
        padLoadBtn.setBounds(r1);
        leftCol.removeFromTop(6);
        auto r2 = leftCol.removeFromTop(24);
        padTestBtn.setBounds(r2.removeFromLeft(50)); r2.removeFromLeft(4);
        padClearBtn.setBounds(r2.removeFromLeft(44)); r2.removeFromLeft(6);
        padMuteBtn.setBounds(r2.removeFromLeft(34)); r2.removeFromLeft(4);
        padSoloBtn.setBounds(r2);
        leftCol.removeFromTop(6);
        chokeCombo.setBounds(leftCol.removeFromTop(24));

        inner.removeFromLeft(12);

        // Right 5 rotary knobs (VOL, PAN, PITCH, DECAY, VEL)
        auto knobArea = inner.removeFromRight(320);
        int kW = knobArea.getWidth() / 5;
        auto placeKnob = [&](int idx, juce::Label& topL, juce::Slider& k, juce::Label& valL) {
            auto cell = knobArea.withX(knobArea.getX() + idx * kW).withWidth(kW);
            topL.setBounds(cell.removeFromTop(14));
            valL.setBounds(cell.removeFromBottom(14));
            int sz = std::min(cell.getWidth() - 4, std::min(cell.getHeight() - 2, 54));
            k.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };
        placeKnob(0, volLbl,   volKnob,   volVal);
        placeKnob(1, panLbl,   panKnob,   panVal);
        placeKnob(2, pitchLbl, pitchKnob, pitchVal);
        placeKnob(3, decayLbl, decayKnob, decayVal);
        placeKnob(4, velLbl,   velKnob,   velVal);

        inner.removeFromRight(12);
        waveformRect = inner;
    }

private:
    static juce::Rectangle<int> getPadLoadButtonRect(juce::Rectangle<int> padR) {
        return { padR.getRight() - 44, padR.getBottom() - 22, 20, 18 };
    }
    static juce::Rectangle<int> getPadClearButtonRect(juce::Rectangle<int> padR) {
        return { padR.getRight() - 22, padR.getBottom() - 22, 18, 18 };
    }

    int findPadSlotAt(int x, int y) const {
        for (int s = 0; s < DrumRackProcessor::kPadsPerPage; ++s) {
            if (padRects[static_cast<size_t>(s)].contains(x, y))
                return s;
        }
        return -1;
    }

    void drawDrumPad(juce::Graphics& g, juce::Rectangle<int> r, int padIdx,
                     const DrumRackProcessor::PadDefinition& def, bool isDropHover) {
        auto rf = r.toFloat();
        auto catCol = getDrumCategoryColour(def.category);
        auto sample = rack.getSampleForPad(padIdx);
        const auto& ps = rack.getPadState(padIdx);
        bool hasSample = (sample != nullptr && sample->audio.getNumSamples() > 0);
        bool isSelected = (padIdx == selectedPad);
        bool isMuted = ps.muted.load(std::memory_order_relaxed);
        bool isSolo  = ps.soloed.load(std::memory_order_relaxed);
        float flash  = ps.hitFlash.load(std::memory_order_relaxed);

        // Ableton pad tile base
        juce::Colour baseBg = hasSample ? juce::Colour(0xff282e3a) : juce::Colour(0xff1e222a);
        if (flash > 0.01f)
            baseBg = baseBg.interpolatedWith(catCol, flash * 0.55f);
        if (isDropHover)
            baseBg = baseBg.interpolatedWith(theme::accentCyan, 0.25f);

        g.setColour(baseBg);
        g.fillRoundedRectangle(rf, 7.0f);

        // Top category accent bar
        g.setColour(catCol.withAlpha(hasSample ? 0.92f : 0.42f));
        g.fillRoundedRectangle(rf.getX() + 1.0f, rf.getY() + 1.0f, rf.getWidth() - 2.0f, 4.0f, 2.0f);

        // Border (bright selected highlight or drop hover ring)
        if (isDropHover) {
            g.setColour(theme::accentCyan);
            g.drawRoundedRectangle(rf.reduced(0.8f), 7.0f, 2.2f);
        } else if (isSelected) {
            g.setColour(theme::accentAmber);
            g.drawRoundedRectangle(rf.reduced(0.8f), 7.0f, 2.0f);
        } else {
            g.setColour(juce::Colour(hasSample ? 0xff475569 : 0xff2e3440));
            g.drawRoundedRectangle(rf.reduced(0.5f), 7.0f, 1.0f);
        }

        // Prominent TAB Number Pill (e.g. "TAB 36") — clearly maps pad to Drum TAB!
        auto tabPill = juce::Rectangle<float>(rf.getX() + 8.0f, rf.getY() + 10.0f, 54.0f, 20.0f);
        g.setColour(catCol.withAlpha(0.24f));
        g.fillRoundedRectangle(tabPill, 4.0f);
        g.setColour(catCol.brighter(0.25f));
        g.setFont(juce::Font(11.0f, juce::Font::bold));
        g.drawText("TAB " + juce::String(def.tabMidiNote), tabPill, juce::Justification::centred);

        // MIDI note name & Mute/Solo/Trigger LED at top-right
        g.setColour(juce::Colour(0xff94a3b8));
        g.setFont(juce::Font(10.0f, juce::Font::bold));
        g.drawText(midiNoteToName(def.tabMidiNote), r.getRight() - 56, r.getY() + 10, 32, 20, juce::Justification::centredRight);

        // Trigger LED dot
        auto ledCol = (flash > 0.05f) ? catCol.brighter(0.4f) : (hasSample ? theme::accentGreen.withAlpha(0.65f) : juce::Colour(0xff333945));
        g.setColour(ledCol);
        g.fillEllipse(rf.getRight() - 18.0f, rf.getY() + 15.0f, 9.0f, 9.0f);

        if (isMuted || isSolo) {
            g.setColour(isMuted ? theme::accentRed : theme::accentAmber);
            g.setFont(juce::Font(9.5f, juce::Font::bold));
            g.drawText(isMuted ? "MUTE" : "SOLO", r.getX() + 66, r.getY() + 10, 42, 20, juce::Justification::centredLeft);
        }

        // Drum Piece Name
        g.setColour(isMuted ? juce::Colour(0xff64748b) : juce::Colours::white);
        g.setFont(juce::Font(13.5f, juce::Font::bold));
        g.drawText(def.shortName, r.getX() + 8, r.getY() + 34, r.getWidth() - 16, 18, juce::Justification::centredLeft, true);

        // Loaded sample filename OR drop prompt
        if (hasSample) {
            g.setColour(juce::Colour(0xffa7f3d0));
            g.setFont(juce::Font(10.5f));
            g.drawText(sample->displayName, r.getX() + 8, r.getY() + 53, r.getWidth() - 16, 15, juce::Justification::centredLeft, true);

            // Mini inline Ableton waveform strip
            auto miniW = juce::Rectangle<float>(rf.getX() + 8.0f, rf.getY() + 72.0f, rf.getWidth() - 58.0f, rf.getHeight() - 80.0f);
            g.setColour(juce::Colour(0xff13161c));
            g.fillRoundedRectangle(miniW, 3.0f);
            float my = miniW.getCentreY();
            float mh = miniW.getHeight() * 0.42f;
            g.setColour(catCol.withAlpha(0.80f));
            const int step = 4;
            const int n = static_cast<int>(sample->waveformPeaks.size());
            for (int b = 0; b < n; b += step) {
                float pk = sample->waveformPeaks[static_cast<size_t>(b)];
                float h = std::max(1.0f, pk * mh);
                float bx = miniW.getX() + 2.0f + (static_cast<float>(b) / static_cast<float>(n)) * (miniW.getWidth() - 4.0f);
                g.fillRect(bx, my - h, 2.0f, h * 2.0f);
            }
        } else {
            g.setColour(juce::Colour(0xff64748b));
            g.setFont(juce::Font(10.2f));
            g.drawText(i18n::tr("Drop WAV / MP3 or click +", "WAV / MP3 sürükle veya +"),
                       r.getX() + 8, r.getY() + 56, r.getWidth() - 16, 28, juce::Justification::centredLeft, true);
        }

        // Compact '+' (load) and 'x' (clear) corner mini buttons on pad
        auto lb = getPadLoadButtonRect(r).toFloat();
        g.setColour(juce::Colour(0xff334155));
        g.fillRoundedRectangle(lb, 3.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(12.0f, juce::Font::bold));
        g.drawText("+", lb, juce::Justification::centred);

        if (hasSample) {
            auto cb = getPadClearButtonRect(r).toFloat();
            g.setColour(juce::Colour(0xff52252b));
            g.fillRoundedRectangle(cb, 3.0f);
            g.setColour(juce::Colour(0xfffca5a5));
            g.setFont(juce::Font(10.5f, juce::Font::bold));
            g.drawText("x", cb, juce::Justification::centred);
        }
    }

    void setActivePage(int pageIdx) {
        int p = std::clamp(pageIdx, 0, DrumRackProcessor::kNumPages - 1);
        rack.setCurrentPage(p);
        for (int i = 0; i < DrumRackProcessor::kNumPages; ++i)
            pageBtns[static_cast<size_t>(i)].setToggleState(i == p, juce::dontSendNotification);

        // Keep selectedPad on the visible page
        if (selectedPad / DrumRackProcessor::kPadsPerPage != p) {
            selectedPad = p * DrumRackProcessor::kPadsPerPage;
            syncInspectorFromSelectedPad();
        }
        repaint();
    }

    void syncInspectorFromSelectedPad() {
        const auto& ps = rack.getPadState(selectedPad);
        volKnob.setValue(ps.volumeDb.load(std::memory_order_relaxed), juce::dontSendNotification);
        panKnob.setValue(ps.pan.load(std::memory_order_relaxed), juce::dontSendNotification);
        pitchKnob.setValue(ps.pitchSemi.load(std::memory_order_relaxed), juce::dontSendNotification);
        decayKnob.setValue(ps.decay.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
        velKnob.setValue(ps.velSens.load(std::memory_order_relaxed) * 100.0, juce::dontSendNotification);
        padMuteBtn.setToggleState(ps.muted.load(std::memory_order_relaxed), juce::dontSendNotification);
        padSoloBtn.setToggleState(ps.soloed.load(std::memory_order_relaxed), juce::dontSendNotification);
        chokeCombo.setSelectedId(ps.chokeGroup.load(std::memory_order_relaxed) + 1, juce::dontSendNotification);
        masterKnob.setValue(rack.getMasterGainDb(), juce::dontSendNotification);

        bool hasS = (rack.getSampleForPad(selectedPad) != nullptr);
        padClearBtn.setEnabled(hasS);
        updateKnobValueLabels();
    }

    void updateKnobValueLabels() {
        double vDb = volKnob.getValue();
        volVal.setText((vDb >= 0.05 ? "+" : "") + juce::String(vDb, 1) + "dB", juce::dontSendNotification);
        double pan = panKnob.getValue();
        if (std::abs(pan) < 0.03) panVal.setText("C", juce::dontSendNotification);
        else panVal.setText((pan < 0 ? "L" : "R") + juce::String(static_cast<int>(std::round(std::abs(pan) * 100.0))), juce::dontSendNotification);
        double st = pitchKnob.getValue();
        pitchVal.setText((st >= 0.05 ? "+" : "") + juce::String(st, 1) + "st", juce::dontSendNotification);
        decayVal.setText(juce::String(static_cast<int>(std::round(decayKnob.getValue()))) + "%", juce::dontSendNotification);
        velVal.setText(juce::String(static_cast<int>(std::round(velKnob.getValue()))) + "%", juce::dontSendNotification);
    }

    void browseSampleForPad(int padIdx) {
        const auto& def = DrumRackProcessor::getPadDefinitions()[static_cast<size_t>(std::clamp(padIdx, 0, DrumRackProcessor::kNumPads - 1))];
        fileChooser = std::make_unique<juce::FileChooser>(
            i18n::tr("Load Sample for TAB ", "Sample Yükle - TAB ") + juce::String(def.tabMidiNote) + " (" + def.shortName + ")",
            lastSampleDir,
            "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, padIdx](const juce::FileChooser& fc) {
                auto f = fc.getResult();
                if (!f.existsAsFile()) return;
                lastSampleDir = f.getParentDirectory();
                juce::String err;
                if (rack.loadSampleForPad(padIdx, f, err)) {
                    selectedPad = padIdx;
                    statusText = i18n::tr("Loaded: ", "Yüklendi: ") + f.getFileName();
                    syncInspectorFromSelectedPad();
                    rack.triggerPadAudition(padIdx, 114);
                } else {
                    statusText = err;
                }
                repaint();
            });
    }

    void browseSaveKit() {
        fileChooser = std::make_unique<juce::FileChooser>(
            i18n::tr("Save Drum Rack Kit (.tkit)", "Drum Rack Kitini Kaydet (.tkit)"),
            lastSampleDir, "*.tkit");
        fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc) {
                auto f = fc.getResult();
                if (f == juce::File()) return;
                if (!f.hasFileExtension(".tkit"))
                    f = f.withFileExtension(".tkit");
                if (auto xml = rack.createKitXml()) {
                    if (xml->writeTo(f))
                        statusText = i18n::tr("Kit saved: ", "Kit kaydedildi: ") + f.getFileName();
                    else
                        statusText = i18n::tr("Failed to save kit file.", "Kit dosyası kaydedilemedi.");
                }
                repaint();
            });
    }

    void browseLoadKit() {
        fileChooser = std::make_unique<juce::FileChooser>(
            i18n::tr("Load Drum Rack Kit (.tkit)", "Drum Rack Kiti Yükle (.tkit)"),
            lastSampleDir, "*.tkit");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc) {
                auto f = fc.getResult();
                if (!f.existsAsFile()) return;
                if (auto xml = juce::XmlDocument::parse(f)) {
                    rack.loadKitFromXml(*xml);
                    setActivePage(rack.getCurrentPage());
                    syncInspectorFromSelectedPad();
                    statusText = i18n::tr("Kit loaded: ", "Kit yüklendi: ") + f.getFileName();
                } else {
                    statusText = i18n::tr("Invalid kit file.", "Geçersiz kit dosyası.");
                }
                repaint();
            });
    }

    void timerCallback() override {
        uint32_t rev = rack.getUiSyncRevision();
        if (rev != lastRevision) {
            lastRevision = rev;
            syncInspectorFromSelectedPad();
            repaint();
            return;
        }
        // Repaint smoothly whenever any pad flashes or master meter moves
        bool needsRepaint = (rack.getMasterPeakL() > 0.005f || rack.getMasterPeakR() > 0.005f);
        if (!needsRepaint) {
            int base = rack.getCurrentPage() * DrumRackProcessor::kPadsPerPage;
            for (int i = 0; i < DrumRackProcessor::kPadsPerPage; ++i) {
                if (rack.getPadState(base + i).hitFlash.load(std::memory_order_relaxed) > 0.005f) {
                    needsRepaint = true;
                    break;
                }
            }
        }
        if (needsRepaint || hadActivityLastTick)
            repaint();
        hadActivityLastTick = needsRepaint;
    }

    DrumRackProcessor& rack;
    SampleBrowserPanel browserPanel;
    AbletonKnobLookAndFeel knobLaf;
    uint32_t lastRevision = 0;
    int selectedPad = 0;
    int dragHoverSlot = -1;
    int rackLeftX = 296;
    bool showBrowser = true;
    bool hadActivityLastTick = false;
    juce::File internalDragFile;
    juce::Point<int> internalDragPos;
    juce::String statusText;
    juce::File lastSampleDir { juce::File::getSpecialLocation(juce::File::userMusicDirectory) };
    std::unique_ptr<juce::FileChooser> fileChooser;

    juce::TextButton browserToggleBtn;
    std::array<juce::TextButton, DrumRackProcessor::kNumPages> pageBtns;
    juce::TextButton prevPageBtn, nextPageBtn;
    juce::TextButton loadKitBtn, saveKitBtn, clearKitBtn;
    juce::Slider masterKnob;

    juce::TextButton padLoadBtn, padTestBtn, padClearBtn, padMuteBtn, padSoloBtn;
    juce::ComboBox chokeCombo;
    juce::Slider volKnob, panKnob, pitchKnob, decayKnob, velKnob;
    juce::Label  volLbl,  panLbl,  pitchLbl,  decayLbl,  velLbl;
    juce::Label  volVal,  panVal,  pitchVal,  decayVal,  velVal;

    std::array<juce::Rectangle<int>, DrumRackProcessor::kPadsPerPage> padRects;
    juce::Rectangle<int> inspectorRect, waveformRect;
};

} // namespace

juce::AudioProcessorEditor* DrumRackProcessor::createEditor() {
    return new DrumRackEditor(*this);
}

} // namespace notate
