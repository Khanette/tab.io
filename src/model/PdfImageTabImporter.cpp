#include "PdfImageTabImporter.h"
#include <cmath>
#include <queue>
#include <numeric>
#include <algorithm>
#include <set>

namespace notate {

namespace {

constexpr int kTplW = 16;
constexpr int kTplH = 20;

struct GlyphTemplate {
    char ch = '0';
    std::array<float, kTplW * kTplH> pixels {};
    float mean = 0.0f;
    float norm = 1.0f;
    int holes = 0;
    float aspect = 0.7f;
};

struct HLine {
    int y = 0;
    int thickness = 1;
    int xLeft = 0;
    int xRight = 0;
};

struct StaffGroup {
    std::vector<HLine> lines;
    float spacing = 0.0f;
};

int countBinaryHoles(const std::vector<uint8_t>& bin, int w, int h) {
    int pw = w + 2;
    int ph = h + 2;
    std::vector<uint8_t> vis(static_cast<size_t>(pw * ph), 0);

    auto at = [&](int x, int y) -> uint8_t {
        if (x <= 0 || y <= 0 || x >= pw - 1 || y >= ph - 1) return 0;
        return bin[static_cast<size_t>((y - 1) * w + (x - 1))];
    };

    std::queue<std::pair<int, int>> q;
    q.push({ 0, 0 });
    vis[0] = 1;
    const int dx[4] = { 1, -1, 0, 0 };
    const int dy[4] = { 0, 0, 1, -1 };

    while (!q.empty()) {
        auto [cx, cy] = q.front();
        q.pop();
        for (int k = 0; k < 4; ++k) {
            int nx = cx + dx[k], ny = cy + dy[k];
            if (nx >= 0 && ny >= 0 && nx < pw && ny < ph) {
                size_t idx = static_cast<size_t>(ny * pw + nx);
                if (!vis[idx] && at(nx, ny) == 0) {
                    vis[idx] = 1;
                    q.push({ nx, ny });
                }
            }
        }
    }

    int holes = 0;
    for (int y = 1; y < ph - 1; ++y) {
        for (int x = 1; x < pw - 1; ++x) {
            size_t idx = static_cast<size_t>(y * pw + x);
            if (!vis[idx] && at(x, y) == 0) {
                int area = 0;
                q.push({ x, y });
                vis[idx] = 1;
                while (!q.empty()) {
                    auto [cx, cy] = q.front();
                    q.pop();
                    ++area;
                    for (int k = 0; k < 4; ++k) {
                        int nx = cx + dx[k], ny = cy + dy[k];
                        if (nx >= 0 && ny >= 0 && nx < pw && ny < ph) {
                            size_t nidx = static_cast<size_t>(ny * pw + nx);
                            if (!vis[nidx] && at(nx, ny) == 0) {
                                vis[nidx] = 1;
                                q.push({ nx, ny });
                            }
                        }
                    }
                }
                if (area >= 3)
                    ++holes;
            }
        }
    }
    return holes;
}

std::array<float, kTplW * kTplH> resizeBinaryToTemplate(const std::vector<uint8_t>& bin, int w, int h) {
    std::array<float, kTplW * kTplH> out {};
    for (int ty = 0; ty < kTplH; ++ty) {
        float sy0 = static_cast<float>(ty) * static_cast<float>(h) / kTplH;
        float sy1 = static_cast<float>(ty + 1) * static_cast<float>(h) / kTplH;
        int y0 = std::clamp(static_cast<int>(std::floor(sy0)), 0, h - 1);
        int y1 = std::clamp(static_cast<int>(std::ceil(sy1)), y0 + 1, h);

        for (int tx = 0; tx < kTplW; ++tx) {
            float sx0 = static_cast<float>(tx) * static_cast<float>(w) / kTplW;
            float sx1 = static_cast<float>(tx + 1) * static_cast<float>(w) / kTplW;
            int x0 = std::clamp(static_cast<int>(std::floor(sx0)), 0, w - 1);
            int x1 = std::clamp(static_cast<int>(std::ceil(sx1)), x0 + 1, w);

            float sum = 0.0f;
            int cnt = 0;
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    sum += static_cast<float>(bin[static_cast<size_t>(y * w + x)]);
                    ++cnt;
                }
            }
            out[static_cast<size_t>(ty * kTplW + tx)] = cnt > 0 ? (sum / static_cast<float>(cnt)) : 0.0f;
        }
    }
    return out;
}

const std::vector<GlyphTemplate>& getDigitTemplates() {
    static std::vector<GlyphTemplate> templates;
    if (!templates.empty())
        return templates;

    const char* glyphs = "0123456789X";
    const char* fontNames[] = { "Arial", "Segoe UI", "Verdana", "Consolas", "Times New Roman" };
    const int styles[] = { juce::Font::bold, juce::Font::plain };

    for (const char* fname : fontNames) {
        for (int style : styles) {
            juce::Font font(fname, 28.0f, style);
            for (int gi = 0; glyphs[gi] != '\0'; ++gi) {
                char c = glyphs[gi];
                juce::Image img(juce::Image::ARGB, 48, 48, true);
                {
                    juce::Graphics g(img);
                    g.fillAll(juce::Colours::black);
                    g.setColour(juce::Colours::white);
                    g.setFont(font);
                    g.drawText(juce::String::charToString(static_cast<juce::juce_wchar>(c)),
                               0, 0, 48, 48, juce::Justification::centred, false);
                }

                int minX = 48, minY = 48, maxX = -1, maxY = -1;
                juce::Image::BitmapData bd(img, juce::Image::BitmapData::readOnly);
                for (int y = 0; y < 48; ++y) {
                    for (int x = 0; x < 48; ++x) {
                        if (bd.getPixelColour(x, y).getRed() > 90) {
                            minX = std::min(minX, x);
                            maxX = std::max(maxX, x);
                            minY = std::min(minY, y);
                            maxY = std::max(maxY, y);
                        }
                    }
                }
                if (maxX < minX || maxY < minY) continue;

                int cw = maxX - minX + 1;
                int ch = maxY - minY + 1;
                std::vector<uint8_t> crop(static_cast<size_t>(cw * ch), 0);
                for (int y = 0; y < ch; ++y)
                    for (int x = 0; x < cw; ++x)
                        crop[static_cast<size_t>(y * cw + x)] = (bd.getPixelColour(minX + x, minY + y).getRed() > 90) ? 1 : 0;

                GlyphTemplate tpl;
                tpl.ch = c;
                tpl.aspect = static_cast<float>(cw) / static_cast<float>(std::max(1, ch));
                tpl.holes = countBinaryHoles(crop, cw, ch);
                tpl.pixels = resizeBinaryToTemplate(crop, cw, ch);

                float sum = 0.0f;
                for (float v : tpl.pixels) sum += v;
                tpl.mean = sum / static_cast<float>(kTplW * kTplH);
                float sq = 0.0f;
                for (float v : tpl.pixels) {
                    float d = v - tpl.mean;
                    sq += d * d;
                }
                tpl.norm = std::max(1e-4f, std::sqrt(sq));
                templates.push_back(tpl);
            }
        }
    }
    return templates;
}

std::pair<char, float> classifyDigitCrop(const std::vector<uint8_t>& crop, int w, int h) {
    if (w <= 0 || h <= 0) return { '?', 0.0f };

    float aspect = static_cast<float>(w) / static_cast<float>(h);
    if (aspect < 0.34f)
        return { '1', 0.90f };

    auto vec = resizeBinaryToTemplate(crop, w, h);
    int holes = countBinaryHoles(crop, w, h);

    float sum = 0.0f;
    for (float v : vec) sum += v;
    float mean = sum / static_cast<float>(kTplW * kTplH);
    float sq = 0.0f;
    for (float v : vec) {
        float d = v - mean;
        sq += d * d;
    }
    float norm = std::max(1e-4f, std::sqrt(sq));

    const auto& tpls = getDigitTemplates();
    char bestChar = '?';
    float bestScore = -1e9f;

    for (const auto& t : tpls) {
        float dot = 0.0f;
        float inter = 0.0f, uni = 0.0f;
        for (size_t i = 0; i < vec.size(); ++i) {
            dot += (vec[i] - mean) * (t.pixels[i] - t.mean);
            inter += std::min(vec[i], t.pixels[i]);
            uni += std::max(vec[i], t.pixels[i]);
        }
        float ncc = dot / (norm * t.norm);
        float iou = uni > 1e-4f ? (inter / uni) : 0.0f;
        float score = 0.65f * ncc + 0.35f * iou;

        if (holes == t.holes) score += 0.08f;
        else if (std::abs(holes - t.holes) >= 2) score -= 0.14f;
        else score -= 0.04f;

        float aspectDiff = std::abs(aspect - t.aspect);
        if (aspectDiff > 0.35f) score -= 0.12f;

        if (score > bestScore) {
            bestScore = score;
            bestChar = t.ch;
        }
    }

    return { bestChar, std::clamp(bestScore, 0.0f, 1.0f) };
}

Duration quantizeBeatSpan(double spanQuarters, bool& outDotted) {
    outDotted = false;
    struct Cand { Duration d; bool dot; double q; };
    static const Cand cands[] = {
        { Duration::Whole, false, 4.0 },
        { Duration::Half, true, 3.0 },
        { Duration::Half, false, 2.0 },
        { Duration::Quarter, true, 1.5 },
        { Duration::Quarter, false, 1.0 },
        { Duration::Eighth, true, 0.75 },
        { Duration::Eighth, false, 0.5 },
        { Duration::Sixteenth, false, 0.25 }
    };
    double bestErr = 1e9;
    Duration best = Duration::Quarter;
    for (const auto& c : cands) {
        double err = std::abs(spanQuarters - c.q);
        if (err < bestErr) {
            bestErr = err;
            best = c.d;
            outDotted = c.dot;
        }
    }
    return best;
}

// Shared preprocessing: resize to ideal resolution, grayscale, auto dark-mode invert, binarize, detect staves
void preprocessAndDetectStaves(const juce::Image& pageImage,
                               float thresholdBias,
                               int& outW, int& outH,
                               float& outScaleBackX, float& outScaleBackY,
                               std::vector<uint8_t>& outBin,
                               std::vector<StaffGroup>& outGroups) {
    juce::Image workImg = pageImage;
    if (workImg.getWidth() < 1100) {
        float sc = 1600.0f / static_cast<float>(std::max(1, workImg.getWidth()));
        workImg = workImg.rescaled(static_cast<int>(workImg.getWidth() * sc),
                                   static_cast<int>(workImg.getHeight() * sc),
                                   juce::Graphics::highResamplingQuality);
    } else if (workImg.getWidth() > 2600) {
        float sc = 2200.0f / static_cast<float>(workImg.getWidth());
        workImg = workImg.rescaled(static_cast<int>(workImg.getWidth() * sc),
                                   static_cast<int>(workImg.getHeight() * sc),
                                   juce::Graphics::highResamplingQuality);
    }

    outW = workImg.getWidth();
    outH = workImg.getHeight();
    outScaleBackX = static_cast<float>(pageImage.getWidth()) / static_cast<float>(outW);
    outScaleBackY = static_cast<float>(pageImage.getHeight()) / static_cast<float>(outH);

    std::vector<uint8_t> gray(static_cast<size_t>(outW * outH), 255);
    double sumLum = 0.0;
    {
        juce::Image argb = workImg.convertedToFormat(juce::Image::ARGB);
        juce::Image::BitmapData bd(argb, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < outH; ++y) {
            for (int x = 0; x < outW; ++x) {
                auto col = bd.getPixelColour(x, y);
                uint8_t lum = static_cast<uint8_t>(std::round(0.299f * col.getRed() + 0.587f * col.getGreen() + 0.114f * col.getBlue()));
                gray[static_cast<size_t>(y * outW + x)] = lum;
                sumLum += lum;
            }
        }
    }

    double meanLum = sumLum / static_cast<double>(std::max(1, outW * outH));
    if (meanLum < 120.0) {
        for (auto& p : gray) p = static_cast<uint8_t>(255 - p);
        meanLum = 255.0 - meanLum;
    }

    int inkThresh = std::clamp(static_cast<int>(meanLum * 0.78 + thresholdBias * 140.0), 40, 235);
    outBin.assign(static_cast<size_t>(outW * outH), 0);
    for (size_t i = 0; i < gray.size(); ++i)
        outBin[i] = (gray[i] < inkThresh) ? 1 : 0;

    std::vector<int> rowCounts(static_cast<size_t>(outH), 0);
    for (int y = 0; y < outH; ++y) {
        int c = 0;
        const uint8_t* row = &outBin[static_cast<size_t>(y * outW)];
        for (int x = 0; x < outW; ++x) c += row[x];
        rowCounts[static_cast<size_t>(y)] = c;
    }

    int lineMinPixels = static_cast<int>(outW * 0.32f);
    std::vector<HLine> hLines;

    for (int y = 2; y < outH - 2; ++y) {
        if (rowCounts[static_cast<size_t>(y)] >= lineMinPixels) {
            int yStart = y;
            while (y + 1 < outH - 2 && rowCounts[static_cast<size_t>(y + 1)] >= lineMinPixels)
                ++y;
            int thick = y - yStart + 1;
            if (thick <= 8) {
                int yMid = (yStart + y) / 2;
                int xL = 0, xR = outW - 1;
                const uint8_t* row = &outBin[static_cast<size_t>(yMid * outW)];
                while (xL < outW && row[xL] == 0) ++xL;
                while (xR > xL && row[xR] == 0) --xR;
                if (xR - xL >= lineMinPixels)
                    hLines.push_back({ yMid, thick, xL, xR });
            }
        }
    }

    outGroups.clear();
    size_t idx = 0;
    while (idx < hLines.size()) {
        StaffGroup g;
        g.lines.push_back(hLines[idx]);
        size_t j = idx + 1;
        float refSp = -1.0f;
        while (j < hLines.size()) {
            float gap = static_cast<float>(hLines[j].y - g.lines.back().y);
            if (gap < 6.0f || gap > 68.0f) break;
            if (refSp < 0.0f) {
                refSp = gap;
                g.lines.push_back(hLines[j]);
                ++j;
            } else if (std::abs(gap - refSp) <= std::max(3.5f, refSp * 0.24f)) {
                g.lines.push_back(hLines[j]);
                ++j;
            } else {
                break;
            }
        }
        if (g.lines.size() >= 4) {
            g.spacing = (g.lines.back().y - g.lines.front().y) / static_cast<float>(g.lines.size() - 1);
            outGroups.push_back(std::move(g));
            idx = j;
        } else {
            ++idx;
        }
    }
}

// Convert diatonic staff step (0 = bottom line of 5-line staff) to MIDI note number
int diatonicStepToMidi(int relStepFromBottomLine,
                       PdfImageTabImporter::SheetClef clef,
                       int keySigFifths,
                       int inlineAccidental) {
    // Base diatonic index where C0 = 0, D0 = 1, E0 = 2, F0 = 3, G0 = 4, A0 = 5, B0 = 6
    // Treble bottom line = E4 (octave 4, letter 2 -> 4*7 + 2 = 30)
    // Bass bottom line   = G2 (octave 2, letter 4 -> 2*7 + 4 = 18)
    int baseDiatonic = (clef == PdfImageTabImporter::SheetClef::BassClef) ? 18 : 30;
    int absDiatonic = baseDiatonic + relStepFromBottomLine;

    int octave = static_cast<int>(std::floor(static_cast<double>(absDiatonic) / 7.0));
    int letter = ((absDiatonic % 7) + 7) % 7; // 0=C, 1=D, 2=E, 3=F, 4=G, 5=A, 6=B

    static const int naturalSemis[7] = { 0, 2, 4, 5, 7, 9, 11 };
    int semi = naturalSemis[letter];

    // Apply Key Signature accidentals unless overridden by inline accidental
    if (inlineAccidental != 0) {
        semi += inlineAccidental;
    } else if (keySigFifths > 0) {
        // Sharps order: F(3), C(0), G(4), D(1), A(5), E(2), B(6)
        static const int sharpOrder[7] = { 3, 0, 4, 1, 5, 2, 6 };
        for (int i = 0; i < std::min(7, keySigFifths); ++i)
            if (letter == sharpOrder[i]) { semi += 1; break; }
    } else if (keySigFifths < 0) {
        // Flats order: B(6), E(2), A(5), D(1), G(4), C(0), F(3)
        static const int flatOrder[7] = { 6, 2, 5, 1, 4, 0, 3 };
        for (int i = 0; i < std::min(7, -keySigFifths); ++i)
            if (letter == flatOrder[i]) { semi -= 1; break; }
    }

    int midi = (octave + 1) * 12 + semi; // C4 (octave=4, semi=0) = 60

    // Guitar Treble Clef sounds 1 octave lower than written (8vb)
    if (clef == PdfImageTabImporter::SheetClef::GuitarTreble8vb)
        midi -= 12;

    return std::clamp(midi, 20, 108);
}

// Ergonomic guitar/bass fretboard fingering optimizer for a chord or single note!
std::vector<std::pair<int, int>> assignChordToFretboard(const Track& track,
                                                        const std::vector<int>& midiPitches,
                                                        int& handFret) {
    std::vector<std::pair<int, int>> result;
    if (midiPitches.empty() || track.stringTuning.empty())
        return result;

    int numStrings = track.getStringCount();
    int lowestOpen = track.stringTuning.back() + track.capo;
    int highestPossible = track.stringTuning.front() + track.capo + track.fretCount;

    // Sort pitches high-to-low so highest pitch prefers higher strings (smaller stringIndex)
    std::vector<int> pitches = midiPitches;
    std::sort(pitches.begin(), pitches.end(), std::greater<int>());
    // Deduplicate identical pitches
    pitches.erase(std::unique(pitches.begin(), pitches.end()), pitches.end());

    // Fold any out-of-range pitches into playable guitar/bass range
    for (int& p : pitches) {
        while (p < lowestOpen) p += 12;
        while (p > highestPossible) p -= 12;
    }

    std::set<int> usedStrings;
    std::vector<int> chosenFrets;

    for (int pitch : pitches) {
        int bestStr = -1;
        int bestFret = 0;
        float bestCost = 1e9f;

        for (int s = 0; s < numStrings; ++s) {
            if (usedStrings.count(s) > 0) continue;
            int fret = pitch - (track.stringTuning[static_cast<size_t>(s)] + track.capo);
            if (fret < 0 || fret > track.fretCount) continue;

            // Cost function: prefer comfortable hand position, open strings in open pos, and tight chord stretch
            float cost = 0.0f;
            if (fret == 0) {
                cost += (handFret <= 4) ? 0.5f : 3.5f;
            } else {
                cost += std::abs(static_cast<float>(fret - handFret)) * 1.6f;
            }
            // Mild preference for frets 0..12 over very high frets 15..24
            if (fret > 12) cost += static_cast<float>(fret - 12) * 1.4f;
            if (fret > 17) cost += 6.0f;

            // Chord span penalty against already-chosen notes in this chord
            for (int cf : chosenFrets) {
                if (cf > 0 && fret > 0) {
                    int span = std::abs(fret - cf);
                    if (span > 4) cost += static_cast<float>(span - 4) * 9.0f;
                    else cost += static_cast<float>(span) * 0.7f;
                }
            }

            if (cost < bestCost) {
                bestCost = cost;
                bestStr = s;
                bestFret = fret;
            }
        }

        if (bestStr >= 0) {
            usedStrings.insert(bestStr);
            if (bestFret > 0) chosenFrets.push_back(bestFret);
            result.push_back({ bestStr, bestFret });
        }
    }

    // Smoothly update virtual left-hand position
    if (!chosenFrets.empty()) {
        int sumF = 0;
        for (int f : chosenFrets) sumF += f;
        int avgF = sumF / static_cast<int>(chosenFrets.size());
        handFret = std::clamp(static_cast<int>(std::round(handFret * 0.35f + avgF * 0.65f)), 1, 15);
    }

    return result;
}

} // namespace

bool PdfImageTabImporter::renderPdfPages(const juce::File& pdfFile,
                                         int startPage,
                                         int endPage,
                                         std::vector<juce::Image>& outImages,
                                         int& outTotalPages,
                                         juce::String& errorOut) {
    outImages.clear();
    outTotalPages = 0;

    if (!pdfFile.existsAsFile()) {
        errorOut = "PDF dosyasi bulunamadi.";
        return false;
    }

    auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                       .getChildFile("notate_pdf_" + juce::String(juce::Time::currentTimeMillis()));
    tempDir.createDirectory();

    auto scriptFile = tempDir.getChildFile("render_pdf.ps1");
    auto countFile = tempDir.getChildFile("page_count.txt");

    // Clean WinRT Windows.Data.Pdf renderer (uses LoadFromStreamAsync so ANY Windows path works!)
    juce::String ps;
    ps << "$ErrorActionPreference = 'Stop'\n";
    ps << "Add-Type -AssemblyName System.Runtime.WindowsRuntime\n";
    ps << "[Windows.Data.Pdf.PdfDocument, Windows.Data.Pdf, ContentType=WindowsRuntime] | Out-Null\n";
    ps << "[Windows.Data.Pdf.PdfPageRenderOptions, Windows.Data.Pdf, ContentType=WindowsRuntime] | Out-Null\n";
    ps << "[Windows.Storage.Streams.InMemoryRandomAccessStream, Windows.Storage.Streams, ContentType=WindowsRuntime] | Out-Null\n";
    ps << "[Windows.Storage.Streams.DataWriter, Windows.Storage.Streams, ContentType=WindowsRuntime] | Out-Null\n";
    ps << "[Windows.Storage.Streams.DataReader, Windows.Storage.Streams, ContentType=WindowsRuntime] | Out-Null\n";
    ps << "$asTaskGeneric = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]\n";
    ps << "$asTaskAction = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncAction' })[0]\n";
    ps << "function AwaitOp($op, $type) { $t = $asTaskGeneric.MakeGenericMethod($type).Invoke($null, @($op)); $t.Wait(); return $t.Result }\n";
    ps << "function AwaitAct($act) { $t = $asTaskAction.Invoke($null, @($act)); $t.Wait() }\n";
    ps << "$pdfPath = '" << pdfFile.getFullPathName().replace("'", "''") << "'\n";
    ps << "$outDir = '" << tempDir.getFullPathName().replace("'", "''") << "'\n";
    ps << "$pdfBytes = [System.IO.File]::ReadAllBytes($pdfPath)\n";
    ps << "$inStream = New-Object Windows.Storage.Streams.InMemoryRandomAccessStream\n";
    ps << "$writer = New-Object Windows.Storage.Streams.DataWriter($inStream.GetOutputStreamAt(0))\n";
    ps << "$writer.WriteBytes($pdfBytes)\n";
    ps << "$null = AwaitOp ($writer.StoreAsync()) ([uint32])\n";
    ps << "$writer.DetachStream() | Out-Null; $writer.Dispose()\n";
    ps << "$inStream.Seek(0)\n";
    ps << "$doc = AwaitOp ([Windows.Data.Pdf.PdfDocument]::LoadFromStreamAsync($inStream)) ([Windows.Data.Pdf.PdfDocument])\n";
    ps << "$total = [int]$doc.PageCount\n";
    ps << "Set-Content -Path (Join-Path $outDir 'page_count.txt') -Value $total\n";
    ps << "$pStart = [Math]::Max(1, " << std::max(1, startPage) << ")\n";
    ps << "$pEnd = [Math]::Min($total, " << std::max(startPage, endPage) << ")\n";
    ps << "for ($p = $pStart; $p -le $pEnd; $p++) {\n";
    ps << "  $page = $doc.GetPage([uint32]($p - 1))\n";
    ps << "  $opts = New-Object Windows.Data.Pdf.PdfPageRenderOptions\n";
    ps << "  $scale = [Math]::Max(2.0, 2100.0 / [Math]::Max(100.0, $page.Size.Width))\n";
    ps << "  $opts.DestinationWidth = [uint32]([Math]::Min(2800, [Math]::Round($page.Size.Width * $scale)))\n";
    ps << "  $opts.DestinationHeight = [uint32]([Math]::Min(3800, [Math]::Round($page.Size.Height * $scale)))\n";
    ps << "  $stream = New-Object Windows.Storage.Streams.InMemoryRandomAccessStream\n";
    ps << "  AwaitAct ($page.RenderToStreamAsync($stream, $opts))\n";
    ps << "  $size = [uint32]$stream.Size\n";
    ps << "  $reader = New-Object Windows.Storage.Streams.DataReader($stream.GetInputStreamAt(0))\n";
    ps << "  $null = AwaitOp ($reader.LoadAsync($size)) ([uint32])\n";
    ps << "  $bytes = New-Object byte[] $size\n";
    ps << "  $reader.ReadBytes($bytes)\n";
    ps << "  [System.IO.File]::WriteAllBytes((Join-Path $outDir ('page_' + $p + '.png')), $bytes)\n";
    ps << "  $reader.Dispose(); $stream.Dispose(); $page.Dispose()\n";
    ps << "}\n";

    scriptFile.replaceWithText(ps);

    juce::StringArray args;
    args.add("powershell.exe");
    args.add("-NoProfile");
    args.add("-ExecutionPolicy");
    args.add("Bypass");
    args.add("-WindowStyle");
    args.add("Hidden");
    args.add("-File");
    args.add(scriptFile.getFullPathName());

    juce::ChildProcess proc;
    if (!proc.start(args)) {
        tempDir.deleteRecursively();
        errorOut = "Windows PDF isleyici baslatilamadi.";
        return false;
    }

    auto output = proc.readAllProcessOutput();
    proc.waitForProcessToFinish(30000);

    if (countFile.existsAsFile())
        outTotalPages = countFile.loadFileAsString().trim().getIntValue();

    int pStart = std::max(1, startPage);
    int pEnd = (outTotalPages > 0) ? std::min(outTotalPages, std::max(startPage, endPage)) : std::max(startPage, endPage);
    for (int p = pStart; p <= pEnd; ++p) {
        auto pngFile = tempDir.getChildFile("page_" + juce::String(p) + ".png");
        if (pngFile.existsAsFile()) {
            auto img = juce::ImageFileFormat::loadFrom(pngFile);
            if (img.isValid())
                outImages.push_back(img);
        }
    }

    tempDir.deleteRecursively();

    if (outImages.empty()) {
        errorOut = "PDF sayfalari goruntuye donusturulemedi. " + output.substring(0, 220);
        return false;
    }
    return true;
}

void PdfImageTabImporter::recognizeTabPageOffline(const juce::Image& pageImage,
                                                  const Options& opts,
                                                  int& detectedStringCount,
                                                  std::vector<Measure>& outMeasures,
                                                  PageOverlay& outOverlay) {
    if (!pageImage.isValid()) return;

    int W = 0, H = 0;
    float scaleBackX = 1.0f, scaleBackY = 1.0f;
    std::vector<uint8_t> bin;
    std::vector<StaffGroup> groups;
    preprocessAndDetectStaves(pageImage, opts.thresholdBias, W, H, scaleBackX, scaleBackY, bin, groups);

    std::vector<StaffGroup> tabStaves;
    for (const auto& g : groups) {
        int n = static_cast<int>(g.lines.size());
        if (opts.expectedStrings > 0) {
            if (n == opts.expectedStrings)
                tabStaves.push_back(g);
        } else {
            if (n == 6 || n == 4 || n == 7)
                tabStaves.push_back(g);
        }
    }

    if (tabStaves.empty())
        return;

    detectedStringCount = static_cast<int>(tabStaves.front().lines.size());

    for (const auto& staff : tabStaves) {
        int numStr = static_cast<int>(staff.lines.size());
        if (numStr != detectedStringCount) continue;

        int yTop = staff.lines.front().y;
        int yBot = staff.lines.back().y;
        int staffH = std::max(1, yBot - yTop + 1);
        float sp = staff.spacing;

        int xLeft = W, xRight = 0;
        for (const auto& l : staff.lines) {
            xLeft = std::min(xLeft, l.xLeft);
            xRight = std::max(xRight, l.xRight);
        }

        std::vector<int> barXs;
        int minBarInk = static_cast<int>(staffH * 0.78f);
        for (int x = xLeft; x <= xRight; ++x) {
            int vCount = 0;
            for (int y = yTop; y <= yBot; ++y)
                vCount += bin[static_cast<size_t>(y * W + x)];
            if (vCount >= minBarInk) {
                int xStart = x;
                while (x + 1 <= xRight) {
                    int nextV = 0;
                    for (int y = yTop; y <= yBot; ++y)
                        nextV += bin[static_cast<size_t>(y * W + x + 1)];
                    if (nextV >= minBarInk) ++x;
                    else break;
                }
                if (x - xStart + 1 <= 10) {
                    int xMid = (xStart + x) / 2;
                    if (barXs.empty() || (xMid - barXs.back()) > static_cast<int>(sp * 1.4f))
                        barXs.push_back(xMid);
                }
            }
        }

        if (barXs.empty() || barXs.front() - xLeft > static_cast<int>(sp * 2.5f))
            barXs.insert(barXs.begin(), xLeft);
        if (xRight - barXs.back() > static_cast<int>(sp * 2.5f))
            barXs.push_back(xRight);

        TabSystemDebug sysDbg;
        for (const auto& l : staff.lines)
            sysDbg.stringYs.push_back(static_cast<int>(std::round(l.y * scaleBackY)));
        sysDbg.xLeft = static_cast<int>(std::round(xLeft * scaleBackX));
        sysDbg.xRight = static_cast<int>(std::round(xRight * scaleBackX));
        for (int bx : barXs)
            sysDbg.barlineXs.push_back(static_cast<int>(std::round(bx * scaleBackX)));
        outOverlay.systems.push_back(sysDbg);

        int padY = static_cast<int>(std::ceil(sp * 0.65f));
        int regY0 = std::max(0, yTop - padY);
        int regY1 = std::min(H - 1, yBot + padY);
        int regH = regY1 - regY0 + 1;
        int regW = xRight - xLeft + 1;
        if (regW <= 20 || regH <= 20) continue;

        std::vector<uint8_t> clean(static_cast<size_t>(regW * regH), 0);
        for (int ry = 0; ry < regH; ++ry) {
            const uint8_t* srcRow = &bin[static_cast<size_t>((regY0 + ry) * W + xLeft)];
            std::memcpy(&clean[static_cast<size_t>(ry * regW)], srcRow, static_cast<size_t>(regW));
        }

        for (const auto& l : staff.lines) {
            int ly = l.y - regY0;
            int halfT = std::max(1, (l.thickness + 1) / 2);
            int aboveY = ly - halfT - 1;
            int belowY = ly + halfT + 1;
            if (aboveY < 0 || belowY >= regH) continue;
            for (int rx = 0; rx < regW; ++rx) {
                if (clean[static_cast<size_t>(aboveY * regW + rx)] == 0 && clean[static_cast<size_t>(belowY * regW + rx)] == 0) {
                    for (int dy = -halfT; dy <= halfT; ++dy) {
                        int yy = ly + dy;
                        if (yy >= 0 && yy < regH)
                            clean[static_cast<size_t>(yy * regW + rx)] = 0;
                    }
                }
            }
        }

        for (int bx : barXs) {
            int rx0 = std::max(0, (bx - xLeft) - 4);
            int rx1 = std::min(regW - 1, (bx - xLeft) + 4);
            for (int ry = 0; ry < regH; ++ry)
                for (int rx = rx0; rx <= rx1; ++rx)
                    clean[static_cast<size_t>(ry * regW + rx)] = 0;
        }

        for (size_t m = 0; m + 1 < barXs.size(); ++m) {
            int mX0 = barXs[m] - xLeft;
            int mX1 = barXs[m + 1] - xLeft;
            int mW = mX1 - mX0;
            if (mW < static_cast<int>(sp * 2.2f)) continue;

            int contentX0 = mX0 + 4;
            if (m == 0) {
                int skipClef = static_cast<int>(sp * 2.1f);
                if (mW > skipClef * 2) contentX0 = mX0 + skipClef;
            }
            int contentX1 = std::max(contentX0 + 1, mX1 - 4);

            struct RawCharBox { int x0, y0, x1, y1, stringIdx; char ch; float conf; };
            std::vector<RawCharBox> chars;
            std::vector<uint8_t> visited(static_cast<size_t>(regW * regH), 0);
            const int d8x[8] = { 1, -1, 0, 0, 1, -1, 1, -1 };
            const int d8y[8] = { 0, 0, 1, -1, 1, 1, -1, -1 };

            for (int s = 0; s < numStr; ++s) {
                int sCenterY = staff.lines[static_cast<size_t>(s)].y - regY0;
                int bandY0 = std::max(0, sCenterY - static_cast<int>(sp * 0.48f));
                int bandY1 = std::min(regH - 1, sCenterY + static_cast<int>(sp * 0.48f));

                for (int ry = bandY0; ry <= bandY1; ++ry) {
                    for (int rx = contentX0; rx <= contentX1; ++rx) {
                        size_t idx2 = static_cast<size_t>(ry * regW + rx);
                        if (clean[idx2] == 0 || visited[idx2]) continue;

                        int minX = rx, maxX = rx, minY = ry, maxY = ry, pixCount = 0;
                        std::queue<std::pair<int, int>> q;
                        q.push({ rx, ry });
                        visited[idx2] = 1;

                        while (!q.empty()) {
                            auto [cx, cy] = q.front();
                            q.pop();
                            ++pixCount;
                            minX = std::min(minX, cx); maxX = std::max(maxX, cx);
                            minY = std::min(minY, cy); maxY = std::max(maxY, cy);
                            for (int k = 0; k < 8; ++k) {
                                int nx = cx + d8x[k], ny = cy + d8y[k];
                                if (nx >= contentX0 && nx <= contentX1 && ny >= bandY0 && ny <= bandY1) {
                                    size_t nidx = static_cast<size_t>(ny * regW + nx);
                                    if (clean[nidx] && !visited[nidx]) {
                                        visited[nidx] = 1;
                                        q.push({ nx, ny });
                                    }
                                }
                            }
                        }

                        int bw = maxX - minX + 1, bh = maxY - minY + 1;
                        float cyMid = 0.5f * static_cast<float>(minY + maxY);
                        if (bh < std::max(5, static_cast<int>(sp * 0.40f)) || bh > static_cast<int>(sp * 1.15f)) continue;
                        if (bw < 2 || bw > static_cast<int>(sp * 1.15f)) continue;
                        if (pixCount < 8) continue;
                        if (std::abs(cyMid - static_cast<float>(sCenterY)) > sp * 0.34f) continue;

                        std::vector<uint8_t> crop(static_cast<size_t>(bw * bh), 0);
                        for (int y = 0; y < bh; ++y)
                            for (int x = 0; x < bw; ++x)
                                crop[static_cast<size_t>(y * bw + x)] = clean[static_cast<size_t>((minY + y) * regW + (minX + x))];

                        auto [ch, conf] = classifyDigitCrop(crop, bw, bh);
                        if (conf >= 0.36f && ch != '?')
                            chars.push_back({ minX, minY, maxX, maxY, s, ch, conf });
                    }
                }
            }

            struct DetectedNoteToken {
                float centerX = 0.0f;
                int stringIdx = 0;
                int fret = 0;
                bool isDead = false;
                juce::Rectangle<int> imgBounds;
                juce::String label;
                float conf = 0.0f;
            };
            std::vector<DetectedNoteToken> tokens;

            for (int s = 0; s < numStr; ++s) {
                std::vector<RawCharBox> rowChars;
                for (const auto& c : chars) if (c.stringIdx == s) rowChars.push_back(c);
                std::sort(rowChars.begin(), rowChars.end(), [](const RawCharBox& a, const RawCharBox& b) { return a.x0 < b.x0; });

                for (size_t ci = 0; ci < rowChars.size(); ++ci) {
                    const auto& c1 = rowChars[ci];
                    if (c1.ch == 'X') {
                        tokens.push_back({
                            0.5f * (c1.x0 + c1.x1), s, 0, true,
                            juce::Rectangle<int>(static_cast<int>((xLeft + c1.x0) * scaleBackX), static_cast<int>((regY0 + c1.y0) * scaleBackY),
                                std::max(6, static_cast<int>((c1.x1 - c1.x0 + 1) * scaleBackX)), std::max(6, static_cast<int>((c1.y1 - c1.y0 + 1) * scaleBackY))),
                            "X", c1.conf });
                        continue;
                    }
                    int d1 = c1.ch - '0';
                    bool merged = false;
                    if (ci + 1 < rowChars.size() && (d1 == 1 || d1 == 2)) {
                        const auto& c2 = rowChars[ci + 1];
                        if (c2.ch >= '0' && c2.ch <= '9') {
                            int gap = c2.x0 - c1.x1;
                            int maxGap = std::max(3, static_cast<int>(sp * 0.42f));
                            int combined = d1 * 10 + (c2.ch - '0');
                            if (gap >= -2 && gap <= maxGap && combined <= 24) {
                                tokens.push_back({
                                    0.5f * (c1.x0 + c2.x1), s, combined, false,
                                    juce::Rectangle<int>(static_cast<int>((xLeft + c1.x0) * scaleBackX), static_cast<int>((regY0 + std::min(c1.y0, c2.y0)) * scaleBackY),
                                        std::max(8, static_cast<int>((c2.x1 - c1.x0 + 1) * scaleBackX)),
                                        std::max(8, static_cast<int>((std::max(c1.y1, c2.y1) - std::min(c1.y0, c2.y0) + 1) * scaleBackY))),
                                    juce::String(combined), 0.5f * (c1.conf + c2.conf) });
                                ++ci;
                                merged = true;
                            }
                        }
                    }
                    if (!merged) {
                        tokens.push_back({
                            0.5f * (c1.x0 + c1.x1), s, d1, false,
                            juce::Rectangle<int>(static_cast<int>((xLeft + c1.x0) * scaleBackX), static_cast<int>((regY0 + c1.y0) * scaleBackY),
                                std::max(6, static_cast<int>((c1.x1 - c1.x0 + 1) * scaleBackX)), std::max(6, static_cast<int>((c1.y1 - c1.y0 + 1) * scaleBackY))),
                            juce::String(d1), c1.conf });
                    }
                }
            }

            for (const auto& t : tokens) {
                outOverlay.glyphs.push_back({ t.imgBounds, t.label, t.stringIdx, t.conf });
                outOverlay.notesFound++;
            }

            Measure meas;
            meas.timeSigNumerator = opts.defaultTimeSigNum;
            meas.timeSigDenominator = opts.defaultTimeSigDen;
            double measCapQ = meas.getCapacityInQuarters();

            if (tokens.empty()) {
                if (mW > static_cast<int>(sp * 5.0f)) {
                    Beat rest; rest.duration = Duration::Whole; rest.isRest = true;
                    meas.beats.push_back(rest);
                    outMeasures.push_back(std::move(meas));
                    outOverlay.measuresFound++;
                }
                continue;
            }

            std::sort(tokens.begin(), tokens.end(), [](const DetectedNoteToken& a, const DetectedNoteToken& b) { return a.centerX < b.centerX; });

            struct BeatCluster { float avgX = 0.0f; std::vector<DetectedNoteToken> items; };
            std::vector<BeatCluster> clusters;
            float clusterRadius = std::max(8.0f, sp * 0.72f);

            for (const auto& t : tokens) {
                if (!clusters.empty() && std::abs(t.centerX - clusters.back().avgX) <= clusterRadius) {
                    auto& cl = clusters.back();
                    cl.items.push_back(t);
                    float sX = 0.0f;
                    for (const auto& it : cl.items) sX += it.centerX;
                    cl.avgX = sX / static_cast<float>(cl.items.size());
                } else {
                    clusters.push_back({ t.centerX, { t } });
                }
            }

            float usableW = static_cast<float>(std::max(20, contentX1 - contentX0));
            for (size_t ci = 0; ci < clusters.size(); ++ci) {
                float x0 = clusters[ci].avgX;
                float x1 = (ci + 1 < clusters.size()) ? clusters[ci + 1].avgX : static_cast<float>(contentX1);
                double estQ = std::clamp(static_cast<double>(x1 - x0) / static_cast<double>(usableW), 0.06, 1.0) * measCapQ;
                bool dotted = false;
                Beat b;
                b.duration = quantizeBeatSpan(estQ, dotted);
                b.isDotted = dotted;
                b.isRest = false;
                for (const auto& tok : clusters[ci].items) {
                    auto& n = b.setNote(tok.stringIdx, tok.fret);
                    n.isDead = tok.isDead;
                }
                meas.beats.push_back(std::move(b));
            }

            outMeasures.push_back(std::move(meas));
            outOverlay.measuresFound++;
        }
    }
}

void PdfImageTabImporter::recognizeSheetMusicPageOffline(const juce::Image& pageImage,
                                                         const Options& opts,
                                                         const Track& targetTrackTemplate,
                                                         int& runningHandFret,
                                                         std::vector<Measure>& outMeasures,
                                                         PageOverlay& outOverlay) {
    if (!pageImage.isValid()) return;

    int W = 0, H = 0;
    float scaleBackX = 1.0f, scaleBackY = 1.0f;
    std::vector<uint8_t> bin;
    std::vector<StaffGroup> groups;
    preprocessAndDetectStaves(pageImage, opts.thresholdBias, W, H, scaleBackX, scaleBackY, bin, groups);

    // Filter to 5-line Standard Notation staves
    std::vector<StaffGroup> notationStaves;
    for (const auto& g : groups) {
        if (g.lines.size() == 5)
            notationStaves.push_back(g);
    }

    if (notationStaves.empty())
        return;

    outOverlay.wasSheetMusicOMR = true;

    for (const auto& staff : notationStaves) {
        int yTop = staff.lines.front().y;
        int yBot = staff.lines.back().y;
        int staffH = std::max(1, yBot - yTop + 1);
        float sp = staff.spacing;

        int xLeft = W, xRight = 0;
        for (const auto& l : staff.lines) {
            xLeft = std::min(xLeft, l.xLeft);
            xRight = std::max(xRight, l.xRight);
        }

        // Detect true measure barlines (spanning yTop..yBot cleanly, thin, without oval notehead bulbs on them!)
        std::vector<int> barXs;
        int minBarInk = static_cast<int>(staffH * 0.86f);
        for (int x = xLeft; x <= xRight; ++x) {
            int vCount = 0;
            for (int y = yTop; y <= yBot; ++y)
                vCount += bin[static_cast<size_t>(y * W + x)];
            if (vCount >= minBarInk) {
                int xStart = x;
                while (x + 1 <= xRight) {
                    int nextV = 0;
                    for (int y = yTop; y <= yBot; ++y)
                        nextV += bin[static_cast<size_t>(y * W + x + 1)];
                    if (nextV >= minBarInk) ++x;
                    else break;
                }
                int bw = x - xStart + 1;
                if (bw <= 8) {
                    int xMid = (xStart + x) / 2;
                    // Reject note stems: check that nearby columns immediately left/right don't hold a dense notehead oval
                    int sideInk = 0;
                    int checkSpan = std::max(4, static_cast<int>(sp * 0.7f));
                    for (int y = yTop; y <= yBot; ++y) {
                        bool isOnStaffLine = false;
                        for (const auto& sl : staff.lines)
                            if (std::abs(y - sl.y) <= sl.thickness + 1) { isOnStaffLine = true; break; }
                        if (isOnStaffLine) continue;
                        for (int dx = 2; dx <= checkSpan; ++dx) {
                            if (xMid - dx >= xLeft) sideInk += bin[static_cast<size_t>(y * W + (xMid - dx))];
                            if (xMid + dx <= xRight) sideInk += bin[static_cast<size_t>(y * W + (xMid + dx))];
                        }
                    }
                    // True barlines have clean whitespace on both sides between staff lines
                    if (sideInk < static_cast<int>(sp * sp * 0.55f)) {
                        if (barXs.empty() || (xMid - barXs.back()) > static_cast<int>(sp * 2.5f))
                            barXs.push_back(xMid);
                    }
                }
            }
        }

        if (barXs.empty() || barXs.front() - xLeft > static_cast<int>(sp * 2.5f))
            barXs.insert(barXs.begin(), xLeft);
        if (xRight - barXs.back() > static_cast<int>(sp * 2.5f))
            barXs.push_back(xRight);

        TabSystemDebug sysDbg;
        for (const auto& l : staff.lines)
            sysDbg.stringYs.push_back(static_cast<int>(std::round(l.y * scaleBackY)));
        sysDbg.xLeft = static_cast<int>(std::round(xLeft * scaleBackX));
        sysDbg.xRight = static_cast<int>(std::round(xRight * scaleBackX));
        for (int bx : barXs)
            sysDbg.barlineXs.push_back(static_cast<int>(std::round(bx * scaleBackX)));
        outOverlay.systems.push_back(sysDbg);

        // Extract padded vertical region including ledger lines above & below staff
        int padY = static_cast<int>(std::ceil(sp * 3.6f));
        int regY0 = std::max(0, yTop - padY);
        int regY1 = std::min(H - 1, yBot + padY);
        int regH = regY1 - regY0 + 1;
        int regW = xRight - xLeft + 1;
        if (regW <= 30 || regH <= 30) continue;

        std::vector<uint8_t> noStaff(static_cast<size_t>(regW * regH), 0);
        for (int ry = 0; ry < regH; ++ry) {
            const uint8_t* srcRow = &bin[static_cast<size_t>((regY0 + ry) * W + xLeft)];
            std::memcpy(&noStaff[static_cast<size_t>(ry * regW)], srcRow, static_cast<size_t>(regW));
        }

        // 1. Remove the 5 horizontal staff lines where a 3px-wide neighborhood above AND below is white
        // (keeps curved left/right walls of hollow half/whole notes sitting ON staff lines 100% closed!)
        for (const auto& l : staff.lines) {
            int ly = l.y - regY0;
            int halfT = std::max(1, (l.thickness + 1) / 2);
            int aboveY = ly - halfT - 1;
            int belowY = ly + halfT + 1;
            if (aboveY < 0 || belowY >= regH) continue;
            for (int rx = 1; rx < regW - 1; ++rx) {
                bool clearAbove = (noStaff[static_cast<size_t>(aboveY * regW + rx - 1)] == 0
                                && noStaff[static_cast<size_t>(aboveY * regW + rx)] == 0
                                && noStaff[static_cast<size_t>(aboveY * regW + rx + 1)] == 0);
                bool clearBelow = (noStaff[static_cast<size_t>(belowY * regW + rx - 1)] == 0
                                && noStaff[static_cast<size_t>(belowY * regW + rx)] == 0
                                && noStaff[static_cast<size_t>(belowY * regW + rx + 1)] == 0);
                if (clearAbove && clearBelow) {
                    for (int dy = -halfT; dy <= halfT; ++dy) {
                        int yy = ly + dy;
                        if (yy >= 0 && yy < regH)
                            noStaff[static_cast<size_t>(yy * regW + rx)] = 0;
                    }
                }
            }
        }

        // Also remove thin ledger-line stubs sticking horizontally outside noteheads
        for (int step = -6; step <= 14; step += 2) {
            if (step >= 0 && step <= 8) continue; // already handled the 5 main lines
            int ly = (staff.lines.back().y - regY0) - static_cast<int>(std::round(step * sp * 0.5f));
            if (ly < 3 || ly >= regH - 3) continue;
            for (int rx = 0; rx < regW; ++rx) {
                if (noStaff[static_cast<size_t>((ly - 2) * regW + rx)] == 0
                    && noStaff[static_cast<size_t>((ly + 2) * regW + rx)] == 0) {
                    noStaff[static_cast<size_t>((ly - 1) * regW + rx)] = 0;
                    noStaff[static_cast<size_t>(ly * regW + rx)] = 0;
                    noStaff[static_cast<size_t>((ly + 1) * regW + rx)] = 0;
                }
            }
        }

        // 2. Detect vertical note stems BEFORE erasing them so we know stem presence & beams/flags!
        struct StemInfo {
            int x = 0;
            int yTop = 0;
            int yBot = 0;
            int beamCount = 0;
        };
        std::vector<StemInfo> stems;
        std::vector<uint8_t> headsOnly = noStaff;

        int minStemH = std::max(14, static_cast<int>(sp * 1.85f));
        for (int rx = 1; rx < regW - 1; ++rx) {
            int ry = 0;
            while (ry < regH) {
                if (noStaff[static_cast<size_t>(ry * regW + rx)] == 0) { ++ry; continue; }
                int yStart = ry;
                while (ry < regH && noStaff[static_cast<size_t>(ry * regW + rx)]) ++ry;
                int runH = ry - yStart;
                if (runH >= minStemH) {
                    // Check horizontal thickness along middle of run (true stems are thin 1..4px)
                    int midY = (yStart + ry) / 2;
                    int xL2 = rx, xR2 = rx;
                    while (xL2 > 0 && noStaff[static_cast<size_t>(midY * regW + xL2 - 1)]) --xL2;
                    while (xR2 + 1 < regW && noStaff[static_cast<size_t>(midY * regW + xR2 + 1)]) ++xR2;
                    int stemW = xR2 - xL2 + 1;
                    if (stemW <= std::max(4, static_cast<int>(sp * 0.30f))) {
                        int sx = (xL2 + xR2) / 2;
                        if (stems.empty() || std::abs(sx - stems.back().x) > 4 || yStart > stems.back().yBot) {
                            stems.push_back({ sx, yStart, ry - 1, 0 });
                        }
                        // Erase thin stem segment from headsOnly while preserving BOTH filled noteheads
                        // AND curved side walls of hollow half-notes (detected via opposite oval wall at 0.45..1.25*sp)
                        int minOpp = std::max(5, static_cast<int>(sp * 0.45f));
                        int maxOpp = std::max(minOpp + 4, static_cast<int>(sp * 1.25f));
                        for (int sy = yStart; sy < ry; ++sy) {
                            int rowL = sx, rowR = sx;
                            while (rowL > 0 && noStaff[static_cast<size_t>(sy * regW + rowL - 1)]) --rowL;
                            while (rowR + 1 < regW && noStaff[static_cast<size_t>(sy * regW + rowR + 1)]) ++rowR;
                            if (rowR - rowL + 1 <= std::max(5, static_cast<int>(sp * 0.38f))) {
                                bool hasHollowWallNearby = false;
                                for (int d = minOpp; d <= maxOpp; ++d) {
                                    if ((sx - d >= 0 && noStaff[static_cast<size_t>(sy * regW + (sx - d))])
                                     || (sx + d < regW && noStaff[static_cast<size_t>(sy * regW + (sx + d))])) {
                                        hasHollowWallNearby = true;
                                        break;
                                    }
                                }
                                if (!hasHollowWallNearby) {
                                    for (int xx = rowL; xx <= rowR; ++xx)
                                        headsOnly[static_cast<size_t>(sy * regW + xx)] = 0;
                                }
                            }
                        }
                    }
                }
            }
        }

        // Count beams/flags near stem tips (top or bottom end far from notehead)
        for (auto& st : stems) {
            auto countTipBands = [&](int tipY, int dir) -> int {
                // Sample a vertical slice 4..6px away from the stem X (left or right) over 1.3*sp from tip
                int scanLen = std::max(8, static_cast<int>(sp * 1.4f));
                int bestBands = 0;
                for (int side : { -5, +5 }) {
                    int sx = std::clamp(st.x + side, 0, regW - 1);
                    int bands = 0;
                    bool inBand = false;
                    int bandThick = 0;
                    for (int dy = 0; dy < scanLen; ++dy) {
                        int yy = std::clamp(tipY + dir * dy, 0, regH - 1);
                        uint8_t px = noStaff[static_cast<size_t>(yy * regW + sx)];
                        if (px) {
                            if (!inBand) { inBand = true; bandThick = 1; }
                            else ++bandThick;
                        } else if (inBand) {
                            if (bandThick >= 2 && bandThick <= static_cast<int>(sp * 0.65f))
                                ++bands;
                            inBand = false;
                        }
                    }
                    if (inBand && bandThick >= 2 && bandThick <= static_cast<int>(sp * 0.65f)) ++bands;
                    bestBands = std::max(bestBands, bands);
                }
                return std::min(3, bestBands);
            };
            // Check both tips; notehead sits at one end (has big blob), beam/flag sits at opposite tip
            int topBands = countTipBands(st.yTop, +1);
            int botBands = countTipBands(st.yBot, -1);
            st.beamCount = std::max(topBands, botBands);
        }

        // Erase barlines from headsOnly
        for (int bx : barXs) {
            int rx0 = std::max(0, (bx - xLeft) - 4);
            int rx1 = std::min(regW - 1, (bx - xLeft) + 4);
            for (int ry = 0; ry < regH; ++ry)
                for (int rx = rx0; rx <= rx1; ++rx)
                    headsOnly[static_cast<size_t>(ry * regW + rx)] = 0;
        }

        // 3. Process each measure in this 5-line staff
        int bottomLineRegY = staff.lines.back().y - regY0;

        for (size_t m = 0; m + 1 < barXs.size(); ++m) {
            int mX0 = barXs[m] - xLeft;
            int mX1 = barXs[m + 1] - xLeft;
            int mW = mX1 - mX0;
            if (mW < static_cast<int>(sp * 2.5f)) continue;

            // Skip clef + key signature + time signature on first measure of each staff
            int contentX0 = mX0 + 4;
            if (m == 0) {
                float clefSkipFactor = 3.2f + std::abs(opts.keySignatureFifths) * 0.7f;
                int skipPx = static_cast<int>(sp * clefSkipFactor);
                if (mW > skipPx + static_cast<int>(sp * 2.0f))
                    contentX0 = mX0 + skipPx;
            }
            int contentX1 = std::max(contentX0 + 1, mX1 - 4);

            // Connected components in headsOnly inside this measure
            struct Comp {
                int x0, y0, x1, y1;
                int area;
                int holes;
                float fillRatio;
            };
            std::vector<Comp> comps;
            std::vector<uint8_t> vis(static_cast<size_t>(regW * regH), 0);
            const int d8x[8] = { 1, -1, 0, 0, 1, -1, 1, -1 };
            const int d8y[8] = { 0, 0, 1, -1, 1, 1, -1, -1 };

            for (int ry = 2; ry < regH - 2; ++ry) {
                for (int rx = contentX0; rx <= contentX1; ++rx) {
                    size_t idx2 = static_cast<size_t>(ry * regW + rx);
                    if (headsOnly[idx2] == 0 || vis[idx2]) continue;

                    int minX = rx, maxX = rx, minY = ry, maxY = ry, area = 0;
                    std::queue<std::pair<int, int>> q;
                    q.push({ rx, ry });
                    vis[idx2] = 1;
                    while (!q.empty()) {
                        auto [cx, cy] = q.front();
                        q.pop();
                        ++area;
                        minX = std::min(minX, cx); maxX = std::max(maxX, cx);
                        minY = std::min(minY, cy); maxY = std::max(maxY, cy);
                        for (int k = 0; k < 8; ++k) {
                            int nx = cx + d8x[k], ny = cy + d8y[k];
                            if (nx >= contentX0 && nx <= contentX1 && ny >= 1 && ny < regH - 1) {
                                size_t nidx = static_cast<size_t>(ny * regW + nx);
                                if (headsOnly[nidx] && !vis[nidx]) {
                                    vis[nidx] = 1;
                                    q.push({ nx, ny });
                                }
                            }
                        }
                    }

                    int bw = maxX - minX + 1, bh = maxY - minY + 1;
                    if (bw < 3 || bh < 3 || area < 10) continue;
                    std::vector<uint8_t> crop(static_cast<size_t>(bw * bh), 0);
                    for (int y = 0; y < bh; ++y)
                        for (int x = 0; x < bw; ++x)
                            crop[static_cast<size_t>(y * bw + x)] = headsOnly[static_cast<size_t>((minY + y) * regW + (minX + x))];

                    int holes = countBinaryHoles(crop, bw, bh);
                    float fill = static_cast<float>(area) / static_cast<float>(std::max(1, bw * bh));
                    comps.push_back({ minX, minY, maxX, maxY, area, holes, fill });
                }
            }

            // Identify Noteheads (filled or hollow) vs Accidentals & Augmentation Dots
            struct DetectedNotehead {
                float cx = 0.0f;
                float cy = 0.0f;
                int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                bool isHollow = false;
                bool hasStem = false;
                int beamCount = 0;
                bool hasDot = false;
                int accidental = 0; // -1 flat, 0 none, +1 sharp
                int midiPitch = 60;
            };
            std::vector<DetectedNotehead> heads;

            // Helper to finalize a single notehead box (used for isolated noteheads & vertically stacked chord noteheads)
            auto addNoteheadFromBox = [&](int bx0, int by0, int bx1, int by1, bool isHollow) {
                float cy = 0.5f * static_cast<float>(by0 + by1);
                if (cy < bottomLineRegY - sp * 7.2f || cy > bottomLineRegY + sp * 3.8f)
                    return;

                DetectedNotehead nh;
                nh.cx = 0.5f * static_cast<float>(bx0 + bx1);
                nh.cy = cy;
                nh.x0 = bx0; nh.y0 = by0; nh.x1 = bx1; nh.y1 = by1;
                nh.isHollow = isHollow;

                // Check for attached vertical stem
                for (const auto& st : stems) {
                    bool xNear = (std::abs(st.x - bx1) <= std::max(5, static_cast<int>(sp * 0.55f)))
                              || (std::abs(st.x - bx0) <= std::max(5, static_cast<int>(sp * 0.55f)));
                    bool yTouches = (cy >= st.yTop - sp * 1.2f && cy <= st.yBot + sp * 1.2f);
                    if (xNear && yTouches) {
                        nh.hasStem = true;
                        nh.beamCount = std::max(nh.beamCount, st.beamCount);
                    }
                }

                // Check for augmentation dot immediately right of notehead
                for (const auto& d : comps) {
                    int dw = d.x1 - d.x0 + 1, dh = d.y1 - d.y0 + 1;
                    if (dw <= static_cast<int>(sp * 0.45f) && dh <= static_cast<int>(sp * 0.45f) && d.fillRatio >= 0.5f) {
                        float dcx = 0.5f * (d.x0 + d.x1), dcy = 0.5f * (d.y0 + d.y1);
                        if (dcx > bx1 && dcx <= bx1 + sp * 0.85f && std::abs(dcy - cy) <= sp * 0.45f) {
                            nh.hasDot = true;
                            break;
                        }
                    }
                }

                // Check for inline sharp (#) or flat (b) immediately left of notehead
                for (const auto& acc : comps) {
                    int aw = acc.x1 - acc.x0 + 1, ah = acc.y1 - acc.y0 + 1;
                    float acx = 0.5f * (acc.x0 + acc.x1), acy = 0.5f * (acc.y0 + acc.y1);
                    if (acx < bx0 && acx >= bx0 - sp * 1.65f && std::abs(acy - cy) <= sp * 0.85f) {
                        if (ah >= static_cast<int>(sp * 1.25f) && ah <= static_cast<int>(sp * 3.0f)
                            && aw >= static_cast<int>(sp * 0.40f) && aw <= static_cast<int>(sp * 1.25f)) {
                            int topInk = 0, botInk = 0;
                            int midAY = (acc.y0 + acc.y1) / 2;
                            for (int y = acc.y0; y <= acc.y1; ++y) {
                                for (int x = acc.x0; x <= acc.x1; ++x) {
                                    uint8_t px = headsOnly[static_cast<size_t>(y * regW + x)];
                                    if (y < midAY) topInk += px; else botInk += px;
                                }
                            }
                            nh.accidental = (botInk > static_cast<int>(topInk * 1.38f)) ? -1 : +1;
                            break;
                        }
                    }
                }

                int diatonicStep = static_cast<int>(std::round((static_cast<float>(bottomLineRegY) - cy) / (sp * 0.5f)));
                nh.midiPitch = diatonicStepToMidi(diatonicStep, opts.sheetClef, opts.keySignatureFifths, nh.accidental);
                heads.push_back(nh);
            };

            for (const auto& c : comps) {
                int bw = c.x1 - c.x0 + 1;
                int bh = c.y1 - c.y0 + 1;
                float aspect = static_cast<float>(bw) / static_cast<float>(std::max(1, bh));
                float cy = 0.5f * static_cast<float>(c.y0 + c.y1);

                if (cy < bottomLineRegY - sp * 7.2f || cy > bottomLineRegY + sp * 3.8f)
                    continue;

                // Case A: Isolated single notehead (filled or hollow)
                bool singleSizeOk = (bh >= static_cast<int>(sp * 0.62f) && bh <= static_cast<int>(sp * 1.48f))
                                 && (bw >= static_cast<int>(sp * 0.72f) && bw <= static_cast<int>(sp * 1.95f))
                                 && (aspect >= 0.80f && aspect <= 2.15f);
                if (singleSizeOk) {
                    bool isFilledHead = (c.holes == 0 && c.fillRatio >= 0.50f);
                    bool isHollowHead = (c.holes >= 1 && c.fillRatio >= 0.22f && c.fillRatio <= 0.68f);
                    if (isFilledHead || isHollowHead)
                        addNoteheadFromBox(c.x0, c.y0, c.x1, c.y1, isHollowHead);
                    continue;
                }

                // Case B: Vertically stacked chord (2..5 touching noteheads in a triad/chord!)
                bool stackedChordSize = (bw >= static_cast<int>(sp * 0.78f) && bw <= static_cast<int>(sp * 2.25f))
                                     && (bh > static_cast<int>(sp * 1.48f) && bh <= static_cast<int>(sp * 5.8f))
                                     && (c.fillRatio >= 0.22f);
                if (stackedChordSize) {
                    int numStacked = std::clamp(static_cast<int>(std::round(static_cast<float>(bh) / sp)), 2, 5);
                    float sliceH = static_cast<float>(bh) / static_cast<float>(numStacked);
                    for (int k = 0; k < numStacked; ++k) {
                        int sy0 = c.y0 + static_cast<int>(std::round(k * sliceH));
                        int sy1 = std::min(c.y1, c.y0 + static_cast<int>(std::round((k + 1) * sliceH)) - 1);
                        int sh = std::max(1, sy1 - sy0 + 1);
                        std::vector<uint8_t> subCrop(static_cast<size_t>(bw * sh), 0);
                        int subArea = 0;
                        for (int y = 0; y < sh; ++y) {
                            for (int x = 0; x < bw; ++x) {
                                uint8_t v = headsOnly[static_cast<size_t>((sy0 + y) * regW + (c.x0 + x))];
                                subCrop[static_cast<size_t>(y * bw + x)] = v;
                                subArea += v;
                            }
                        }
                        float subFill = static_cast<float>(subArea) / static_cast<float>(std::max(1, bw * sh));
                        int subHoles = countBinaryHoles(subCrop, bw, sh);
                        bool subFilled = (subHoles == 0 && subFill >= 0.48f);
                        bool subHollow = (subHoles >= 1 && subFill >= 0.20f && subFill <= 0.72f);
                        if (subFilled || subHollow)
                            addNoteheadFromBox(c.x0, sy0, c.x1, sy1, subHollow);
                    }
                }
            }

            Measure meas;
            meas.timeSigNumerator = opts.defaultTimeSigNum;
            meas.timeSigDenominator = opts.defaultTimeSigDen;

            if (heads.empty()) {
                if (mW > static_cast<int>(sp * 6.0f)) {
                    Beat rest; rest.duration = Duration::Whole; rest.isRest = true;
                    meas.beats.push_back(rest);
                    outMeasures.push_back(std::move(meas));
                    outOverlay.measuresFound++;
                }
                continue;
            }

            std::sort(heads.begin(), heads.end(), [](const DetectedNotehead& a, const DetectedNotehead& b) { return a.cx < b.cx; });

            // Cluster simultaneous noteheads into vertical chords/beats
            struct HeadCluster { float avgX = 0.0f; std::vector<DetectedNotehead> items; };
            std::vector<HeadCluster> clusters;
            float chordRadius = std::max(10.0f, sp * 1.25f);

            for (const auto& h : heads) {
                if (!clusters.empty() && std::abs(h.cx - clusters.back().avgX) <= chordRadius) {
                    auto& cl = clusters.back();
                    cl.items.push_back(h);
                    float sX = 0.0f;
                    for (const auto& it : cl.items) sX += it.cx;
                    cl.avgX = sX / static_cast<float>(cl.items.size());
                } else {
                    clusters.push_back({ h.cx, { h } });
                }
            }

            // Convert each chord cluster to optimal Guitar/Bass TAB frets + overlay labels!
            for (const auto& cl : clusters) {
                bool anyHollow = false, anyStem = false, anyDot = false;
                int maxBeams = 0;
                std::vector<int> midiPitches;
                for (const auto& h : cl.items) {
                    if (h.isHollow) anyHollow = true;
                    if (h.hasStem) anyStem = true;
                    if (h.hasDot) anyDot = true;
                    maxBeams = std::max(maxBeams, h.beamCount);
                    midiPitches.push_back(h.midiPitch);
                }

                Beat beat;
                beat.isRest = false;
                beat.isDotted = anyDot;
                if (anyHollow && !anyStem)      beat.duration = Duration::Whole;
                else if (anyHollow && anyStem)  beat.duration = Duration::Half;
                else if (maxBeams >= 2)         beat.duration = Duration::Sixteenth;
                else if (maxBeams == 1)         beat.duration = Duration::Eighth;
                else                            beat.duration = Duration::Quarter;

                auto fretAssignments = assignChordToFretboard(targetTrackTemplate, midiPitches, runningHandFret);
                for (size_t k = 0; k < fretAssignments.size(); ++k) {
                    auto [strIdx, fret] = fretAssignments[k];
                    beat.setNote(strIdx, fret);

                    // Overlay debug box with both pitch name & mapped fret!
                    const auto& hRef = cl.items[std::min(k, cl.items.size() - 1)];
                    juce::Rectangle<int> box(
                        static_cast<int>((xLeft + hRef.x0) * scaleBackX),
                        static_cast<int>((regY0 + hRef.y0) * scaleBackY),
                        std::max(8, static_cast<int>((hRef.x1 - hRef.x0 + 1) * scaleBackX)),
                        std::max(8, static_cast<int>((hRef.y1 - hRef.y0 + 1) * scaleBackY)));
                    juce::String lbl = midiNoteToName(targetTrackTemplate.getMidiNoteFor(strIdx, fret))
                                     + ">" + juce::String(fret);
                    outOverlay.glyphs.push_back({ box, lbl, strIdx, 0.9f });
                    outOverlay.notesFound++;
                }

                if (!beat.notes.empty())
                    meas.beats.push_back(std::move(beat));
            }

            if (!meas.beats.empty()) {
                outMeasures.push_back(std::move(meas));
                outOverlay.measuresFound++;
            }
        }
    }
}

bool PdfImageTabImporter::recognizePagesWithGemini(const std::vector<juce::Image>& pages,
                                                   const Options& opts,
                                                   Song& outSong,
                                                   juce::String& errorOut) {
    if (opts.geminiApiKey.trim().isEmpty()) {
        errorOut = "Gemini AI Vision modu icin API anahtari gereklidir.";
        return false;
    }
    if (pages.empty()) {
        errorOut = "Analiz edilecek sayfa goruntusu yok.";
        return false;
    }

    juce::Array<juce::var> parts;
    int targetStrings = (opts.expectedStrings > 0) ? opts.expectedStrings
        : ((opts.sheetClef == SheetClef::BassClef) ? 4 : 6);

    juce::String prompt;
    prompt << "You are an expert guitarist and sheet-music transcriber. The attached image(s) may contain 5-line standard musical notation (sheet music), guitar/bass TAB, or both.\n";
    prompt << "Read EVERY measure in reading order and transcribe ALL notes into ergonomic, playable " << targetStrings << "-string "
           << (targetStrings == 4 ? "bass (E1-A1-D2-G2)" : "guitar (E2-A2-D3-G3-B3-E4)")
           << " TAB. If it is standard 5-line notation without TAB, read the clef, key signature, accidentals, pitches, and exact rhythms, then choose natural, comfortable guitar string/fret fingerings!\n";
    prompt << "Return ONLY valid JSON (no markdown fences) matching this schema:\n";
    prompt << "{\n";
    prompt << "  \"title\": \"Song Title\", \"artist\": \"Composer\", \"tempo\": " << static_cast<int>(opts.defaultTempo) << ", \"strings\": " << targetStrings << ",\n";
    prompt << "  \"measures\": [\n";
    prompt << "    { \"timeSigNum\": 4, \"timeSigDen\": 4, \"beats\": [\n";
    prompt << "      { \"duration\": 4, \"dotted\": false, \"rest\": false, \"downstroke\": false, \"upstroke\": false, \"chord\": \"\",\n";
    prompt << "        \"notes\": [ {\"string\": 5, \"fret\": 0, \"pm\": false, \"dead\": false, \"hopo\": false, \"slide\": false, \"bend\": 0, \"vibrato\": false, \"tie\": false} ]\n";
    prompt << "      } ] }\n";
    prompt << "  ]\n}\n";
    prompt << "Rules: string 0 = highest pitched string (high e on 6-str, G on 4-str bass), string " << (targetStrings - 1) << " = lowest string. duration must be 1, 2, 4, 8, 16, or 32.";

    {
        auto* txtPart = new juce::DynamicObject();
        txtPart->setProperty("text", prompt);
        parts.add(juce::var(txtPart));
    }

    juce::PNGImageFormat pngFmt;
    int maxPages = std::min<int>(static_cast<int>(pages.size()), 4);
    for (int i = 0; i < maxPages; ++i) {
        juce::Image img = pages[static_cast<size_t>(i)];
        if (img.getWidth() > 1600) {
            float sc = 1600.0f / static_cast<float>(img.getWidth());
            img = img.rescaled(1600, static_cast<int>(img.getHeight() * sc), juce::Graphics::highResamplingQuality);
        }
        juce::MemoryOutputStream mos;
        pngFmt.writeImageToStream(img, mos);

        auto* inlineData = new juce::DynamicObject();
        inlineData->setProperty("mime_type", "image/png");
        inlineData->setProperty("data", juce::Base64::toBase64(mos.getData(), mos.getDataSize()));

        auto* imgPart = new juce::DynamicObject();
        imgPart->setProperty("inline_data", juce::var(inlineData));
        parts.add(juce::var(imgPart));
    }

    auto* contentObj = new juce::DynamicObject();
    contentObj->setProperty("parts", parts);
    juce::Array<juce::var> contents;
    contents.add(juce::var(contentObj));

    auto* genCfg = new juce::DynamicObject();
    genCfg->setProperty("responseMimeType", "application/json");
    genCfg->setProperty("temperature", 0.1);

    auto* body = new juce::DynamicObject();
    body->setProperty("contents", contents);
    body->setProperty("generationConfig", juce::var(genCfg));

    juce::String savedModel = "gemini-flash-latest";
    {
        auto mFile = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("tab.io").getChildFile("gemini_model.txt");
        if (mFile.existsAsFile()) {
            auto txt = mFile.loadFileAsString().trim();
            if (txt.isNotEmpty()) savedModel = txt;
        }
    }
    juce::String urlStr = "https://generativelanguage.googleapis.com/v1beta/models/"
                        + juce::URL::addEscapeChars(savedModel, true)
                        + ":generateContent?key="
                        + juce::URL::addEscapeChars(opts.geminiApiKey.trim(), true);

    juce::URL url(urlStr);
    url = url.withPOSTData(juce::JSON::toString(juce::var(body), true));

    int statusCode = 0;
    juce::StringPairArray respHeaders;
    auto stream = url.createInputStream(
        juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withExtraHeaders("Content-Type: application/json\r\n")
            .withConnectionTimeoutMs(45000)
            .withStatusCode(&statusCode)
            .withResponseHeaders(&respHeaders));

    if (!stream) {
        errorOut = "Gemini API baglantisi kurulamadi (HTTP " + juce::String(statusCode) + ").";
        return false;
    }

    auto rawResp = stream->readEntireStreamAsString();
    auto respJson = juce::JSON::parse(rawResp);
    auto* respObj = respJson.getDynamicObject();
    if (!respObj || statusCode < 200 || statusCode >= 300) {
        errorOut = "Gemini API hatasi (HTTP " + juce::String(statusCode) + "): " + rawResp.substring(0, 260);
        return false;
    }

    juce::String jsonText;
    if (auto* cands = respObj->getProperty("candidates").getArray()) {
        if (!cands->isEmpty()) {
            if (auto* c0 = (*cands)[0].getDynamicObject()) {
                if (auto* cont = c0->getProperty("content").getDynamicObject()) {
                    if (auto* pArr = cont->getProperty("parts").getArray()) {
                        if (!pArr->isEmpty()) {
                            if (auto* p0 = (*pArr)[0].getDynamicObject())
                                jsonText = p0->getProperty("text").toString().trim();
                        }
                    }
                }
            }
        }
    }

    if (jsonText.startsWith("```")) {
        jsonText = jsonText.fromFirstOccurrenceOf("\n", false, false);
        if (jsonText.endsWith("```"))
            jsonText = jsonText.upToLastOccurrenceOf("```", false, false).trim();
    }

    auto tabVar = juce::JSON::parse(jsonText);
    auto* tabObj = tabVar.getDynamicObject();
    if (!tabObj) {
        errorOut = "Gemini JSON yaniti ayristirilamadi.";
        return false;
    }

    Song song;
    song.title = tabObj->getProperty("title").toString();
    if (song.title.isEmpty()) song.title = "AI Imported Score";
    song.artist = tabObj->getProperty("artist").toString();
    double bpm = static_cast<double>(tabObj->getProperty("tempo"));
    song.tempo = (bpm >= 25.0 && bpm <= 320.0) ? bpm : opts.defaultTempo;

    int numStrings = static_cast<int>(tabObj->getProperty("strings"));
    Track track = (numStrings == 4)
        ? Track::createBass4String("Imported Bass")
        : ((numStrings == 7) ? Track::createGuitar7String("Imported 7-String Guitar")
                             : Track::createGuitar6String("Imported Guitar"));

    if (auto* mArr = tabObj->getProperty("measures").getArray()) {
        for (const auto& mv : *mArr) {
            auto* mo = mv.getDynamicObject();
            if (!mo) continue;
            Measure meas;
            int n = static_cast<int>(mo->getProperty("timeSigNum"));
            int d = static_cast<int>(mo->getProperty("timeSigDen"));
            meas.timeSigNumerator = n > 0 ? n : opts.defaultTimeSigNum;
            meas.timeSigDenominator = d > 0 ? d : opts.defaultTimeSigDen;

            if (auto* bArr = mo->getProperty("beats").getArray()) {
                for (const auto& bv : *bArr) {
                    auto* bo = bv.getDynamicObject();
                    if (!bo) continue;
                    Beat beat;
                    int durInt = static_cast<int>(bo->getProperty("duration"));
                    if (durInt == 1) beat.duration = Duration::Whole;
                    else if (durInt == 2) beat.duration = Duration::Half;
                    else if (durInt == 4) beat.duration = Duration::Quarter;
                    else if (durInt == 8) beat.duration = Duration::Eighth;
                    else if (durInt == 16) beat.duration = Duration::Sixteenth;
                    else if (durInt == 32) beat.duration = Duration::ThirtySecond;
                    else beat.duration = Duration::Quarter;

                    beat.isDotted = static_cast<bool>(bo->getProperty("dotted"));
                    beat.isRest = static_cast<bool>(bo->getProperty("rest"));
                    beat.downstroke = static_cast<bool>(bo->getProperty("downstroke"));
                    beat.upstroke = static_cast<bool>(bo->getProperty("upstroke"));
                    beat.chordName = bo->getProperty("chord").toString();

                    if (auto* nArr = bo->getProperty("notes").getArray()) {
                        for (const auto& nv : *nArr) {
                            auto* no = nv.getDynamicObject();
                            if (!no) continue;
                            int sIdx = std::clamp(static_cast<int>(no->getProperty("string")), 0, track.getStringCount() - 1);
                            int fret = std::clamp(static_cast<int>(no->getProperty("fret")), 0, track.fretCount);
                            auto& note = beat.setNote(sIdx, fret);
                            note.isPalmMute = static_cast<bool>(no->getProperty("pm"));
                            note.isDead = static_cast<bool>(no->getProperty("dead"));
                            note.isHammerOnPullOff = static_cast<bool>(no->getProperty("hopo"));
                            if (static_cast<bool>(no->getProperty("slide"))) note.slideType = SlideType::LegatoSlide;
                            float bend = static_cast<float>(no->getProperty("bend"));
                            if (bend > 0.25f) { note.bendType = BendType::Bend; note.bendSemitones = bend; }
                            note.isVibrato = static_cast<bool>(no->getProperty("vibrato"));
                            note.isTied = static_cast<bool>(no->getProperty("tie"));
                        }
                    }
                    if (beat.notes.empty()) beat.isRest = true;
                    meas.beats.push_back(std::move(beat));
                }
            }
            if (!meas.beats.empty())
                track.measures.push_back(std::move(meas));
        }
    }

    if (track.measures.empty()) {
        errorOut = "AI Vision yanitinda olcu bulunamadi.";
        return false;
    }

    song.tracks.push_back(std::move(track));
    song.ensureUniformMeasureCount();
    outSong = std::move(song);
    return true;
}

PdfImageTabImporter::Result PdfImageTabImporter::analyzeFile(const juce::File& file, const Options& opts) {
    Result res;
    if (!file.existsAsFile()) {
        res.errorMessage = "Dosya bulunamadi.";
        return res;
    }

    auto ext = file.getFileExtension().toLowerCase();
    if (ext == ".pdf") {
        if (!renderPdfPages(file, opts.startPage, opts.endPage, res.renderedPages, res.totalPagesInFile, res.errorMessage))
            return res;
    } else {
        auto img = juce::ImageFileFormat::loadFrom(file);
        if (!img.isValid()) {
            res.errorMessage = "Goruntu dosyasi okunamadi (Desteklenen: PNG, JPG, BMP, GIF, PDF).";
            return res;
        }
        res.renderedPages.push_back(img);
        res.totalPagesInFile = 1;
    }

    if (opts.useAiVision) {
        if (!recognizePagesWithGemini(res.renderedPages, opts, res.song, res.errorMessage))
            return res;

        int totalNotes = 0;
        for (const auto& m : res.song.tracks.front().measures)
            for (const auto& b : m.beats)
                totalNotes += static_cast<int>(b.notes.size());

        res.overlays.resize(res.renderedPages.size());
        res.success = true;
        res.summary = "AI Vision (Gemini): " + juce::String(res.renderedPages.size()) + " sayfa, "
            + juce::String(res.song.getMeasureCount()) + " olcu, " + juce::String(totalNotes) + " nota TAB'a donusturuldu.";
        return res;
    }

    // Decide between 5-line Sheet Music OMR and 6/4/7-line TAB OTR
    int detectedStrings = (opts.expectedStrings > 0) ? opts.expectedStrings
        : ((opts.sheetClef == SheetClef::BassClef) ? 4 : 6);

    Track trackTemplate = (detectedStrings == 4)
        ? Track::createBass4String("Imported Bass")
        : ((detectedStrings == 7) ? Track::createGuitar7String("Imported 7-String Guitar")
                                  : Track::createGuitar6String("Imported Guitar"));

    std::vector<Measure> allMeasures;
    int totalSystems = 0;
    int totalNotes = 0;
    bool usedSheetMusicOmr = false;
    int runningHandFret = 2; // Start comfortable near open/2nd position

    for (const auto& img : res.renderedPages) {
        PageOverlay ov;
        std::vector<Measure> pageMeasures;

        if (opts.sourceMode == SourceMode::SheetMusic) {
            usedSheetMusicOmr = true;
            recognizeSheetMusicPageOffline(img, opts, trackTemplate, runningHandFret, pageMeasures, ov);
        } else if (opts.sourceMode == SourceMode::Tablature) {
            recognizeTabPageOffline(img, opts, detectedStrings, pageMeasures, ov);
        } else {
            // Auto: try TAB first; if no 6/4/7-line TAB staves found, run 5-line Sheet Music OMR -> Guitar Tab!
            recognizeTabPageOffline(img, opts, detectedStrings, pageMeasures, ov);
            if (ov.systems.empty()) {
                usedSheetMusicOmr = true;
                ov = PageOverlay();
                pageMeasures.clear();
                recognizeSheetMusicPageOffline(img, opts, trackTemplate, runningHandFret, pageMeasures, ov);
            }
        }

        totalSystems += static_cast<int>(ov.systems.size());
        totalNotes += ov.notesFound;
        for (auto& m : pageMeasures)
            allMeasures.push_back(std::move(m));
        res.overlays.push_back(std::move(ov));
    }

    if (allMeasures.empty()) {
        res.errorMessage = "Bu PDF/gorselde 5 cizgili nota portesi veya TAB satiri tespit edilemedi. Hassasiyet surgu ayarini degistirin veya AI Vision modunu deneyin.";
        return res;
    }

    Song song;
    song.title = file.getFileNameWithoutExtension();
    song.artist = usedSheetMusicOmr ? "Sheet Music -> TAB Import" : "TAB Import";
    song.tempo = opts.defaultTempo;

    Track tr = (detectedStrings == 4)
        ? Track::createBass4String("Imported Bass")
        : ((detectedStrings == 7) ? Track::createGuitar7String("Imported 7-String Guitar")
                                  : Track::createGuitar6String("Imported Guitar"));
    tr.measures = std::move(allMeasures);
    song.tracks.push_back(std::move(tr));
    song.ensureUniformMeasureCount();

    res.song = std::move(song);
    res.success = true;
    res.summary = juce::String(usedSheetMusicOmr ? "Nota OMR -> TAB: " : "TAB OTR: ")
        + juce::String(res.renderedPages.size()) + " sayfa, "
        + juce::String(totalSystems) + (usedSheetMusicOmr ? " porte, " : " TAB satiri, ")
        + juce::String(res.song.getMeasureCount()) + " olcu, "
        + juce::String(totalNotes) + " nota (" + juce::String(detectedStrings) + " tel TAB'a cevrildi).";
    return res;
}

} // namespace notate
