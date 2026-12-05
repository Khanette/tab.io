#pragma once

#include "TabModel.h"
#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace notate {

class PdfImageTabImporter {
public:
    enum class SourceMode : int {
        Auto = 0,         // Detects TAB (6/4/7 lines) if present, else Sheet Music (5 lines)
        SheetMusic = 1,   // Force 5-line Standard Notation -> Guitar/Bass Tab conversion (OMR)
        Tablature = 2     // Force 6/4/7-line TAB recognition (OTR)
    };

    enum class SheetClef : int {
        GuitarTreble8vb = 0, // Standard guitar notation (written 1 octave above sounding)
        ConcertTreble = 1,   // Piano / Violin / Vocal treble clef (concert pitch, auto-fitted to guitar)
        BassClef = 2         // Bass clef (F clef)
    };

    struct Options {
        SourceMode sourceMode = SourceMode::Auto;
        SheetClef sheetClef = SheetClef::GuitarTreble8vb;
        int keySignatureFifths = 0;    // -4..+4 (0=C/Am, +1=G/Em, +2=D/Bm, +3=A/F#m, +4=E/C#m, -1=F/Dm, -2=Bb/Gm, -3=Eb/Cm)
        int expectedStrings = 0;       // 0 = Auto (6 or 4), 4 = Bass, 6 = Guitar, 7 = 7-string
        int startPage = 1;             // 1-based for PDF
        int endPage = 4;               // inclusive
        double defaultTempo = 120.0;
        int defaultTimeSigNum = 4;
        int defaultTimeSigDen = 4;
        float thresholdBias = 0.0f;    // -0.25 .. +0.25 binarization sensitivity
        bool useAiVision = false;
        juce::String geminiApiKey;
    };

    struct TabSystemDebug {
        std::vector<int> stringYs;
        int xLeft = 0;
        int xRight = 0;
        std::vector<int> barlineXs;
    };

    struct GlyphDebug {
        juce::Rectangle<int> bounds;
        juce::String text;
        int stringIndex = 0;
        float confidence = 0.0f;
    };

    struct PageOverlay {
        std::vector<TabSystemDebug> systems;
        std::vector<GlyphDebug> glyphs;
        int measuresFound = 0;
        int notesFound = 0;
        bool wasSheetMusicOMR = false;
    };

    struct Result {
        bool success = false;
        juce::String errorMessage;
        juce::String summary;
        int totalPagesInFile = 1;
        std::vector<juce::Image> renderedPages;
        std::vector<PageOverlay> overlays;
        Song song;
    };

    static Result analyzeFile(const juce::File& file, const Options& opts);

    // Renders PDF pages via Windows built-in WinRT Windows.Data.Pdf.PdfDocument
    static bool renderPdfPages(const juce::File& pdfFile,
                               int startPage,
                               int endPage,
                               std::vector<juce::Image>& outImages,
                               int& outTotalPages,
                               juce::String& errorOut);

    // Runs local offline Optical Tab Recognition (OTR) on 6/4/7-line TAB staves
    static void recognizeTabPageOffline(const juce::Image& pageImage,
                                        const Options& opts,
                                        int& detectedStringCount,
                                        std::vector<Measure>& outMeasures,
                                        PageOverlay& outOverlay);

    // Runs local offline Optical Music Recognition (OMR) on 5-line Standard Sheet Music -> Guitar/Bass Tab
    static void recognizeSheetMusicPageOffline(const juce::Image& pageImage,
                                               const Options& opts,
                                               const Track& targetTrackTemplate,
                                               int& runningHandFret,
                                               std::vector<Measure>& outMeasures,
                                               PageOverlay& outOverlay);

    // Optional Gemini AI Vision extraction (supports BOTH 5-line Sheet Music -> Tab and TAB images)
    static bool recognizePagesWithGemini(const std::vector<juce::Image>& pages,
                                         const Options& opts,
                                         Song& outSong,
                                         juce::String& errorOut);
};

} // namespace notate
