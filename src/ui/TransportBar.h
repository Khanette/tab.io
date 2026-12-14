#pragma once

#include "Theme.h"
#include "Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace notate {

enum class TransportIcon {
    Rewind,
    PlayPause,
    Stop,
    Loop,
    Metronome,
    Audition,
    StaffTab,
    ExportWav,
    AiFill,
    AiRiff,
    AiStrum,
    ImportPdf,
    VstScanner,
    AudioSettings
};

class TransportIconButton : public juce::Button {
public:
    TransportIconButton(const juce::String& name,
                        TransportIcon iconType,
                        const juce::String& shortLabel = {},
                        juce::Colour accentCol = theme::accentBlue);

    void setAccentColour(juce::Colour col) { accent = col; repaint(); }
    void setSolidFill(bool solid) { solidFill = solid; repaint(); }
    void setPlayingVisual(bool isPlaying) { playingVisual = isPlaying; repaint(); }

    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

private:
    void drawIcon(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour fg, bool active) const;

    TransportIcon icon;
    juce::String labelText;
    juce::Colour accent;
    bool solidFill = false;
    bool playingVisual = false;
};

class TransportBar : public juce::Component {
public:
    TransportBar();
    ~TransportBar() override = default;

    void setPlaying(bool isPlaying);
    void setPositionDisplay(int measure1Based, int beat1Based, double bpm);
    void setTempoValue(double bpm);
    void setTimeSignature(int num, int den);
    void setMasterLevel(float level);
    void setLoopState(bool enabled);
    void setShowNotation(bool show);
    void applyLanguage();

    bool isAuditionEnabled() const { return auditionBtn.getToggleState(); }
    bool isShowNotationEnabled() const { return notationBtn.getToggleState(); }

    std::function<void()> onPlayPause;
    std::function<void()> onStop;
    std::function<void()> onRewind;
    std::function<void(bool)> onLoopChanged;
    std::function<void(bool)> onMetronomeChanged;
    std::function<void(double)> onTempoChanged;
    std::function<void(int, int)> onTimeSigChanged;
    std::function<void(bool)> onNotationToggle;
    std::function<void(float)> onZoomChanged;
    std::function<void()> onOpenPluginManager;
    std::function<void()> onOpenAudioSettings;
    std::function<void()> onOpenPdfImageImport;
    std::function<void()> onExportWav;
    std::function<void()> onAiFill;
    std::function<void()> onAiRiff;
    std::function<void()> onAiStrum;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    TransportIconButton rewindBtn   { "Rewind",    TransportIcon::Rewind,        {},    theme::accentCyan };
    TransportIconButton playBtn     { "Play",      TransportIcon::PlayPause,     {},    theme::accentGreen };
    TransportIconButton stopBtn     { "Stop",      TransportIcon::Stop,          {},    theme::accentRed };
    TransportIconButton loopBtn     { "Loop",      TransportIcon::Loop,          {},    theme::accentBlue };
    TransportIconButton metroBtn    { "Metronome", TransportIcon::Metronome,     {},    theme::accentAmber };

    juce::Label posLabel;
    juce::Label bpmCaption;
    juce::Slider bpmSlider;
    juce::ComboBox timeSigCombo;

    TransportIconButton auditionBtn { "Audition",  TransportIcon::Audition,      {},    theme::accentBlue };
    TransportIconButton notationBtn { "StaffTab",  TransportIcon::StaffTab,      {},    theme::accentBlue };
    juce::Slider zoomSlider;

    TransportIconButton aiRiffBtn   { "RIFF",      TransportIcon::AiRiff,        "RIFF",  juce::Colour(0xff0d9488) };
    TransportIconButton aiStrumBtn  { "STRUM",     TransportIcon::AiStrum,       "STRUM", juce::Colour(0xffd97706) };
    TransportIconButton aiFillBtn   { "AI",        TransportIcon::AiFill,        "AI",    juce::Colour(0xff8b5cf6) };
    TransportIconButton wavBtn      { "WAV",       TransportIcon::ExportWav,     "WAV", theme::accentBlue };
    TransportIconButton pdfImgBtn   { "PDF",       TransportIcon::ImportPdf,     "PDF", theme::accentCyan };
    TransportIconButton vstMgrBtn   { "VST",       TransportIcon::VstScanner,    "VST", theme::accentAmber };
    TransportIconButton audioBtn    { "Audio",     TransportIcon::AudioSettings, {},    theme::accentCyan };

    std::vector<float> dividerXs;
    float masterLevel = 0.0f;
    bool playingState = false;
};

} // namespace notate
