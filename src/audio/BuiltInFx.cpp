#include "BuiltInFx.h"
#include "DrumRack.h"
#include "../ui/Theme.h"
#include "../ui/Localization.h"
#include <cmath>
#include <algorithm>

namespace notate {

//==============================================================================
// BuiltInFxRegistry
//==============================================================================
juce::Array<juce::PluginDescription> BuiltInFxRegistry::getDescriptions() {
    juce::Array<juce::PluginDescription> list;
    {
        juce::PluginDescription d;
        d.name              = "Warmolate";
        d.descriptiveName   = "One-Knob Analog Guitar Tone Warmer (Tube Bloom, Silk Roll-Off & Body)";
        d.pluginFormatName  = kFormatName;
        d.category          = "Tone / Warmth / FX";
        d.manufacturerName  = kManufacturerName;
        d.version           = "1.0.0";
        d.fileOrIdentifier  = kWarmolateId;
        d.uniqueId          = 0x57524D4C; // 'WRML'
        d.deprecatedUid     = d.uniqueId;
        d.isInstrument      = false;
        d.numInputChannels  = 2;
        d.numOutputChannels = 2;
        list.add(d);
    }
    return list;
}

juce::Array<juce::PluginDescription> BuiltInFxRegistry::getInstrumentDescriptions() {
    juce::Array<juce::PluginDescription> list;
    {
        juce::PluginDescription d;
        d.name              = "tab.io Drum Rack (8-Pad Sampler)";
        d.descriptiveName   = "Ableton-Style Paginated 8-Pad Sample Drum Rack mapped directly to Drum TAB numbers";
        d.pluginFormatName  = kFormatName;
        d.category          = "Drums / Sampler / Instrument";
        d.manufacturerName  = kManufacturerName;
        d.version           = "1.0.0";
        d.fileOrIdentifier  = kDrumRackId;
        d.uniqueId          = 0x44524D52; // 'DRMR'
        d.deprecatedUid     = d.uniqueId;
        d.isInstrument      = true;
        d.numInputChannels  = 0;
        d.numOutputChannels = 2;
        list.add(d);
    }
    return list;
}

juce::Array<juce::PluginDescription> BuiltInFxRegistry::getAllDescriptions() {
    juce::Array<juce::PluginDescription> list = getInstrumentDescriptions();
    for (const auto& fx : getDescriptions())
        list.add(fx);
    return list;
}

bool BuiltInFxRegistry::isBuiltInIdentifier(const juce::String& fileOrIdentifier) {
    return fileOrIdentifier.startsWithIgnoreCase("builtin:")
        || fileOrIdentifier.startsWithIgnoreCase("Built-in-");
}

bool BuiltInFxRegistry::isBuiltInDescription(const juce::PluginDescription& desc) {
    return desc.pluginFormatName.equalsIgnoreCase(kFormatName)
        || isBuiltInIdentifier(desc.fileOrIdentifier);
}

bool BuiltInFxRegistry::isBuiltInName(const juce::String& pluginName) {
    for (const auto& d : getAllDescriptions()) {
        if (d.name.equalsIgnoreCase(pluginName))
            return true;
    }
    return false;
}

std::unique_ptr<juce::AudioPluginInstance> BuiltInFxRegistry::createInstance(const juce::String& fileOrIdentifier,
                                                                             double sampleRate,
                                                                             int blockSize) {
    if (fileOrIdentifier.equalsIgnoreCase(kWarmolateId)
        || fileOrIdentifier.containsIgnoreCase("warmolate")) {
        auto proc = std::make_unique<WarmolateProcessor>();
        proc->setPlayConfigDetails(2, 2, std::max(8000.0, sampleRate), std::max(32, blockSize));
        proc->prepareToPlay(std::max(8000.0, sampleRate), std::max(32, blockSize));
        return proc;
    }
    if (fileOrIdentifier.equalsIgnoreCase(kDrumRackId)
        || fileOrIdentifier.containsIgnoreCase("drum_rack")
        || fileOrIdentifier.containsIgnoreCase("Drum Rack")) {
        auto proc = std::make_unique<DrumRackProcessor>();
        proc->setPlayConfigDetails(0, 2, std::max(8000.0, sampleRate), std::max(32, blockSize));
        proc->prepareToPlay(std::max(8000.0, sampleRate), std::max(32, blockSize));
        return proc;
    }
    return nullptr;
}

//==============================================================================
// WarmolateProcessor — One-Knob Analog Guitar Tone Warmer DSP
//==============================================================================
WarmolateProcessor::WarmolateProcessor()
    : juce::AudioPluginInstance(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

void WarmolateProcessor::fillInPluginDescription(juce::PluginDescription& desc) const {
    auto all = BuiltInFxRegistry::getDescriptions();
    if (!all.isEmpty())
        desc = all[0];
}

void WarmolateProcessor::prepareToPlay(double sampleRate, int) {
    currentSampleRate = std::max(8000.0, sampleRate);
    smoothedWarmth = warmth.load(std::memory_order_relaxed);
    lastCoeffWarmth = -1.0f;

    for (size_t ch = 0; ch < 2; ++ch) {
        fastEnv[ch] = slowEnv[ch] = optoEnv[ch] = 0.0f;
        dcX[ch] = dcY[ch] = 0.0f;
        hpfSub[ch].reset();
        bodyWarmthBell[ch].reset();
        fizzNotch[ch].reset();
        silkHighShelf[ch].reset();
        tapeRollOff[ch].reset();
    }
    updateToneCoefficients(smoothedWarmth);
}

void WarmolateProcessor::releaseResources() {}

void WarmolateProcessor::updateToneCoefficients(float w) {
    double sr = std::max(8000.0, currentSampleRate);
    double nyq = sr * 0.45;
    double k = std::pow(std::clamp(static_cast<double>(w), 0.0, 1.0), 0.88);

    // 1) Gentle sub-cleanup HPF (52 Hz) keeps thickened low-mids tight & woody, never muddy
    auto cHpf = juce::IIRCoefficients::makeHighPass(sr, std::min(52.0, nyq), 0.707);

    // 2) Musical Pultec/Neve-style low-mid body warmth around 215 Hz (0 dB -> +4.4 dB)
    float bodyDb = static_cast<float>(k * 4.4);
    auto cBody = juce::IIRCoefficients::makePeakFilter(sr, std::min(215.0, nyq), 0.68,
                                                       juce::Decibels::decibelsToGain(bodyDb));

    // 3) Subtle digital-fizz tamer around 3.55 kHz (0 dB -> -2.8 dB)
    float fizzDb = static_cast<float>(-k * 2.8);
    auto cFizz = juce::IIRCoefficients::makePeakFilter(sr, std::min(3550.0, nyq), 1.25,
                                                       juce::Decibels::decibelsToGain(fizzDb));

    // 4) Silky analog high-shelf softening above 2.6 kHz (0 dB -> -5.2 dB)
    float shelfDb = static_cast<float>(-k * 5.2);
    auto cShelf = juce::IIRCoefficients::makeHighShelf(sr, std::min(2600.0, nyq), 0.66,
                                                       juce::Decibels::decibelsToGain(shelfDb));

    // 5) Smooth analog tape-head high-end roll-off (18 kHz @ 0% -> 3.8 kHz @ 100%)
    double lpHz = 18000.0 * std::pow(3800.0 / 18000.0, k);
    auto cLp = juce::IIRCoefficients::makeLowPass(sr, std::min(lpHz, nyq), 0.707);

    for (size_t ch = 0; ch < 2; ++ch) {
        hpfSub[ch].setCoefficients(cHpf);
        bodyWarmthBell[ch].setCoefficients(cBody);
        fizzNotch[ch].setCoefficients(cFizz);
        silkHighShelf[ch].setCoefficients(cShelf);
        tapeRollOff[ch].setCoefficients(cLp);
    }
    lastCoeffWarmth = w;
}

void WarmolateProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    const float targetW = warmth.load(std::memory_order_relaxed);
    // Smooth block-level step for filter coefficients so sweeping knob live has zero clicks
    smoothedWarmth += (targetW - smoothedWarmth) * std::clamp(static_cast<float>(numSamples) / static_cast<float>(std::max(1.0, 0.020 * currentSampleRate)), 0.05f, 1.0f);
    if (filterDirty.exchange(false, std::memory_order_acquire) || std::abs(smoothedWarmth - lastCoeffWarmth) > 0.002f)
        updateToneCoefficients(smoothedWarmth);

    const float w = smoothedWarmth;
    const float k = std::pow(std::clamp(w, 0.0f, 1.0f), 0.88f);

    // Optical pick-transient smoother & glue constants
    const float fastAtk = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.0018 * currentSampleRate)));
    const float fastRel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.022 * currentSampleRate)));
    const float slowAtk = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.020 * currentSampleRate)));
    const float slowRel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.085 * currentSampleRate)));
    const float optoAtk = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.010 * currentSampleRate)));
    const float optoRel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.145 * currentSampleRate)));

    // Analog transformer / class-A tube drive (clean harmonic bloom, never harsh clipping)
    const float drive = 1.0f + k * 1.15f;
    const float driveNorm = 1.0f / std::tanh(drive);
    // Loudness auto-compensation so perceived output level stays balanced from 0% to 100%
    const float autoMakeup = juce::Decibels::decibelsToGain(k * 0.85f);

    double rmsAcc = 0.0;
    const int activeCh = std::min(2, numChannels);

    for (int ch = 0; ch < activeCh; ++ch) {
        float* ptr = buffer.getWritePointer(ch);
        const size_t c = static_cast<size_t>(ch);

        if (w <= 0.001f) {
            for (int s = 0; s < numSamples; ++s)
                rmsAcc += static_cast<double>(ptr[s] * ptr[s]);
            continue;
        }

        // Preserve dry copy implicitly via smooth in-place processing + warm stage
        hpfSub[c].processSamples(ptr, numSamples);

        float fEnv = fastEnv[c];
        float sEnv = slowEnv[c];
        float oEnv = optoEnv[c];
        float dcx  = dcX[c];
        float dcy  = dcY[c];

        for (int s = 0; s < numSamples; ++s) {
            float dry = ptr[s];
            float x = dry;
            float ax = std::abs(x);

            // 1) Round off spiky digital pick clicks softly as Warmolate increases
            fEnv = (ax > fEnv) ? (fastAtk * fEnv + (1.0f - fastAtk) * ax) : (fastRel * fEnv + (1.0f - fastRel) * ax);
            sEnv = (ax > sEnv) ? (slowAtk * sEnv + (1.0f - slowAtk) * ax) : (slowRel * sEnv + (1.0f - slowRel) * ax);
            float spike = std::max(0.0f, fEnv - sEnv);
            x *= 1.0f / (1.0f + spike * k * 2.6f);

            // 2) Subtle optical studio glue (enriches sustain & body)
            oEnv = (ax > oEnv) ? (optoAtk * oEnv + (1.0f - optoAtk) * ax) : (optoRel * oEnv + (1.0f - optoRel) * ax);
            if (oEnv > 0.24f) {
                float over = oEnv / 0.24f;
                float ratio = 1.0f + k * 1.15f;
                x *= std::pow(over, (1.0f / ratio) - 1.0f);
            }

            // 3) Asymmetric Class-A triode / analog transformer even-harmonic warmth (2nd-order bloom!)
            float sat = std::tanh(x * drive + 0.068f * k * (x * x)) * driveNorm;
            float y = dry * (1.0f - k * 0.78f) + sat * (k * 0.78f);

            // Clean DC blocker for asymmetric even harmonics
            float clean = y - dcx + 0.9965f * dcy;
            dcx = y;
            dcy = clean;
            ptr[s] = clean;
        }
        fastEnv[c] = fEnv;
        slowEnv[c] = sEnv;
        optoEnv[c] = oEnv;
        dcX[c] = dcx;
        dcY[c] = dcy;

        // 4) Analog Tone Shaping: Low-Mid Body + Anti-Fizz Dip + Silky Shelf + Tape Roll-Off
        bodyWarmthBell[c].processSamples(ptr, numSamples);
        fizzNotch[c].processSamples(ptr, numSamples);
        silkHighShelf[c].processSamples(ptr, numSamples);
        tapeRollOff[c].processSamples(ptr, numSamples);

        // 5) Auto-gain compensation + gentle analog safety ceiling
        for (int s = 0; s < numSamples; ++s) {
            float out = std::tanh(ptr[s] * autoMakeup * 0.94f) * 1.06f;
            ptr[s] = out;
            rmsAcc += static_cast<double>(out * out);
        }
    }

    float rms = static_cast<float>(std::sqrt(rmsAcc / static_cast<double>(numSamples * activeCh)));
    float prev = meterLevel.load(std::memory_order_relaxed);
    meterLevel.store(rms > prev ? (prev * 0.45f + rms * 0.55f) : (prev * 0.84f + rms * 0.16f),
                     std::memory_order_relaxed);
}

void WarmolateProcessor::getStateInformation(juce::MemoryBlock& destData) {
    juce::XmlElement xml("Warmolate");
    xml.setAttribute("version", 1);
    xml.setAttribute("warmth", static_cast<double>(getWarmth()));
    copyXmlToBinary(xml, destData);
}

void WarmolateProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml || !xml->hasTagName("Warmolate"))
        return;
    setWarmth(static_cast<float>(xml->getDoubleAttribute("warmth", 0.45)));
    uiSyncRevision.fetch_add(1, std::memory_order_release);
}

//==============================================================================
// Warmolate Boutique One-Knob Hardware Pedal / Studio Module UI
//==============================================================================
namespace {

class WarmolateKnobLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider&) override {
        auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                             static_cast<float>(width), static_cast<float>(height)).reduced(6.0f);
        float cx = bounds.getCentreX();
        float cy = bounds.getCentreY();
        float outerR = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        // Warm glowing molten-amber aura behind knob (intensifies as knob increases)
        if (sliderPosProportional > 0.01f) {
            float glowR = outerR * (0.98f + sliderPosProportional * 0.10f);
            juce::ColourGradient glow(juce::Colour(0xfff59e0b).withAlpha(0.22f * sliderPosProportional), cx, cy,
                                      juce::Colour(0x00f59e0b), cx + glowR, cy + glowR, true);
            g.setGradientFill(glow);
            g.fillEllipse(cx - glowR, cy - glowR, glowR * 2.0f, glowR * 2.0f);
        }

        // Precision engraved dial ticks (21 ticks around outer perimeter)
        for (int i = 0; i <= 20; ++i) {
            float frac = static_cast<float>(i) / 20.0f;
            float a = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
            bool active = frac <= sliderPosProportional + 0.005f;
            bool major = (i % 5 == 0);
            float r1 = outerR - (major ? 8.5f : 5.5f);
            float r2 = outerR - 1.0f;
            g.setColour(active ? juce::Colour(major ? 0xfffde68a : 0xfff59e0b)
                               : juce::Colour(major ? 0xff6e5b4b : 0xff453930));
            g.drawLine(cx + std::cos(a) * r1, cy + std::sin(a) * r1,
                       cx + std::cos(a) * r2, cy + std::sin(a) * r2, major ? 1.8f : 1.1f);
        }

        // Track arc + glowing amber progress arc
        float arcR = outerR - 14.5f;
        juce::Path bgArc;
        bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colour(0xff261e19));
        g.strokePath(bgArc, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (sliderPosProportional > 0.003f) {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);
            juce::ColourGradient arcGrad(juce::Colour(0xffd97706), cx - arcR, cy + arcR,
                                         juce::Colour(0xfffde68a), cx + arcR, cy - arcR, false);
            g.setGradientFill(arcGrad);
            g.strokePath(valArc, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Deep drop shadow under machined bronze/espresso knob
        float knobR = arcR - 8.5f;
        g.setColour(juce::Colours::black.withAlpha(0.60f));
        g.fillEllipse(cx - knobR + 2.0f, cy - knobR + 5.0f, knobR * 2.0f, knobR * 2.0f);

        // Outer machined brass chamfer ring
        juce::ColourGradient rimGrad(juce::Colour(0xffe7c587), cx - knobR * 0.6f, cy - knobR * 0.7f,
                                     juce::Colour(0xff5e4324), cx + knobR * 0.7f, cy + knobR * 0.7f, false);
        g.setGradientFill(rimGrad);
        g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

        // Dark chocolate-espresso knurled anodized aluminum body
        float bodyR = knobR - 3.2f;
        juce::ColourGradient bodyGrad(juce::Colour(0xff382c24), cx - bodyR * 0.3f, cy - bodyR * 0.6f,
                                      juce::Colour(0xff140f0c), cx + bodyR * 0.4f, cy + bodyR * 0.8f, false);
        g.setGradientFill(bodyGrad);
        g.fillEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);

        // Subtle radial brushed ring sheen
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.drawEllipse(cx - bodyR * 0.78f, cy - bodyR * 0.78f, bodyR * 1.56f, bodyR * 1.56f, 1.0f);

        // Illuminated machined pointer indicator
        juce::Path ptr;
        ptr.addRoundedRectangle(-2.2f, -bodyR + 4.5f, 4.4f, bodyR * 0.44f, 2.0f);
        ptr.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
        g.setColour(juce::Colour(0xfffef3c7));
        g.fillPath(ptr);
    }
};

class WarmolateEditor : public juce::AudioProcessorEditor,
                        private juce::Timer {
public:
    explicit WarmolateEditor(WarmolateProcessor& proc)
        : juce::AudioProcessorEditor(&proc), fx(proc) {
        setLookAndFeel(&knobLaf);

        warmKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        warmKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        warmKnob.setRange(0.0, 100.0, 0.5);
        warmKnob.setDoubleClickReturnValue(true, 45.0);
        warmKnob.onValueChange = [this]() {
            fx.setWarmth(static_cast<float>(warmKnob.getValue() * 0.01));
            repaint();
        };
        addAndMakeVisible(warmKnob);

        syncFromProcessor();
        setSize(316, 376);
        startTimerHz(30);
    }

    ~WarmolateEditor() override {
        stopTimer();
        setLookAndFeel(nullptr);
    }

    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();

        // Rich dark-chocolate / roasted walnut studio pedal chassis
        juce::ColourGradient chassisBg(juce::Colour(0xff291f1a), 0.0f, 0.0f,
                                       juce::Colour(0xff140f0c), 0.0f, r.getHeight(), false);
        g.setGradientFill(chassisBg);
        g.fillAll();

        // Machined dark-bronze chamfered outer plate
        auto plate = r.reduced(9.0f);
        g.setColour(juce::Colour(0xff0b0806));
        g.drawRoundedRectangle(plate.expanded(1.0f), 12.0f, 2.5f);
        g.setColour(juce::Colour(0xffc99b52).withAlpha(0.36f));
        g.drawRoundedRectangle(plate, 11.0f, 1.2f);

        // Four subtle machined corner hex screws
        auto drawScrew = [&](float sx, float sy) {
            g.setColour(juce::Colour(0xff0d0a08));
            g.fillEllipse(sx - 5.0f, sy - 4.5f, 10.0f, 10.0f);
            juce::ColourGradient sg(juce::Colour(0xff9c8468), sx - 3.5f, sy - 3.5f,
                                    juce::Colour(0xff3b2f25), sx + 4.0f, sy + 4.0f, false);
            g.setGradientFill(sg);
            g.fillEllipse(sx - 4.2f, sy - 4.2f, 8.4f, 8.4f);
            g.setColour(juce::Colour(0xff1a130f));
            g.drawLine(sx - 2.4f, sy - 1.2f, sx + 2.4f, sy + 1.2f, 1.1f);
        };
        drawScrew(plate.getX() + 14.0f,     plate.getY() + 14.0f);
        drawScrew(plate.getRight() - 14.0f, plate.getY() + 14.0f);
        drawScrew(plate.getX() + 14.0f,     plate.getBottom() - 14.0f);
        drawScrew(plate.getRight() - 14.0f, plate.getBottom() - 14.0f);

        // Glowing warm filament pilot jewel at top center (breathes subtly with signal + warmth)
        float wNorm = static_cast<float>(warmKnob.getValue() * 0.01);
        float pulse = std::clamp(0.30f + wNorm * 0.50f + displayMeter * 0.45f, 0.0f, 1.0f);
        float lx = r.getCentreX();
        float ly = 34.0f;
        g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.28f * pulse));
        g.fillEllipse(lx - 13.0f, ly - 13.0f, 26.0f, 26.0f);
        g.setColour(juce::Colour(0xff6b533b));
        g.fillEllipse(lx - 6.5f, ly - 6.5f, 13.0f, 13.0f);
        g.setColour(juce::Colour(0xfffbbf24).withAlpha(0.35f + 0.65f * pulse));
        g.fillEllipse(lx - 4.8f, ly - 4.8f, 9.6f, 9.6f);
        g.setColour(juce::Colour(0xfffef3c7).withAlpha(0.75f * pulse));
        g.fillEllipse(lx - 2.2f, ly - 2.6f, 3.0f, 2.4f);

        // Embossed brand nameplate: WARMOLATE
        g.setColour(juce::Colour(0xfff7e1b5));
        g.setFont(juce::Font(juce::Font::getDefaultSerifFontName(), 26.0f, juce::Font::bold | juce::Font::italic));
        g.drawText("Warmolate", 20, 48, getWidth() - 40, 30, juce::Justification::centred);

        g.setColour(juce::Colour(0xffb5966f));
        g.setFont(juce::Font(9.5f, juce::Font::bold));
        g.drawText(i18n::tr("ANALOG GUITAR TONE WARMER", "ANALOG GİTAR TON SICAKLAŞTIRICI"),
                   20, 77, getWidth() - 40, 14, juce::Justification::centred);

        // Numeric warmth readout + character label below the giant knob
        int pct = static_cast<int>(std::round(warmKnob.getValue()));
        juce::String flavor;
        if (pct == 0)       flavor = i18n::tr("Bypass (Dry)", "Kapalı (Dry)");
        else if (pct <= 25) flavor = i18n::tr("Subtle Silk", "Hafif İpek");
        else if (pct <= 55) flavor = i18n::tr("Velvet Warmth", "Kadife Sıcaklık");
        else if (pct <= 80) flavor = i18n::tr("Rich Analog Tube", "Zengin Lamba Sıcaklığı");
        else                flavor = i18n::tr("Molten Vintage Tape", "Derin Vintage Teyp");

        g.setColour(juce::Colour(0xfffde68a));
        g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::bold));
        g.drawText(juce::String(pct) + "%", 20, 282, getWidth() - 40, 22, juce::Justification::centred);

        g.setColour(juce::Colour(0xffc9ab86));
        g.setFont(juce::Font(11.5f));
        g.drawText(flavor, 20, 305, getWidth() - 40, 16, juce::Justification::centred);

        // Sleek recessed warm amber signal glow bar
        auto bar = juce::Rectangle<float>(44.0f, 330.0f, static_cast<float>(getWidth() - 88), 7.0f);
        g.setColour(juce::Colour(0xff0f0b09));
        g.fillRoundedRectangle(bar, 3.5f);
        g.setColour(juce::Colour(0xff423428));
        g.drawRoundedRectangle(bar, 3.5f, 0.9f);
        float fillW = bar.getWidth() * std::clamp(std::sqrt(displayMeter * 2.2f), 0.0f, 1.0f);
        if (fillW > 2.0f) {
            juce::ColourGradient mg(juce::Colour(0xffd97706), bar.getX(), bar.getY(),
                                    juce::Colour(0xfffef08a), bar.getX() + bar.getWidth(), bar.getY(), false);
            g.setGradientFill(mg);
            g.fillRoundedRectangle(bar.withWidth(fillW).reduced(0.8f), 3.0f);
        }

        // Tiny metallic studio badge at bottom
        g.setColour(juce::Colour(0xff78624d));
        g.setFont(juce::Font(9.0f, juce::Font::bold));
        g.drawText("TAB.IO STUDIO  |  BUILT-IN DSP", 20, 346, getWidth() - 40, 14, juce::Justification::centred);
    }

    void resized() override {
        const int sz = 180;
        warmKnob.setBounds((getWidth() - sz) / 2, 98, sz, sz);
    }

private:
    void timerCallback() override {
        uint32_t rev = fx.getUiSyncRevision();
        if (rev != lastRevision)
            syncFromProcessor();

        float targetM = fx.getMeterLevel();
        float nextM = displayMeter * 0.72f + targetM * 0.28f;
        if (std::abs(nextM - displayMeter) > 0.004f) {
            displayMeter = nextM;
            repaint();
        }
    }

    void syncFromProcessor() {
        lastRevision = fx.getUiSyncRevision();
        warmKnob.setValue(fx.getWarmth() * 100.0, juce::dontSendNotification);
        repaint();
    }

    WarmolateProcessor& fx;
    WarmolateKnobLookAndFeel knobLaf;
    uint32_t lastRevision = 0;
    float displayMeter = 0.0f;

    juce::Slider warmKnob;
};

} // namespace

juce::AudioProcessorEditor* WarmolateProcessor::createEditor() {
    return new WarmolateEditor(*this);
}

} // namespace notate
