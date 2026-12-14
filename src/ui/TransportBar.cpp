#include "TransportBar.h"
#include <cmath>

namespace notate {

TransportIconButton::TransportIconButton(const juce::String& name,
                                         TransportIcon iconType,
                                         const juce::String& shortLabel,
                                         juce::Colour accentCol)
    : juce::Button(name), icon(iconType), labelText(shortLabel), accent(accentCol) {
    setWantsKeyboardFocus(false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void TransportIconButton::drawIcon(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour fg, bool active) const {
    const float cx = area.getCentreX();
    const float cy = area.getCentreY();
    auto softCol = (active || solidFill) ? juce::Colours::white.withAlpha(0.72f) : fg.withAlpha(0.55f);

    switch (icon) {
        case TransportIcon::Rewind: {
            // Solid bar + crisp left-pointing triangle
            g.setColour(fg);
            g.fillRoundedRectangle(cx - 6.2f, cy - 5.8f, 2.3f, 11.6f, 0.8f);
            juce::Path tri;
            tri.addTriangle(cx - 3.2f, cy, cx + 5.8f, cy - 5.8f, cx + 5.8f, cy + 5.8f);
            g.fillPath(tri);
            break;
        }

        case TransportIcon::PlayPause: {
            g.setColour(juce::Colours::white);
            if (playingVisual) {
                g.fillRoundedRectangle(cx - 5.2f, cy - 6.0f, 3.6f, 12.0f, 1.0f);
                g.fillRoundedRectangle(cx + 1.6f, cy - 6.0f, 3.6f, 12.0f, 1.0f);
            } else {
                juce::Path tri;
                tri.addTriangle(cx - 4.4f, cy - 6.4f, cx - 4.4f, cy + 6.4f, cx + 6.4f, cy);
                g.fillPath(tri);
            }
            break;
        }

        case TransportIcon::Stop: {
            g.setColour(fg);
            g.fillRoundedRectangle(cx - 5.3f, cy - 5.3f, 10.6f, 10.6f, 1.8f);
            break;
        }

        case TransportIcon::Loop: {
            // Double-arrow continuous loop icon
            auto col = active ? juce::Colours::white : fg;
            g.setColour(col);

            juce::Path topArc;
            topArc.startNewSubPath(cx - 6.4f, cy + 0.4f);
            topArc.lineTo(cx - 6.4f, cy - 2.4f);
            topArc.quadraticTo(cx - 6.4f, cy - 5.0f, cx - 3.6f, cy - 5.0f);
            topArc.lineTo(cx + 4.0f, cy - 5.0f);
            g.strokePath(topArc, juce::PathStrokeType(1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::Path topHead;
            topHead.addTriangle(cx + 7.2f, cy - 5.0f, cx + 3.0f, cy - 7.8f, cx + 3.0f, cy - 2.2f);
            g.fillPath(topHead);

            juce::Path botArc;
            botArc.startNewSubPath(cx + 6.4f, cy - 0.4f);
            botArc.lineTo(cx + 6.4f, cy + 2.4f);
            botArc.quadraticTo(cx + 6.4f, cy + 5.0f, cx + 3.6f, cy + 5.0f);
            botArc.lineTo(cx - 4.0f, cy + 5.0f);
            g.strokePath(botArc, juce::PathStrokeType(1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::Path botHead;
            botHead.addTriangle(cx - 7.2f, cy + 5.0f, cx - 3.0f, cy + 2.2f, cx - 3.0f, cy + 7.8f);
            g.fillPath(botHead);
            break;
        }

        case TransportIcon::Metronome: {
            // Classic studio metronome pyramid + swinging pendulum arm with weight
            auto col = active ? juce::Colours::white : fg;
            g.setColour(col);

            juce::Path body;
            body.startNewSubPath(cx - 5.8f, cy + 6.4f);
            body.lineTo(cx - 2.6f, cy - 6.4f);
            body.lineTo(cx + 2.6f, cy - 6.4f);
            body.lineTo(cx + 5.8f, cy + 6.4f);
            body.closeSubPath();
            g.strokePath(body, juce::PathStrokeType(1.55f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

            // Base shelf
            g.drawLine(cx - 4.4f, cy + 3.0f, cx + 4.4f, cy + 3.0f, 1.25f);

            // Pendulum rod + bob
            g.setColour(active ? juce::Colours::white : theme::accentAmber);
            g.drawLine(cx, cy + 3.0f, cx + 4.6f, cy - 5.4f, 1.75f);
            g.fillEllipse(cx + 1.5f, cy - 3.3f, 3.6f, 3.6f);
            break;
        }

        case TransportIcon::Audition: {
            // Speaker cone + 2 crisp acoustic wave arcs
            g.setColour(fg);
            juce::Path spk;
            spk.startNewSubPath(cx - 7.0f, cy - 2.4f);
            spk.lineTo(cx - 3.6f, cy - 2.4f);
            spk.lineTo(cx + 0.6f, cy - 5.8f);
            spk.lineTo(cx + 0.6f, cy + 5.8f);
            spk.lineTo(cx - 3.6f, cy + 2.4f);
            spk.lineTo(cx - 7.0f, cy + 2.4f);
            spk.closeSubPath();
            g.fillPath(spk);

            g.setColour(active ? juce::Colours::white : theme::accentCyan);
            for (int k = 1; k <= 2; ++k) {
                float rad = 2.8f * static_cast<float>(k);
                juce::Path arc;
                arc.addCentredArc(cx + 1.2f, cy, rad, rad * 1.05f, 0.0f, 0.72f, 2.42f, true);
                g.strokePath(arc, juce::PathStrokeType(1.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            break;
        }

        case TransportIcon::StaffTab: {
            // Mini 4-line staff + crisp notehead
            g.setColour(softCol);
            for (int i = 0; i < 4; ++i) {
                float ly = cy - 4.8f + i * 3.2f;
                g.drawLine(cx - 7.2f, ly, cx + 7.2f, ly, 1.0f);
            }
            g.setColour(fg);
            g.fillEllipse(cx - 3.2f, cy + 0.2f, 5.2f, 3.8f);
            g.drawLine(cx + 1.4f, cy + 1.8f, cx + 1.4f, cy - 6.2f, 1.6f);
            break;
        }

        case TransportIcon::ExportWav: {
            // Crisp audio waveform bars
            const float heights[] = { 3.5f, 7.2f, 11.4f, 6.2f, 9.2f, 4.0f };
            float x = cx - 6.2f;
            g.setColour(juce::Colours::white);
            for (float h : heights) {
                g.fillRoundedRectangle(x, cy - h * 0.5f, 1.8f, h, 0.8f);
                x += 2.5f;
            }
            break;
        }

        case TransportIcon::AiFill: {
            // Crisp 4-point Gemini sparkle star + small secondary star
            auto drawStar = [&](float sx, float sy, float r, juce::Colour col) {
                juce::Path p;
                p.startNewSubPath(sx, sy - r);
                p.quadraticTo(sx, sy, sx + r, sy);
                p.quadraticTo(sx, sy, sx, sy + r);
                p.quadraticTo(sx, sy, sx - r, sy);
                p.quadraticTo(sx, sy, sx, sy - r);
                p.closeSubPath();
                g.setColour(col);
                g.fillPath(p);
            };
            drawStar(cx - 1.5f, cy + 0.5f, 6.2f, juce::Colours::white);
            drawStar(cx + 4.8f, cy - 4.4f, 3.0f, theme::accentCyan);
            break;
        }

        case TransportIcon::AiRiff: {
            // Crisp electric riff lightning bolt + subtle sparkle dot
            juce::Path bolt;
            bolt.startNewSubPath(cx + 1.2f, cy - 6.8f);
            bolt.lineTo(cx - 4.6f, cy + 0.8f);
            bolt.lineTo(cx - 0.3f, cy + 0.8f);
            bolt.lineTo(cx - 1.6f, cy + 6.8f);
            bolt.lineTo(cx + 4.6f, cy - 1.0f);
            bolt.lineTo(cx + 0.3f, cy - 1.0f);
            bolt.closeSubPath();
            g.setColour(juce::Colours::white);
            g.fillPath(bolt);
            g.setColour(juce::Colour(0xffa7f3d0));
            g.fillEllipse(cx + 3.6f, cy - 6.4f, 2.6f, 2.6f);
            break;
        }

        case TransportIcon::AiStrum: {
            // Crisp dual Down/Up strum brush arrows
            g.setColour(juce::Colours::white);
            // Left arrow (downstrum sweep)
            float lx = cx - 3.2f;
            g.drawLine(lx, cy - 5.6f, lx, cy + 3.4f, 1.75f);
            juce::Path dHead;
            dHead.addTriangle(lx, cy + 6.5f, lx - 3.0f, cy + 2.2f, lx + 3.0f, cy + 2.2f);
            g.fillPath(dHead);

            // Right arrow (upstrum sweep)
            float rx = cx + 3.4f;
            g.setColour(juce::Colour(0xfffef3c7));
            g.drawLine(rx, cy - 3.4f, rx, cy + 5.6f, 1.75f);
            juce::Path uHead;
            uHead.addTriangle(rx, cy - 6.5f, rx - 3.0f, cy - 2.2f, rx + 3.0f, cy - 2.2f);
            g.fillPath(uHead);
            break;
        }

        case TransportIcon::ImportPdf: {
            // Crisp document page with folded corner + lines
            g.setColour(theme::accentCyan);
            juce::Path doc;
            doc.startNewSubPath(cx - 5.2f, cy - 6.2f);
            doc.lineTo(cx + 1.8f, cy - 6.2f);
            doc.lineTo(cx + 5.2f, cy - 2.8f);
            doc.lineTo(cx + 5.2f, cy + 6.2f);
            doc.lineTo(cx - 5.2f, cy + 6.2f);
            doc.closeSubPath();
            g.strokePath(doc, juce::PathStrokeType(1.45f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            g.drawLine(cx + 1.6f, cy - 6.2f, cx + 1.6f, cy - 2.6f, 1.2f);
            g.drawLine(cx + 1.6f, cy - 2.6f, cx + 5.2f, cy - 2.6f, 1.2f);
            g.setColour(softCol);
            g.drawLine(cx - 2.8f, cy + 0.4f, cx + 2.8f, cy + 0.4f, 1.2f);
            g.drawLine(cx - 2.8f, cy + 3.2f, cx + 1.8f, cy + 3.2f, 1.2f);
            break;
        }

        case TransportIcon::VstScanner: {
            // Crisp audio plugin / plug emblem
            g.setColour(theme::accentAmber);
            g.drawRoundedRectangle(cx - 5.6f, cy - 3.6f, 11.2f, 7.6f, 2.2f, 1.55f);
            g.drawLine(cx - 2.6f, cy - 6.6f, cx - 2.6f, cy - 3.6f, 1.6f);
            g.drawLine(cx + 2.6f, cy - 6.6f, cx + 2.6f, cy - 3.6f, 1.6f);
            g.drawLine(cx, cy + 4.0f, cx, cy + 6.8f, 1.6f);
            g.fillEllipse(cx - 1.3f, cy - 1.1f, 2.6f, 2.6f);
            break;
        }

        case TransportIcon::AudioSettings: {
            // 3 vertical EQ / audio setup faders
            g.setColour(softCol);
            const float xs[] = { cx - 5.4f, cx, cx + 5.4f };
            const float knobs[] = { cy - 2.4f, cy + 2.6f, cy - 1.0f };
            for (int i = 0; i < 3; ++i) {
                g.setColour(softCol);
                g.drawLine(xs[i], cy - 6.2f, xs[i], cy + 6.2f, 1.5f);
                g.setColour(theme::accentCyan);
                g.fillEllipse(xs[i] - 2.2f, knobs[i] - 2.2f, 4.4f, 4.4f);
            }
            break;
        }
    }
}

void TransportIconButton::paintButton(juce::Graphics& g, bool isHovered, bool isDown) {
    auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    const bool active = getToggleState();

    juce::Colour bg = theme::bgElevated;
    juce::Colour border = theme::borderSubtle;
    juce::Colour fg = theme::textPrimary;

    if (solidFill || active) {
        juce::Colour base = accent;
        if (isDown) base = base.darker(0.12f);
        else if (isHovered) base = base.brighter(0.10f);
        bg = base.withAlpha(0.94f);
        border = base.brighter(0.32f);
        fg = juce::Colours::white;
    } else if (isDown) {
        bg = theme::bgHover.brighter(0.08f);
        border = accent.withAlpha(0.75f);
    } else if (isHovered) {
        bg = theme::bgHover;
        border = accent.withAlpha(0.55f);
        fg = juce::Colours::white;
    }

    if (solidFill || active) {
        juce::ColourGradient grad(bg.brighter(0.12f), bounds.getTopLeft(),
                                  bg.darker(0.18f), bounds.getBottomLeft(), false);
        g.setGradientFill(grad);
    } else {
        g.setColour(bg);
    }
    g.fillRoundedRectangle(bounds, 5.5f);

    g.setColour(border);
    g.drawRoundedRectangle(bounds, 5.5f, (solidFill || active) ? 1.25f : 1.0f);

    if (labelText.isEmpty()) {
        drawIcon(g, bounds.reduced(3.0f, 2.5f), fg, active);
    } else {
        auto inner = bounds.reduced(5.0f, 2.5f);
        auto iconArea = inner.removeFromLeft(18.0f);
        drawIcon(g, iconArea, fg, active);
        inner.removeFromLeft(2.0f);
        g.setColour(fg);
        g.setFont(juce::Font(13.0f, juce::Font::bold));
        g.drawText(labelText, inner.toNearestInt(), juce::Justification::centred);
    }
}

TransportBar::TransportBar() {
    auto styleBtn = [](TransportIconButton& b, bool toggle = false) {
        b.setClickingTogglesState(toggle);
    };

    styleBtn(rewindBtn);
    styleBtn(playBtn);
    styleBtn(stopBtn);
    styleBtn(loopBtn, true);
    styleBtn(metroBtn, true);
    styleBtn(auditionBtn, true);
    styleBtn(notationBtn, true);
    styleBtn(aiRiffBtn);
    styleBtn(aiStrumBtn);
    styleBtn(aiFillBtn);
    styleBtn(wavBtn);
    styleBtn(pdfImgBtn);
    styleBtn(vstMgrBtn);
    styleBtn(audioBtn);

    playBtn.setSolidFill(true);
    playBtn.setAccentColour(theme::accentBlue);
    aiRiffBtn.setSolidFill(true);
    aiRiffBtn.setAccentColour(juce::Colour(0xff0d9488));
    aiStrumBtn.setSolidFill(true);
    aiStrumBtn.setAccentColour(juce::Colour(0xffd97706));
    aiFillBtn.setSolidFill(true);
    aiFillBtn.setAccentColour(juce::Colour(0xff6b78f5));
    wavBtn.setSolidFill(true);
    wavBtn.setAccentColour(theme::accentBlue.darker(0.14f));

    auditionBtn.setToggleState(true, juce::dontSendNotification);
    notationBtn.setToggleState(true, juce::dontSendNotification);

    rewindBtn.onClick   = [this]() { if (onRewind) onRewind(); };
    playBtn.onClick     = [this]() { if (onPlayPause) onPlayPause(); };
    stopBtn.onClick     = [this]() { if (onStop) onStop(); };
    loopBtn.onClick     = [this]() { if (onLoopChanged) onLoopChanged(loopBtn.getToggleState()); };
    metroBtn.onClick    = [this]() { if (onMetronomeChanged) onMetronomeChanged(metroBtn.getToggleState()); };
    notationBtn.onClick = [this]() { if (onNotationToggle) onNotationToggle(notationBtn.getToggleState()); };
    aiRiffBtn.onClick   = [this]() { if (onAiRiff) onAiRiff(); };
    aiStrumBtn.onClick  = [this]() { if (onAiStrum) onAiStrum(); };
    aiFillBtn.onClick   = [this]() { if (onAiFill) onAiFill(); };
    wavBtn.onClick      = [this]() { if (onExportWav) onExportWav(); };
    pdfImgBtn.onClick   = [this]() { if (onOpenPdfImageImport) onOpenPdfImageImport(); };
    vstMgrBtn.onClick   = [this]() { if (onOpenPluginManager) onOpenPluginManager(); };
    audioBtn.onClick    = [this]() { if (onOpenAudioSettings) onOpenAudioSettings(); };

    posLabel.setText("Bar 001 : 1", juce::dontSendNotification);
    posLabel.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 16.0f, juce::Font::bold));
    posLabel.setColour(juce::Label::textColourId, theme::textPrimary);
    posLabel.setJustificationType(juce::Justification::centredRight);

    bpmCaption.setText("BPM", juce::dontSendNotification);
    bpmCaption.setFont(juce::Font(13.5f, juce::Font::bold));
    bpmCaption.setColour(juce::Label::textColourId, theme::textSecondary);
    bpmCaption.setJustificationType(juce::Justification::centredRight);

    bpmSlider.setSliderStyle(juce::Slider::IncDecButtons);
    bpmSlider.setRange(30.0, 300.0, 1.0);
    bpmSlider.setValue(120.0, juce::dontSendNotification);
    bpmSlider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 52, 26);
    bpmSlider.setWantsKeyboardFocus(false);
    bpmSlider.onValueChange = [this]() {
        if (onTempoChanged)
            onTempoChanged(bpmSlider.getValue());
    };

    timeSigCombo.addItem("4/4",  1);
    timeSigCombo.addItem("3/4",  2);
    timeSigCombo.addItem("2/4",  3);
    timeSigCombo.addItem("6/8",  4);
    timeSigCombo.addItem("3/8",  5);
    timeSigCombo.addItem("5/4",  6);
    timeSigCombo.addItem("5/8",  7);
    timeSigCombo.addItem("7/8",  8);
    timeSigCombo.addItem("7/4",  9);
    timeSigCombo.addItem("9/8",  10);
    timeSigCombo.addItem("12/8", 11);
    timeSigCombo.addItem("2/2",  12);
    timeSigCombo.addItem("6/4",  13);
    timeSigCombo.setSelectedId(1, juce::dontSendNotification);
    timeSigCombo.setWantsKeyboardFocus(false);
    timeSigCombo.onChange = [this]() {
        auto txt = timeSigCombo.getText();
        int num = txt.upToFirstOccurrenceOf("/", false, false).getIntValue();
        int den = txt.fromFirstOccurrenceOf("/", false, false).getIntValue();
        if (onTimeSigChanged && num > 0 && den > 0)
            onTimeSigChanged(num, den);
    };

    zoomSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    zoomSlider.setRange(0.75, 1.6, 0.05);
    zoomSlider.setValue(1.0, juce::dontSendNotification);
    zoomSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    zoomSlider.setWantsKeyboardFocus(false);
    zoomSlider.onValueChange = [this]() {
        if (onZoomChanged)
            onZoomChanged(static_cast<float>(zoomSlider.getValue()));
    };

    for (auto* c : std::initializer_list<juce::Component*>{
        &rewindBtn, &playBtn, &stopBtn, &loopBtn, &metroBtn,
        &posLabel, &bpmCaption, &bpmSlider, &timeSigCombo,
        &auditionBtn, &notationBtn, &zoomSlider, &aiRiffBtn, &aiStrumBtn, &aiFillBtn, &wavBtn, &pdfImgBtn, &vstMgrBtn, &audioBtn
    }) {
        addAndMakeVisible(c);
    }

    applyLanguage();
}

void TransportBar::applyLanguage() {
    rewindBtn.setTooltip(i18n::tr("Rewind to Start  [Ctrl+Home]", "Başa Sar  [Ctrl+Home]"));
    playBtn.setTooltip(i18n::tr("Play / Pause  [Space]", "Oynat / Duraklat  [Space]"));
    stopBtn.setTooltip(i18n::tr("Stop  [Shift+Space]", "Durdur  [Shift+Space]"));
    loopBtn.setTooltip(i18n::tr("Toggle Loop Mode", "Döngü Modu (Loop)"));
    metroBtn.setTooltip(i18n::tr("Toggle Metronome Click", "Metronom (Click)"));
    auditionBtn.setTooltip(i18n::tr("Live Audition - Hear VST sound while writing notes", "Canlı Dinleme - Nota yazarken VST sesini çal"));
    notationBtn.setTooltip(i18n::tr("Show Standard Notation + Tablature", "Standart Porte + Tab Görünümü"));
    aiRiffBtn.setTooltip(i18n::tr("AI Riff Generator (Guitar / Bass / Oud) - Follows scale & companion tracks  [Ctrl+Shift+R]",
                                  "AI Riff Üretici (Gitar / Bas / Ud) - Seçili dizi & diğer kanallara uyumlu  [Ctrl+Shift+R]"));
    aiStrumBtn.setTooltip(i18n::tr("AI Strum & Chord Progression Generator  [Ctrl+Shift+T]",
                                   "AI Strum & Akor Yürüyüşü Üretici  [Ctrl+Shift+T]"));
    aiFillBtn.setTooltip(i18n::tr("Fill with AI - Complete empty measures automatically  [Ctrl+Shift+G]", "AI ile Doldur - Aradaki boş ölçüleri otomatik tamamla  [Ctrl+Shift+G]"));
    wavBtn.setTooltip(i18n::tr("Export Tab Audio as WAV from VST  [Ctrl+E]", "VST Sesini WAV Olarak Dışa Aktar  [Ctrl+E]"));
    pdfImgBtn.setTooltip(i18n::tr("Import Sheet Music or Tab from PDF / Image", "PDF veya Görselden Nota / Tab İçe Aktar"));
    vstMgrBtn.setTooltip(i18n::tr("VST / VST3 Plugin Scanner & Manager", "VST / VST3 Eklenti Tarayıcı ve Yöneticisi"));
    audioBtn.setTooltip(i18n::tr("Audio Device Settings (WASAPI / DirectSound / ASIO)", "Ses Aygıtı Ayarları (WASAPI / DirectSound / ASIO)"));
    bpmSlider.setTooltip(i18n::tr("Tempo (BPM)", "Tempo (BPM)"));
    timeSigCombo.setTooltip(i18n::tr("Current measure time signature (or click the badge at any measure start)",
                                     "Aktif ölçünün ölçü birimi (her ölçünün başındaki etikete tıklayarak da değiştirebilirsiniz)"));
    zoomSlider.setTooltip(i18n::tr("Zoom Score", "Yakınlaştır / Uzaklaştır (Zoom)"));
}

void TransportBar::setPlaying(bool isPlaying) {
    if (playingState == isPlaying)
        return;
    playingState = isPlaying;
    playBtn.setPlayingVisual(isPlaying);
    playBtn.setAccentColour(isPlaying ? theme::accentAmber : theme::accentBlue);
}

void TransportBar::setPositionDisplay(int measure1Based, int beat1Based, double) {
    posLabel.setText(juce::String::formatted("Bar %03d : %d", measure1Based, beat1Based),
                     juce::dontSendNotification);
}

void TransportBar::setTempoValue(double bpm) {
    bpmSlider.setValue(bpm, juce::dontSendNotification);
}

void TransportBar::setTimeSignature(int num, int den) {
    juce::String target = juce::String(num) + "/" + juce::String(den);
    for (int i = 0; i < timeSigCombo.getNumItems(); ++i) {
        if (timeSigCombo.getItemText(i) == target) {
            timeSigCombo.setSelectedItemIndex(i, juce::dontSendNotification);
            return;
        }
    }
    int newId = timeSigCombo.getNumItems() + 1;
    timeSigCombo.addItem(target, newId);
    timeSigCombo.setSelectedId(newId, juce::dontSendNotification);
}

void TransportBar::setMasterLevel(float level) {
    if (std::abs(level - masterLevel) > 0.01f) {
        masterLevel = level;
        repaint(getWidth() - 90, 0, 90, getHeight());
    }
}

void TransportBar::setLoopState(bool enabled) {
    loopBtn.setToggleState(enabled, juce::dontSendNotification);
}

void TransportBar::setShowNotation(bool show) {
    notationBtn.setToggleState(show, juce::dontSendNotification);
}

void TransportBar::paint(juce::Graphics& g) {
    g.fillAll(theme::bgPanel);
    g.setColour(theme::borderSubtle);
    g.drawLine(0.0f, static_cast<float>(getHeight() - 1), static_cast<float>(getWidth()), static_cast<float>(getHeight() - 1), 1.0f);

    // Subtle group separators
    g.setColour(theme::borderSubtle.brighter(0.15f));
    for (float dx : dividerXs)
        g.drawLine(dx, 9.0f, dx, static_cast<float>(getHeight() - 9), 1.0f);

    // LED panel backdrop around position (GP8 deep black LCD #0E0F13 + green status dot)
    auto posBounds = posLabel.getBounds().expanded(4, 2).toFloat();
    g.setColour(theme::bgDarkest);
    g.fillRoundedRectangle(posBounds, 4.5f);
    g.setColour(theme::borderSubtle.withAlpha(0.85f));
    g.drawRoundedRectangle(posBounds, 4.5f, 1.0f);
    g.setColour(playingState ? theme::accentGreen : theme::accentGreen.withAlpha(0.75f));
    g.fillEllipse(posBounds.getX() + 6.0f, posBounds.getCentreY() - 3.0f, 6.0f, 6.0f);

    // Master peak meter at right edge (syncs cleanly with compact resized() layout)
    const bool compact = (getWidth() < 1180);
    auto meterArea = compact
        ? juce::Rectangle<float>(static_cast<float>(getWidth() - 60), 16.0f, 48.0f, 14.0f)
        : juce::Rectangle<float>(static_cast<float>(getWidth() - 78), 16.0f, 66.0f, 14.0f);
    g.setColour(theme::bgDarkest);
    g.fillRoundedRectangle(meterArea, 3.0f);
    float fillW = meterArea.getWidth() * std::clamp(masterLevel, 0.0f, 1.0f);
    if (fillW > 1.0f) {
        auto col = masterLevel > 0.92f ? theme::accentRed : (masterLevel > 0.72f ? theme::accentAmber : theme::accentGreen);
        g.setColour(col);
        g.fillRoundedRectangle(meterArea.withWidth(fillW), 3.0f);
    }
    g.setColour(theme::borderSubtle);
    g.drawRoundedRectangle(meterArea, 3.0f, 1.0f);
}

void TransportBar::resized() {
    dividerXs.clear();
    auto r = getLocalBounds().reduced(10, 7);
    const bool compact = (getWidth() < 1180);
    const int gap = compact ? 3 : 5;

    // Transport icons: Rewind | Play/Pause | Stop | Loop | Metronome
    rewindBtn.setBounds(r.removeFromLeft(compact ? 30 : 34)); r.removeFromLeft(compact ? 3 : 4);
    playBtn.setBounds(r.removeFromLeft(compact ? 36 : 42));   r.removeFromLeft(compact ? 3 : 4);
    stopBtn.setBounds(r.removeFromLeft(compact ? 30 : 34));   r.removeFromLeft(compact ? 4 : 6);
    dividerXs.push_back(static_cast<float>(r.getX()));
    r.removeFromLeft(compact ? 5 : 7);
    loopBtn.setBounds(r.removeFromLeft(compact ? 30 : 34));   r.removeFromLeft(compact ? 3 : 4);
    metroBtn.setBounds(r.removeFromLeft(compact ? 30 : 34));  r.removeFromLeft(compact ? 7 : 12);

    posLabel.setBounds(r.removeFromLeft(compact ? 102 : 128)); r.removeFromLeft(compact ? 6 : 10);

    bpmCaption.setBounds(r.removeFromLeft(compact ? 30 : 36)); r.removeFromLeft(3);
    bpmSlider.setBounds(r.removeFromLeft(compact ? 76 : 100));  r.removeFromLeft(compact ? 5 : 8);
    timeSigCombo.setBounds(r.removeFromLeft(compact ? 56 : 64)); r.removeFromLeft(compact ? 6 : 10);

    // Right side tools + meter space
    r.removeFromRight(compact ? 64 : 84); // Space for master peak meter
    audioBtn.setBounds(r.removeFromRight(compact ? 32 : 36));   r.removeFromRight(gap);
    vstMgrBtn.setBounds(r.removeFromRight(compact ? 56 : 66));  r.removeFromRight(gap);
    pdfImgBtn.setBounds(r.removeFromRight(compact ? 56 : 66));  r.removeFromRight(gap);
    wavBtn.setBounds(r.removeFromRight(compact ? 58 : 68));     r.removeFromRight(gap);
    aiFillBtn.setBounds(r.removeFromRight(compact ? 48 : 56));  r.removeFromRight(gap);
    aiStrumBtn.setBounds(r.removeFromRight(compact ? 68 : 80)); r.removeFromRight(gap);
    aiRiffBtn.setBounds(r.removeFromRight(compact ? 60 : 70));  r.removeFromRight(compact ? 5 : 8);

    // Middle view controls: Live Audition | Staff+Tab | Zoom
    if (r.getWidth() >= 76) {
        dividerXs.push_back(static_cast<float>(r.getX()));
        r.removeFromLeft(7);
        auditionBtn.setVisible(true);
        notationBtn.setVisible(true);
        auditionBtn.setBounds(r.removeFromLeft(34)); r.removeFromLeft(4);
        notationBtn.setBounds(r.removeFromLeft(34)); r.removeFromLeft(8);
        if (r.getWidth() >= 54) {
            zoomSlider.setVisible(true);
            zoomSlider.setBounds(r.removeFromLeft(std::min(90, r.getWidth())));
        } else {
            zoomSlider.setVisible(false);
        }
    } else {
        auditionBtn.setVisible(false);
        notationBtn.setVisible(false);
        zoomSlider.setVisible(false);
    }
}

} // namespace notate
