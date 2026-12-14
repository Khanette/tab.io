#include "TechniqueToolbar.h"
#include <cmath>

namespace notate {

ScoreIconButton::ScoreIconButton(const juce::String& name, ToolbarIcon iconType, juce::Colour accentCol)
    : juce::Button(name), icon(iconType), accent(accentCol) {
    setWantsKeyboardFocus(false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void ScoreIconButton::drawNotehead(juce::Graphics& g, float cx, float cy, float rx, float ry, bool filled, juce::Colour col) const {
    juce::Graphics::ScopedSaveState ss(g);
    g.addTransform(juce::AffineTransform::rotation(-0.36f, cx, cy));
    juce::Rectangle<float> r(cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
    g.setColour(col);
    if (filled) {
        g.fillEllipse(r);
    } else {
        g.drawEllipse(r.reduced(0.55f), 1.75f);
    }
}

void ScoreIconButton::drawNoteWithFlags(juce::Graphics& g, juce::Rectangle<float> area,
                                        bool filled, bool hasStem, int flagCount, juce::Colour col) const {
    const float cx = area.getCentreX();
    const float cy = area.getCentreY();

    if (!hasStem) {
        // Whole note (semibreve): bold tilted oval with subtle diagonal inner slant
        g.setColour(col);
        juce::Rectangle<float> outer(cx - 6.0f, cy - 4.2f, 12.0f, 8.4f);
        g.drawEllipse(outer, 2.0f);
        juce::Graphics::ScopedSaveState ss(g);
        g.addTransform(juce::AffineTransform::rotation(0.45f, cx, cy));
        g.drawEllipse(cx - 3.6f, cy - 3.2f, 7.2f, 6.4f, 1.0f);
        return;
    }

    const float headX = (flagCount > 0) ? (cx - 2.6f) : (cx - 1.2f);
    const float headY = area.getBottom() - 6.4f;
    const float rx = 4.3f;
    const float ry = 3.1f;

    drawNotehead(g, headX, headY, rx, ry, filled, col);

    const float stemX = headX + rx - 0.7f;
    const float stemTop = area.getY() + 2.8f;
    const float stemBottom = headY - 0.6f;

    g.setColour(col);
    g.drawLine(stemX, stemBottom, stemX, stemTop, 1.7f);

    for (int f = 0; f < flagCount; ++f) {
        float fy = stemTop + f * 4.1f;
        juce::Path flag;
        flag.startNewSubPath(stemX, fy);
        flag.cubicTo(stemX + 4.8f, fy + 1.0f,
                     stemX + 7.2f, fy + 4.2f,
                     stemX + 4.0f, fy + 8.2f);
        g.strokePath(flag, juce::PathStrokeType(1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

void ScoreIconButton::drawIcon(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour fg, bool active) const {
    const float cx = area.getCentreX();
    const float cy = area.getCentreY();
    auto softCol = active ? juce::Colours::white.withAlpha(0.75f) : fg.withAlpha(0.55f);

    switch (icon) {
        case ToolbarIcon::WholeNote:
            drawNoteWithFlags(g, area, false, false, 0, fg);
            break;

        case ToolbarIcon::HalfNote:
            drawNoteWithFlags(g, area, false, true, 0, fg);
            break;

        case ToolbarIcon::QuarterNote:
            drawNoteWithFlags(g, area, true, true, 0, fg);
            break;

        case ToolbarIcon::EighthNote:
            drawNoteWithFlags(g, area, true, true, 1, fg);
            break;

        case ToolbarIcon::SixteenthNote:
            drawNoteWithFlags(g, area, true, true, 2, fg);
            break;

        case ToolbarIcon::ThirtySecondNote:
            drawNoteWithFlags(g, area, true, true, 3, fg);
            break;

        case ToolbarIcon::Dotted: {
            auto noteArea = area.translated(-3.0f, 0.0f);
            drawNoteWithFlags(g, noteArea, true, true, 0, fg);
            g.setColour(active ? juce::Colours::white : theme::accentCyan);
            g.fillEllipse(cx + 3.2f, area.getBottom() - 8.4f, 4.4f, 4.4f);
            break;
        }

        case ToolbarIcon::Triplet: {
            // Classic musical tuplet bracket [ 3 ]
            float topY = area.getY() + 4.5f;
            float legY = topY + 4.5f;
            float leftX = area.getX() + 3.5f;
            float rightX = area.getRight() - 3.5f;

            g.setColour(softCol);
            juce::Path br;
            br.startNewSubPath(leftX, legY);
            br.lineTo(leftX, topY);
            br.lineTo(cx - 4.8f, topY);
            br.startNewSubPath(cx + 4.8f, topY);
            br.lineTo(rightX, topY);
            br.lineTo(rightX, legY);
            g.strokePath(br, juce::PathStrokeType(1.4f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

            g.setColour(fg);
            g.setFont(juce::Font(11.0f, juce::Font::bold | juce::Font::italic));
            g.drawText("3", area.withHeight(13.0f).withY(topY - 5.0f).toNearestInt(), juce::Justification::centred);

            // Three mini triplet noteheads under bracket
            for (int i = -1; i <= 1; ++i) {
                float nx = cx + i * 6.5f;
                drawNotehead(g, nx, area.getBottom() - 5.2f, 2.2f, 1.7f, true, fg);
                g.drawLine(nx + 1.9f, area.getBottom() - 5.5f, nx + 1.9f, cy + 0.5f, 1.15f);
            }
            g.drawLine(cx - 6.5f + 1.9f, cy + 0.5f, cx + 6.5f + 1.9f, cy + 0.5f, 1.8f);
            break;
        }

        case ToolbarIcon::Rest: {
            // Classic engraved quarter-rest glyph
            juce::Path rest;
            rest.startNewSubPath(cx - 2.2f, area.getY() + 3.5f);
            rest.lineTo(cx + 2.8f, cy - 3.5f);
            rest.quadraticTo(cx - 0.8f, cy - 0.5f, cx - 2.4f, cy + 1.4f);
            rest.lineTo(cx + 2.8f, cy + 5.6f);
            rest.quadraticTo(cx - 2.8f, cy + 4.5f, cx - 2.6f, cy + 8.2f);
            rest.quadraticTo(cx - 2.3f, cy + 10.6f, cx + 0.8f, area.getBottom() - 2.2f);
            g.setColour(fg);
            g.strokePath(rest, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }

        case ToolbarIcon::Bend: {
            // Guitar Pro curved upward bend arrow
            float x0 = area.getX() + 5.0f;
            float y0 = area.getBottom() - 5.0f;
            float x1 = area.getRight() - 6.5f;
            float y1 = area.getY() + 4.5f;

            drawNotehead(g, x0, y0, 2.6f, 2.0f, true, softCol);

            juce::Path p;
            p.startNewSubPath(x0 + 2.2f, y0);
            p.quadraticTo(x1, y0, x1, y1 + 1.5f);
            g.setColour(active ? juce::Colours::white : theme::accentAmber);
            g.strokePath(p, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::Path head;
            head.addTriangle(x1, y1 - 1.0f, x1 - 3.6f, y1 + 4.6f, x1 + 3.6f, y1 + 4.6f);
            g.fillPath(head);
            break;
        }

        case ToolbarIcon::HammerPull: {
            // Slur arc + two note dots + crisp H/P
            float xL = area.getX() + 5.5f;
            float xR = area.getRight() - 5.5f;
            float ny = area.getBottom() - 5.2f;

            juce::Path arc;
            arc.startNewSubPath(xL, ny - 3.0f);
            arc.quadraticTo(cx, area.getY() + 1.5f, xR, ny - 3.0f);
            g.setColour(active ? juce::Colours::white : theme::accentCyan);
            g.strokePath(arc, juce::PathStrokeType(1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour(fg);
            g.setFont(juce::Font(9.2f, juce::Font::bold));
            g.drawText("H/P", area.withTrimmedTop(8.0f).toNearestInt(), juce::Justification::centred);
            break;
        }

        case ToolbarIcon::Slide: {
            // Two noteheads connected by rising diagonal slide line
            float xL = area.getX() + 5.5f;
            float yL = area.getBottom() - 5.5f;
            float xR = area.getRight() - 5.5f;
            float yR = area.getY() + 5.5f;

            drawNotehead(g, xL, yL, 2.6f, 2.0f, true, softCol);
            drawNotehead(g, xR, yR, 2.6f, 2.0f, true, fg);

            g.setColour(active ? juce::Colours::white : theme::accentCyan);
            g.drawLine(xL + 2.8f, yL - 1.5f, xR - 2.8f, yR + 1.5f, 2.1f);
            break;
        }

        case ToolbarIcon::PalmMute: {
            g.setColour(fg);
            g.setFont(juce::Font(10.5f, juce::Font::bold));
            g.drawText("P.M.", area.withTrimmedBottom(6.0f).toNearestInt(), juce::Justification::centred);

            float dy = area.getBottom() - 5.0f;
            g.setColour(active ? juce::Colours::white.withAlpha(0.85f) : theme::accentAmber);
            for (float dx = area.getX() + 4.5f; dx < area.getRight() - 5.5f; dx += 4.6f)
                g.drawLine(dx, dy, dx + 2.6f, dy, 1.6f);
            break;
        }

        case ToolbarIcon::DeadNote: {
            // Bold geometric X dead note across faint string line
            g.setColour(softCol.withAlpha(0.35f));
            g.drawLine(area.getX() + 3.0f, cy, area.getRight() - 3.0f, cy, 1.0f);

            float s = 5.6f;
            g.setColour(active ? juce::Colours::white : theme::accentRed.brighter(0.15f));
            g.drawLine(cx - s, cy - s, cx + s, cy + s, 2.3f);
            g.drawLine(cx + s, cy - s, cx - s, cy + s, 2.3f);
            break;
        }

        case ToolbarIcon::Vibrato: {
            // Smooth sinusoidal vibrato wave
            juce::Path wave;
            float x0 = area.getX() + 3.5f;
            float w = area.getWidth() - 7.0f;
            constexpr int steps = 28;
            for (int i = 0; i <= steps; ++i) {
                float t = static_cast<float>(i) / steps;
                float x = x0 + t * w;
                float y = cy + std::sin(t * juce::MathConstants<float>::twoPi * 2.5f) * 3.8f;
                if (i == 0) wave.startNewSubPath(x, y);
                else wave.lineTo(x, y);
            }
            g.setColour(active ? juce::Colours::white : theme::accentCyan);
            g.strokePath(wave, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }

        case ToolbarIcon::Harmonic: {
            // Classic musical diamond notehead + faint sparkle ticks
            float r = 5.4f;
            juce::Path diamond;
            diamond.startNewSubPath(cx, cy - r);
            diamond.lineTo(cx + r + 0.8f, cy);
            diamond.lineTo(cx, cy + r);
            diamond.lineTo(cx - r - 0.8f, cy);
            diamond.closeSubPath();

            g.setColour(active ? juce::Colours::white : theme::accentCyan);
            g.strokePath(diamond, juce::PathStrokeType(1.9f));

            // Tiny glint rays
            g.setColour((active ? juce::Colours::white : theme::accentCyan).withAlpha(0.6f));
            g.drawLine(cx, cy - r - 3.5f, cx, cy - r - 1.5f, 1.3f);
            g.drawLine(cx + r + 2.2f, cy - 2.6f, cx + r + 3.8f, cy - 3.8f, 1.3f);
            g.drawLine(cx - r - 2.2f, cy - 2.6f, cx - r - 3.8f, cy - 3.8f, 1.3f);
            break;
        }

        case ToolbarIcon::LetRing: {
            // Notehead with radiating resonance arcs
            drawNotehead(g, area.getX() + 7.5f, cy + 2.0f, 3.2f, 2.4f, true, fg);
            g.setColour(active ? juce::Colours::white : theme::accentGreen);
            for (int k = 1; k <= 3; ++k) {
                float rad = 3.6f * static_cast<float>(k);
                juce::Path arc;
                arc.addCentredArc(area.getX() + 8.5f, cy + 1.0f, rad, rad * 0.9f, 0.0f, 0.65f, 2.45f, true);
                g.strokePath(arc, juce::PathStrokeType(1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            break;
        }

        case ToolbarIcon::GhostNote: {
            // Parenthesized notehead ( ● )
            drawNotehead(g, cx, cy, 3.3f, 2.5f, true, fg.withAlpha(0.75f));

            g.setColour(fg);
            juce::Path lPar, rPar;
            lPar.startNewSubPath(cx - 5.5f, cy - 6.0f);
            lPar.quadraticTo(cx - 9.2f, cy, cx - 5.5f, cy + 6.0f);
            rPar.startNewSubPath(cx + 5.5f, cy - 6.0f);
            rPar.quadraticTo(cx + 9.2f, cy, cx + 5.5f, cy + 6.0f);
            g.strokePath(lPar, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.strokePath(rPar, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }

        case ToolbarIcon::Tie: {
            // Two noteheads connected by a smooth bottom tie curve
            float xL = area.getX() + 6.0f;
            float xR = area.getRight() - 6.0f;
            float ny = cy - 2.5f;

            drawNotehead(g, xL, ny, 2.8f, 2.1f, true, fg);
            drawNotehead(g, xR, ny, 2.8f, 2.1f, true, fg);

            juce::Path tie;
            tie.startNewSubPath(xL, ny + 3.2f);
            tie.quadraticTo(cx, area.getBottom() - 2.0f, xR, ny + 3.2f);
            g.setColour(active ? juce::Colours::white : theme::accentCyan);
            g.strokePath(tie, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }

        case ToolbarIcon::Downstrum: {
            // 3 guitar strings + crisp downward strum arrow (Low E -> High e)
            g.setColour(softCol.withAlpha(0.42f));
            for (int i = -1; i <= 1; ++i) {
                float sy = cy + i * 4.5f;
                g.drawLine(area.getX() + 3.5f, sy, area.getRight() - 3.5f, sy, 1.0f);
            }

            float topY = area.getY() + 3.5f;
            float botY = area.getBottom() - 3.5f;
            auto col = active ? juce::Colours::white : theme::accentCyan;
            g.setColour(col);
            g.drawLine(cx, topY, cx, botY - 4.0f, 2.1f);
            juce::Path head;
            head.addTriangle(cx, botY + 0.5f, cx - 4.2f, botY - 5.2f, cx + 4.2f, botY - 5.2f);
            g.fillPath(head);
            break;
        }

        case ToolbarIcon::Upstrum: {
            // 3 guitar strings + crisp upward strum arrow (High e -> Low E)
            g.setColour(softCol.withAlpha(0.42f));
            for (int i = -1; i <= 1; ++i) {
                float sy = cy + i * 4.5f;
                g.drawLine(area.getX() + 3.5f, sy, area.getRight() - 3.5f, sy, 1.0f);
            }

            float topY = area.getY() + 3.5f;
            float botY = area.getBottom() - 3.5f;
            auto col = active ? juce::Colours::white : theme::accentAmber;
            g.setColour(col);
            g.drawLine(cx, botY, cx, topY + 4.0f, 2.1f);
            juce::Path head;
            head.addTriangle(cx, topY - 0.5f, cx - 4.2f, topY + 5.2f, cx + 4.2f, topY + 5.2f);
            g.fillPath(head);
            break;
        }

        case ToolbarIcon::InsertBeat: {
            // Small notehead + green plus badge
            auto nArea = area.translated(-3.5f, 0.5f);
            drawNotehead(g, nArea.getCentreX(), nArea.getBottom() - 6.0f, 3.2f, 2.3f, true, fg);
            g.setColour(fg);
            g.drawLine(nArea.getCentreX() + 2.6f, nArea.getBottom() - 6.5f, nArea.getCentreX() + 2.6f, area.getY() + 4.5f, 1.5f);

            float px = area.getRight() - 6.2f;
            float py = area.getY() + 7.0f;
            g.setColour(theme::accentGreen);
            g.drawLine(px - 3.5f, py, px + 3.5f, py, 2.0f);
            g.drawLine(px, py - 3.5f, px, py + 3.5f, 2.0f);
            break;
        }

        case ToolbarIcon::DeleteBeat: {
            // Small notehead + red minus badge
            auto nArea = area.translated(-3.5f, 0.5f);
            drawNotehead(g, nArea.getCentreX(), nArea.getBottom() - 6.0f, 3.2f, 2.3f, true, fg);
            g.setColour(fg);
            g.drawLine(nArea.getCentreX() + 2.6f, nArea.getBottom() - 6.5f, nArea.getCentreX() + 2.6f, area.getY() + 4.5f, 1.5f);

            float px = area.getRight() - 6.2f;
            float py = area.getY() + 7.0f;
            g.setColour(theme::accentRed.brighter(0.15f));
            g.drawLine(px - 3.5f, py, px + 3.5f, py, 2.0f);
            break;
        }

        case ToolbarIcon::ChordDiagram: {
            // Guitar Pro mini 4x3 chord fretboard grid + finger dots
            float gx = cx - 6.0f;
            float gy = cy - 5.2f;
            float gw = 12.0f;
            float gh = 11.4f;
            g.setColour(fg);
            // Nut bar
            g.fillRect(gx - 0.5f, gy - 1.2f, gw + 1.0f, 2.0f);
            // 4 vertical strings & 3 fret lines
            g.setColour(softCol);
            for (int i = 0; i < 4; ++i) {
                float sx = gx + static_cast<float>(i) * (gw / 3.0f);
                g.drawLine(sx, gy, sx, gy + gh, 1.0f);
            }
            for (int r = 1; r <= 3; ++r) {
                float fy = gy + static_cast<float>(r) * (gh / 3.0f);
                g.drawLine(gx, fy, gx + gw, fy, 1.0f);
            }
            // Three chord dots
            g.setColour(active ? juce::Colours::white : theme::accentAmber);
            g.fillEllipse(gx + (gw / 3.0f) - 1.8f, gy + (gh / 6.0f) - 1.8f, 3.6f, 3.6f);
            g.fillEllipse(gx + (gw * 2.0f / 3.0f) - 1.8f, gy + (gh * 0.5f) - 1.8f, 3.6f, 3.6f);
            g.fillEllipse(gx + gw - 1.8f, gy + (gh * 5.0f / 6.0f) - 1.8f, 3.6f, 3.6f);
            break;
        }

        case ToolbarIcon::Swing: {
            // Musical Swing icon: asymmetric swung beamed 8th pair + triplet '3' arc
            auto col = active ? juce::Colours::white : theme::accentAmber;
            float n1x = cx - 5.6f;
            float n2x = cx + 4.8f;
            float ny  = area.getBottom() - 6.0f;
            float topY = area.getY() + 6.0f;

            drawNotehead(g, n1x, ny, 3.1f, 2.2f, true, fg);
            drawNotehead(g, n2x, ny, 2.9f, 2.1f, true, col);

            g.setColour(fg);
            g.drawLine(n1x + 2.5f, ny - 0.5f, n1x + 2.5f, topY, 1.5f);
            g.setColour(col);
            g.drawLine(n2x + 2.3f, ny - 0.5f, n2x + 2.3f, topY + 1.0f, 1.5f);

            // Angled beam connecting the swung pair
            g.setColour(fg);
            g.drawLine(n1x + 2.5f, topY, n2x + 2.3f, topY + 1.0f, 2.4f);

            // Crisp '3' shuffle indicator above the beam
            g.setColour(col);
            g.setFont(juce::Font(8.8f, juce::Font::bold));
            g.drawText("3", static_cast<int>(cx - 4.0f), static_cast<int>(area.getY() - 1.5f),
                       10, 9, juce::Justification::centred);
            break;
        }

        case ToolbarIcon::VelocityLane: {
            // 3 rising DAW velocity lollipop stems (Soft -> Med -> Strong)
            float botY = area.getBottom() - 4.2f;
            float xs[3] = { cx - 5.2f, cx, cx + 5.2f };
            float hs[3] = { 6.0f, 10.5f, 14.0f };
            juce::Colour cols[3] = {
                active ? juce::Colours::white : juce::Colour(0xff2dd4bf),
                active ? juce::Colours::white : juce::Colour(0xfff59e0b),
                active ? juce::Colours::white : juce::Colour(0xffef4444)
            };
            g.setColour(softCol.withAlpha(0.5f));
            g.drawLine(area.getX() + 3.0f, botY, area.getRight() - 3.0f, botY, 1.0f);
            for (int i = 0; i < 3; ++i) {
                float topY = botY - hs[i];
                g.setColour(cols[i]);
                g.drawLine(xs[i], botY, xs[i], topY, 1.7f);
                g.fillEllipse(xs[i] - 2.1f, topY - 2.1f, 4.2f, 4.2f);
            }
            break;
        }

        case ToolbarIcon::AppendBar: {
            // Measure barlines |+|
            float xL = area.getX() + 4.5f;
            float xR = area.getRight() - 4.5f;
            float yT = area.getY() + 4.5f;
            float yB = area.getBottom() - 4.5f;
            g.setColour(softCol);
            g.drawLine(xL, yT, xL, yB, 1.6f);
            g.drawLine(xR, yT, xR, yB, 1.6f);
            g.setColour(softCol.withAlpha(0.32f));
            for (int i = -1; i <= 1; ++i)
                g.drawLine(xL + 1.0f, cy + i * 4.5f, xR - 1.0f, cy + i * 4.5f, 0.9f);

            g.setColour(theme::accentGreen);
            g.drawLine(cx - 3.8f, cy, cx + 3.8f, cy, 2.0f);
            g.drawLine(cx, cy - 3.8f, cx, cy + 3.8f, 2.0f);
            break;
        }
    }
}

void ScoreIconButton::paintButton(juce::Graphics& g, bool isHovered, bool isDown) {
    auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    const bool active = getToggleState();

    juce::Colour bg = theme::bgElevated;
    juce::Colour border = theme::borderSubtle;
    juce::Colour fg = theme::textPrimary;

    if (active) {
        bg = accent.withAlpha(0.92f);
        border = accent.brighter(0.35f);
        fg = juce::Colours::white;
    } else if (isDown) {
        bg = theme::bgHover.brighter(0.08f);
        border = accent.withAlpha(0.75f);
    } else if (isHovered) {
        bg = theme::bgHover;
        border = accent.withAlpha(0.55f);
        fg = juce::Colours::white;
    }

    if (active) {
        juce::ColourGradient grad(bg.brighter(0.12f), bounds.getTopLeft(),
                                  bg.darker(0.16f), bounds.getBottomLeft(), false);
        g.setGradientFill(grad);
    } else {
        g.setColour(bg);
    }
    g.fillRoundedRectangle(bounds, 5.5f);

    g.setColour(border);
    g.drawRoundedRectangle(bounds, 5.5f, active ? 1.25f : 1.0f);

    drawIcon(g, bounds.reduced(3.0f, 2.5f), fg, active);
}

TechniqueToolbar::TechniqueToolbar() {
    auto setup = [&](ScoreIconButton& b, std::function<void()> fn) {
        b.onClick = std::move(fn);
        addAndMakeVisible(b);
    };

    setup(dur1Btn,  [this]() { if (onDurationSelected) onDurationSelected(Duration::Whole); });
    setup(dur2Btn,  [this]() { if (onDurationSelected) onDurationSelected(Duration::Half); });
    setup(dur4Btn,  [this]() { if (onDurationSelected) onDurationSelected(Duration::Quarter); });
    setup(dur8Btn,  [this]() { if (onDurationSelected) onDurationSelected(Duration::Eighth); });
    setup(dur16Btn, [this]() { if (onDurationSelected) onDurationSelected(Duration::Sixteenth); });
    setup(dur32Btn, [this]() { if (onDurationSelected) onDurationSelected(Duration::ThirtySecond); });
    setup(dotBtn,   [this]() { if (onToggleDot) onToggleDot(); });
    setup(tripBtn,  [this]() { if (onToggleTriplet) onToggleTriplet(); });
    setup(restBtn,  [this]() { if (onToggleRest) onToggleRest(); });

    setup(bendBtn,      [this]() { if (onOpenBendDialog) onOpenBendDialog(); else if (onToggleTechnique) onToggleTechnique("bend"); });
    setup(hopoBtn,      [this]() { if (onToggleTechnique) onToggleTechnique("hopo"); });
    setup(slideBtn,     [this]() { if (onToggleTechnique) onToggleTechnique("slide"); });
    setup(pmBtn,        [this]() { if (onToggleTechnique) onToggleTechnique("pm"); });
    setup(deadBtn,      [this]() { if (onToggleTechnique) onToggleTechnique("dead"); });
    setup(vibBtn,       [this]() { if (onToggleTechnique) onToggleTechnique("vibrato"); });
    setup(harmBtn,      [this]() { if (onToggleTechnique) onToggleTechnique("harmonic"); });
    setup(letRingBtn,   [this]() { if (onToggleTechnique) onToggleTechnique("letring"); });
    setup(ghostBtn,     [this]() { if (onToggleTechnique) onToggleTechnique("ghost"); });
    setup(tieBtn,       [this]() { if (onToggleTechnique) onToggleTechnique("tie"); });

    setup(downstrumBtn, [this]() { if (onToggleDownstrum) onToggleDownstrum(); });
    setup(upstrumBtn,   [this]() { if (onToggleUpstrum) onToggleUpstrum(); });

    strumSpeedCombo.setWantsKeyboardFocus(false);
    strumSpeedCombo.addItem("1/128", 128);
    strumSpeedCombo.addItem("1/64",  64);
    strumSpeedCombo.addItem("1/32",  32);
    strumSpeedCombo.addItem("1/16",  16);
    strumSpeedCombo.addItem("1/8",   8);
    strumSpeedCombo.addItem("1/4",   4);
    strumSpeedCombo.setSelectedId(32, juce::dontSendNotification);
    strumSpeedCombo.onChange = [this]() {
        int id = strumSpeedCombo.getSelectedId();
        if (id >= 4 && onStrumDurationSelected)
            onStrumDurationSelected(id);
    };
    addAndMakeVisible(strumSpeedCombo);

    setup(chordBtn,     [this]() { if (onOpenChordDialog) onOpenChordDialog(); });
    setup(swingBtn,     [this]() { if (onOpenSwingDialog) onOpenSwingDialog(); });

    dynamicCombo.setWantsKeyboardFocus(false);
    dynamicCombo.addItem("ppp", 1);
    dynamicCombo.addItem("pp",  2);
    dynamicCombo.addItem("p",   3);
    dynamicCombo.addItem("mp",  4);
    dynamicCombo.addItem("mf",  5);
    dynamicCombo.addItem("f",   6);
    dynamicCombo.addItem("ff",  7);
    dynamicCombo.addItem("fff", 8);
    dynamicCombo.setSelectedId(5, juce::dontSendNotification);
    dynamicCombo.onChange = [this]() {
        int id = dynamicCombo.getSelectedId();
        if (id >= 1 && id <= 8 && onDynamicSelected)
            onDynamicSelected(static_cast<Dynamic>(id - 1));
    };
    addAndMakeVisible(dynamicCombo);

    setup(velLaneBtn, [this]() { if (onToggleVelocityLane) onToggleVelocityLane(); });
    velLaneBtn.setToggleState(true, juce::dontSendNotification);

    setup(insBeatBtn, [this]() { if (onInsertBeat) onInsertBeat(); });
    setup(delBeatBtn, [this]() { if (onDeleteBeat) onDeleteBeat(); });
    setup(addBarBtn,  [this]() { if (onAppendMeasure) onAppendMeasure(); });

    applyLanguage();
}

void TechniqueToolbar::applyLanguage() {
    dur1Btn.setTooltip(i18n::tr("Whole Note (1/1)  [+ shorten / - lengthen]", "Birlik Nota (1/1)  [+ kısalt / - uzat]"));
    dur2Btn.setTooltip(i18n::tr("Half Note (1/2)  [+ shorten / - lengthen]", "İkilik Nota (1/2)  [+ kısalt / - uzat]"));
    dur4Btn.setTooltip(i18n::tr("Quarter Note (1/4)  [+ shorten / - lengthen]", "Dörtlük Nota (1/4)  [+ kısalt / - uzat]"));
    dur8Btn.setTooltip(i18n::tr("Eighth Note (1/8)  [+ shorten / - lengthen]", "Sekizlik Nota (1/8)  [+ kısalt / - uzat]"));
    dur16Btn.setTooltip(i18n::tr("16th Note (1/16)  [+ shorten / - lengthen]", "On Altılık Nota (1/16)  [+ kısalt / - uzat]"));
    dur32Btn.setTooltip(i18n::tr("32nd Note (1/32)  [+ shorten / - lengthen]", "Otuz İkilik Nota (1/32)  [+ kısalt / - uzat]"));
    dotBtn.setTooltip(i18n::tr("Dotted Note  [.]", "Noktalı Nota  [.]"));
    tripBtn.setTooltip(i18n::tr("Triplet (3:2)  [/]", "Üçleme (3:2)  [/]"));
    restBtn.setTooltip(i18n::tr("Toggle Rest  [R]", "Sus (Rest)  [R]"));

    bendBtn.setTooltip(i18n::tr("Bend & Pitch Curve Editor (VST / MPE)  [B]  |  Remove: [Shift+B]",
                                "Bend & Perde Eğrisi Düzenleyici (VST / MPE)  [B]  |  Kaldır: [Shift+B]"));
    hopoBtn.setTooltip(i18n::tr("Hammer-On / Pull-Off  [H]", "Hammer-On / Pull-Off  [H]"));
    slideBtn.setTooltip(i18n::tr("Slide  [S]", "Slide (Kaydırma)  [S]"));
    pmBtn.setTooltip(i18n::tr("Palm Mute (P.M.)  [P]", "Palm Mute (P.M.)  [P]"));
    deadBtn.setTooltip(i18n::tr("Dead Note (X)  [X]", "Dead Note / Susturulmuş Nota (X)  [X]"));
    vibBtn.setTooltip(i18n::tr("Vibrato (~)  [V]", "Vibrato (~)  [V]"));
    harmBtn.setTooltip(i18n::tr("Harmonic (Natural / Pinch Squeal)  [F / N]", "Harmonik (Doğal / Pinch Squeal)  [F / N]"));
    letRingBtn.setTooltip(i18n::tr("Let Ring  [I]", "Let Ring (Tınıyı Uzat)  [I]"));
    ghostBtn.setTooltip(i18n::tr("Ghost Note  [O / G]", "Ghost Note (Hayalet Nota)  [O / G]"));
    tieBtn.setTooltip(i18n::tr("Tie Note  [L]", "Tie (Nota Bağı)  [L]"));

    downstrumBtn.setTooltip(i18n::tr("Downstrum (Low E -> High e)  [D]", "Downstrum (Kalın E -> İnce e)  [D]"));
    upstrumBtn.setTooltip(i18n::tr("Upstrum (High e -> Low E)  [U]", "Upstrum (İnce e -> Kalın E)  [U]"));
    strumSpeedCombo.setTooltip(i18n::tr("Strum / Brush Duration (1/128 fast -> 1/4 slow arpeggiated sweep)",
                                        "Strum Süresi (1/128 hızlı -> 1/4 yavaş yayvan tarama)"));
    chordBtn.setTooltip(i18n::tr("Chord Diagram & Voicings  [A]", "Akor Diyagramı ve Pozisyonları  [A]"));
    swingBtn.setTooltip(i18n::tr("Swing Feel & Groove (Selected Notes / Measures)  [Ctrl+Shift+W]",
                                 "Swing / Groove Modülü (Seçili Notalar / Ölçüler)  [Ctrl+Shift+W]"));
    dynamicCombo.setTooltip(i18n::tr("Note Dynamic / Velocity (ppp - fff)", "Nota Dinamiği / Velocity (ppp - fff)"));
    velLaneBtn.setTooltip(i18n::tr("Toggle Inline Velocity Lane below Staff  [Ctrl+Shift+L]",
                                   "Porte Altı Velocity Düzenleyici Şeridini Aç/Kapat  [Ctrl+Shift+L]"));

    insBeatBtn.setTooltip(i18n::tr("Insert Beat  [Insert]", "Yeni Vuruş Ekle  [Insert]"));
    delBeatBtn.setTooltip(i18n::tr("Delete Beat  [Ctrl+Backspace]", "Vuruşu Sil  [Ctrl+Backspace]"));
    addBarBtn.setTooltip(i18n::tr("Append New Measure", "Sona Yeni Ölçü Ekle"));
}

void TechniqueToolbar::syncFromBeat(const Beat* beat, const Note* note, bool measureHasSwing) {
    auto setHl = [](ScoreIconButton& b, bool active) {
        if (b.getToggleState() != active)
            b.setToggleState(active, juce::dontSendNotification);
    };

    if (beat) {
        setHl(dur1Btn,  beat->duration == Duration::Whole);
        setHl(dur2Btn,  beat->duration == Duration::Half);
        setHl(dur4Btn,  beat->duration == Duration::Quarter);
        setHl(dur8Btn,  beat->duration == Duration::Eighth);
        setHl(dur16Btn, beat->duration == Duration::Sixteenth);
        setHl(dur32Btn, beat->duration == Duration::ThirtySecond);
        setHl(dotBtn,   beat->isDotted);
        setHl(tripBtn,  beat->tupletNumerator == 3);
        setHl(restBtn,  beat->isRest);
        setHl(downstrumBtn, beat->downstroke);
        setHl(upstrumBtn,   beat->upstroke);
        setHl(chordBtn,     beat->chordName.isNotEmpty() || !beat->chordDiagramFrets.empty());
        int sd = beat->strumDuration;
        if (sd == 128 || sd == 64 || sd == 32 || sd == 16 || sd == 8 || sd == 4)
            strumSpeedCombo.setSelectedId(sd, juce::dontSendNotification);
        else
            strumSpeedCombo.setSelectedId(32, juce::dontSendNotification);
    } else {
        setHl(downstrumBtn, false);
        setHl(upstrumBtn,   false);
        setHl(chordBtn,     false);
    }

    setHl(bendBtn,    note && note->bendType != BendType::None);
    setHl(hopoBtn,    note && note->isHammerOnPullOff);
    setHl(slideBtn,   note && note->slideType != SlideType::None);
    setHl(pmBtn,      note && note->isPalmMute);
    setHl(deadBtn,    note && note->isDead);
    setHl(vibBtn,     note && note->isVibrato);
    setHl(harmBtn,    note && note->harmonicType != HarmonicType::None);
    setHl(letRingBtn, note && note->isLetRing);
    setHl(ghostBtn,   note && note->isGhost);
    setHl(tieBtn,     note && note->isTied);
    setHl(swingBtn,   measureHasSwing || (note && std::abs(note->swingShiftQuarters) > 0.001f));

    if (note)
        dynamicCombo.setSelectedId(static_cast<int>(note->dynamic) + 1, juce::dontSendNotification);
}

void TechniqueToolbar::setVelocityLaneVisible(bool visible) {
    if (velLaneBtn.getToggleState() != visible)
        velLaneBtn.setToggleState(visible, juce::dontSendNotification);
}

void TechniqueToolbar::paint(juce::Graphics& g) {
    g.fillAll(theme::bgPanel.darker(0.06f));
    g.setColour(theme::borderSubtle);
    g.drawLine(0.0f, static_cast<float>(getHeight() - 1), static_cast<float>(getWidth()), static_cast<float>(getHeight() - 1), 1.0f);

    // Draw subtle vertical group separators
    g.setColour(theme::borderSubtle.brighter(0.10f));
    for (float dx : dividerXs)
        g.drawLine(dx, 8.0f, dx, static_cast<float>(getHeight() - 8), 1.0f);
}

void TechniqueToolbar::resized() {
    dividerXs.clear();
    auto r = getLocalBounds().reduced(8, 5);
    const bool compact = (getWidth() < 1120);
    const int iconW = compact ? 26 : 31;
    const int wideIconW = compact ? 29 : 34;
    const int gap = compact ? 2 : 3;

    auto place = [&](juce::Component& c, int w) {
        if (r.getWidth() >= w) {
            c.setVisible(true);
            c.setBounds(r.removeFromLeft(w));
            r.removeFromLeft(gap);
        } else {
            c.setVisible(false);
        }
    };

    auto addSeparator = [&]() {
        if (r.getWidth() >= 8) {
            r.removeFromLeft(compact ? 1 : 3);
            dividerXs.push_back(static_cast<float>(r.getX()) + 1.5f);
            r.removeFromLeft(compact ? 4 : 6);
        }
    };

    // Group 1: Durations, Dot, Triplet, Rest
    place(dur1Btn,  iconW);
    place(dur2Btn,  iconW);
    place(dur4Btn,  iconW);
    place(dur8Btn,  iconW);
    place(dur16Btn, iconW);
    place(dur32Btn, iconW);
    place(dotBtn,   iconW);
    place(tripBtn,  iconW);
    place(restBtn,  iconW);
    addSeparator();

    // Group 2: Guitar Articulations & Techniques
    place(bendBtn,    iconW);
    place(hopoBtn,    wideIconW);
    place(slideBtn,   iconW);
    place(pmBtn,      wideIconW);
    place(deadBtn,    iconW);
    place(vibBtn,     iconW);
    place(harmBtn,    iconW);
    place(letRingBtn, iconW);
    place(ghostBtn,   iconW);
    place(tieBtn,     iconW);
    addSeparator();

    // Group 3: Strumming (Down / Up + Note Duration Speed), Chords & Swing Feel
    place(downstrumBtn, iconW);
    place(upstrumBtn,   iconW);
    place(strumSpeedCombo, compact ? 54 : 64);
    place(chordBtn,     iconW);
    place(swingBtn,     iconW);
    addSeparator();

    // Group 4: Dynamics, Velocity Lane & Beat/Measure Edit
    place(dynamicCombo, compact ? 48 : 54);
    place(velLaneBtn, iconW);
    r.removeFromLeft(compact ? 1 : 2);
    place(insBeatBtn, iconW);
    place(delBeatBtn, iconW);
    place(addBarBtn,  iconW);
}

} // namespace notate
