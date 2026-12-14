#include "GuitarProImporter.h"
#include <unordered_map>

namespace notate {

namespace {

class BinReader {
public:
    BinReader(const void* data, size_t size)
        : ptr(static_cast<const uint8_t*>(data)), len(size), pos(0) {}

    bool eof() const { return pos >= len; }
    size_t remaining() const { return pos < len ? (len - pos) : 0; }
    void skip(size_t n) { pos = std::min(len, pos + n); }

    uint8_t readU8() {
        if (pos + 1 > len) { pos = len; return 0; }
        return ptr[pos++];
    }

    int8_t readI8() { return static_cast<int8_t>(readU8()); }

    int16_t readI16() {
        if (pos + 2 > len) { pos = len; return 0; }
        int16_t v = static_cast<int16_t>(ptr[pos] | (ptr[pos + 1] << 8));
        pos += 2;
        return v;
    }

    int32_t readI32() {
        if (pos + 4 > len) { pos = len; return 0; }
        int32_t v = static_cast<int32_t>(
            static_cast<uint32_t>(ptr[pos]) |
            (static_cast<uint32_t>(ptr[pos + 1]) << 8) |
            (static_cast<uint32_t>(ptr[pos + 2]) << 16) |
            (static_cast<uint32_t>(ptr[pos + 3]) << 24));
        pos += 4;
        return v;
    }

    double readDouble() {
        if (pos + 8 > len) { pos = len; return 0.0; }
        double v = 0.0;
        std::memcpy(&v, ptr + pos, 8);
        pos += 8;
        return v;
    }

    // Fixed-buffer byte-sized string: 1 byte length followed by maxLen bytes
    juce::String readByteSizeString(size_t maxLen) {
        uint8_t actualLen = readU8();
        size_t toRead = std::min(maxLen, remaining());
        size_t strLen = std::min(static_cast<size_t>(actualLen), toRead);
        juce::String s = juce::String::fromUTF8(reinterpret_cast<const char*>(ptr + pos), static_cast<int>(strLen));
        pos += toRead;
        return s;
    }

    // 4-byte total size, 1-byte string length, then string bytes
    juce::String readIntByteSizeString() {
        int32_t total = readI32();
        if (total <= 0 || static_cast<size_t>(total) > remaining()) {
            if (total > 0) skip(static_cast<size_t>(total));
            return {};
        }
        uint8_t strLen = readU8();
        size_t payload = static_cast<size_t>(total - 1);
        size_t actual = std::min(static_cast<size_t>(strLen), payload);
        juce::String s = juce::String::fromUTF8(reinterpret_cast<const char*>(ptr + pos), static_cast<int>(actual));
        pos += payload;
        return s;
    }

    // 4-byte length followed by raw ASCII/UTF8 chars
    juce::String readIntSizeString() {
        int32_t total = readI32();
        if (total <= 0) return {};
        size_t toRead = std::min(static_cast<size_t>(total), remaining());
        juce::String s = juce::String::fromUTF8(reinterpret_cast<const char*>(ptr + pos), static_cast<int>(toRead));
        pos += toRead;
        return s;
    }

private:
    const uint8_t* ptr;
    size_t len;
    size_t pos;
};

Duration gpDurationToNotate(int8_t gpDur) {
    // GP duration: -2=Whole, -1=Half, 0=Quarter, 1=Eighth, 2=16th, 3=32nd, 4=64th
    switch (gpDur) {
        case -2: return Duration::Whole;
        case -1: return Duration::Half;
        case 0:  return Duration::Quarter;
        case 1:  return Duration::Eighth;
        case 2:  return Duration::Sixteenth;
        default: return Duration::ThirtySecond;
    }
}

Dynamic gpVelocityToDynamic(int8_t gpVel) {
    switch (gpVel) {
        case 1: return Dynamic::PPP;
        case 2: return Dynamic::PP;
        case 3: return Dynamic::P;
        case 4: return Dynamic::MP;
        case 5: return Dynamic::MF;
        case 6: return Dynamic::F;
        case 7: return Dynamic::FF;
        case 8: return Dynamic::FFF;
        default: return Dynamic::MF;
    }
}

void skipBend(BinReader& r, Note& note) {
    uint8_t bendType = r.readU8();
    int32_t bendValue = r.readI32();
    int32_t numPoints = r.readI32();
    int32_t maxVal = bendValue;
    std::vector<BendPoint> parsedPoints;
    bool anyVib = false;
    for (int32_t i = 0; i < numPoints && !r.eof(); ++i) {
        int32_t pos = r.readI32(); // GP position 0..60
        int32_t val = r.readI32(); // GP value: 100 = 1 full step (2 semitones), 25 = 1/4 step (0.5 st)
        uint8_t vib = r.readU8();
        maxVal = std::max(maxVal, val);
        BendPoint bp;
        bp.position = std::clamp(static_cast<float>(pos) / 60.0f, 0.0f, 1.0f);
        bp.semitones = std::clamp(static_cast<float>(val) / 50.0f, 0.0f, 6.0f);
        bp.vibrato = (vib != 0);
        if (bp.vibrato) anyVib = true;
        parsedPoints.push_back(bp);
    }
    // GP value: 100 = 1 full step (2 semitones), 50 = half step (1 semitone)
    float semitones = static_cast<float>(maxVal) / 50.0f;
    if (semitones > 0.1f) {
        note.bendSemitones = std::clamp(semitones, 0.25f, 6.0f);
        note.bendVibratoOnPeak = anyVib;
        if (parsedPoints.size() >= 2)
            note.bendPoints = std::move(parsedPoints);
        switch (bendType) {
            case 2: note.bendType = BendType::BendRelease; break;
            case 3: note.bendType = BendType::BendReleaseBend; break;
            case 4: note.bendType = BendType::PreBend; break;
            case 5: note.bendType = BendType::PreBendRelease; break;
            default: note.bendType = !note.bendPoints.empty() ? Note::inferBendTypeFromPoints(note.bendPoints) : BendType::Bend; break;
        }
    }
}

void skipChordDiagram(BinReader& r, int majorVer) {
    uint8_t header = r.readU8();
    if (header == 0) {
        r.readIntByteSizeString();
        int32_t firstFret = r.readI32();
        if (firstFret != 0) {
            for (int i = 0; i < 6; ++i) r.readI32();
        }
    } else {
        if (majorVer == 3) {
            r.skip(25);
            r.readByteSizeString(34);
            r.readI32(); // firstFret
            for (int i = 0; i < 6; ++i) r.readI32();
            r.skip(36);
        } else {
            // GP4 / GP5 new chord diagram format (16 barres + 7 omissions + 1 blank = 24 bytes, then 7 fingering + 1 show)
            r.skip(16);
            r.readByteSizeString(21);
            r.skip(4);
            r.readI32(); // firstFret
            for (int i = 0; i < 7; ++i) r.readI32();
            r.skip(24); // barres (16) + omissions (7) + blank (1)
            r.skip(7);  // fingering
            r.skip(1);  // show fingering
        }
    }
}

void skipMixTableChange(BinReader& r, int majorVer, int minorVer) {
    int8_t instrument = r.readI8();
    if (majorVer >= 5) {
        r.skip(16); // RSE bank
    }
    int8_t volume = r.readI8();
    int8_t pan = r.readI8();
    int8_t chorus = r.readI8();
    int8_t reverb = r.readI8();
    int8_t phaser = r.readI8();
    int8_t tremolo = r.readI8();
    if (majorVer >= 5) {
        r.readIntByteSizeString(); // tempo name
    }
    int32_t tempo = r.readI32();

    if (volume >= 0) r.readI8();
    if (pan >= 0) r.readI8();
    if (chorus >= 0) r.readI8();
    if (reverb >= 0) r.readI8();
    if (phaser >= 0) r.readI8();
    if (tremolo >= 0) r.readI8();
    if (tempo >= 0) {
        r.readI8(); // duration
        if (majorVer >= 5 && minorVer >= 1)
            r.readU8(); // hide tempo
    }
    if (majorVer >= 4)
        r.readU8(); // apply to all tracks
    if (majorVer >= 5) {
        r.readU8(); // wah
        if (minorVer >= 1) {
            r.readIntByteSizeString();
            r.readIntByteSizeString();
        }
    }
    (void)instrument;
}

void readNoteEffects(BinReader& r, Note& note, int majorVer) {
    uint8_t flags1 = r.readU8();
    uint8_t flags2 = (majorVer >= 4) ? r.readU8() : 0;

    if (flags1 & 0x01) skipBend(r, note);
    if (flags1 & 0x10) {
        // Grace note
        r.readI8(); // fret
        r.readI8(); // dynamic
        r.readI8(); // transition
        r.readI8(); // duration
        if (majorVer >= 5) r.readU8(); // flags
    }
    if (flags2 & 0x04) {
        // Tremolo picking
        r.readI8();
    }
    if (flags2 & 0x08) {
        // Slide
        int8_t s = r.readI8();
        if (majorVer >= 5) {
            if (s & 1) note.slideType = SlideType::ShiftSlide;
            else if (s & 2) note.slideType = SlideType::LegatoSlide;
            else if (s & 4) note.slideType = SlideType::SlideOutDown;
            else if (s & 8) note.slideType = SlideType::SlideOutUp;
            else if (s & 16) note.slideType = SlideType::SlideInBelow;
            else if (s & 32) note.slideType = SlideType::SlideInAbove;
        } else {
            if (s == 1) note.slideType = SlideType::ShiftSlide;
            else if (s == 2) note.slideType = SlideType::LegatoSlide;
            else if (s == 3) note.slideType = SlideType::SlideOutDown;
            else if (s == 4) note.slideType = SlideType::SlideOutUp;
            else if (s == -1) note.slideType = SlideType::SlideInBelow;
            else if (s == -2) note.slideType = SlideType::SlideInAbove;
        }
    }
    if (flags2 & 0x10) {
        // Harmonics
        int8_t h = r.readI8();
        if (h == 1) note.harmonicType = HarmonicType::Natural;
        else if (h == 2) {
            note.harmonicType = HarmonicType::Artificial;
            if (majorVer >= 5) r.skip(3);
        } else if (h == 3) {
            note.harmonicType = HarmonicType::Tap;
            if (majorVer >= 5) r.readI8();
        } else if (h == 4) {
            note.harmonicType = HarmonicType::Pinch;
        } else if (h == 5) {
            note.harmonicType = HarmonicType::Natural;
        }
    }
    if (flags2 & 0x20) {
        // Trill
        r.readI8();
        r.readI8();
    }

    if (flags1 & 0x02) note.isHammerOnPullOff = true;
    if (flags1 & 0x08) note.isLetRing = true;
    if (flags2 & 0x01) note.isStaccato = true;
    if (flags2 & 0x02) note.isPalmMute = true;
    if (flags2 & 0x40) note.isVibrato = true;
}

Note readNote(BinReader& r, int stringIdx, int majorVer) {
    Note note;
    note.stringIndex = stringIdx;

    uint8_t flags = r.readU8();
    note.isHeavyAccent = (flags & 0x02) != 0;
    note.isGhost = (flags & 0x04) != 0;
    note.isAccent = (flags & 0x40) != 0;

    if (flags & 0x20) {
        uint8_t noteType = r.readU8();
        if (noteType == 2) note.isTied = true;
        else if (noteType == 3) note.isDead = true;
    }
    if (majorVer < 5 && (flags & 0x01)) {
        r.readI8(); // time-independent duration
        r.readI8(); // tuplet
    }
    if (flags & 0x10) {
        note.dynamic = gpVelocityToDynamic(r.readI8());
    }
    if (flags & 0x20) {
        int8_t fret = r.readI8();
        note.fret = std::max(0, static_cast<int>(fret));
    }
    if (flags & 0x80) {
        r.readI8(); // left fingering
        r.readI8(); // right fingering
    }
    if (majorVer >= 5) {
        if (flags & 0x01) r.readDouble(); // duration percent
        /* flags2 */ r.readU8();
    }
    if (flags & 0x08) {
        readNoteEffects(r, note, majorVer);
    }

    return note;
}

Beat readBeat(BinReader& r, int stringCount, int majorVer, int minorVer) {
    Beat beat;
    uint8_t flags = r.readU8();

    if (flags & 0x40) {
        uint8_t status = r.readU8();
        beat.isRest = (status == 0x00 || status == 0x02);
    }

    beat.duration = gpDurationToNotate(r.readI8());
    beat.isDotted = (flags & 0x01) != 0;

    if (flags & 0x20) {
        int32_t tuplet = r.readI32();
        if (tuplet == 3) { beat.tupletNumerator = 3; beat.tupletDenominator = 2; }
        else if (tuplet == 5) { beat.tupletNumerator = 5; beat.tupletDenominator = 4; }
        else if (tuplet == 6) { beat.tupletNumerator = 6; beat.tupletDenominator = 4; }
        else if (tuplet == 7) { beat.tupletNumerator = 7; beat.tupletDenominator = 4; }
    }

    if (flags & 0x02) skipChordDiagram(r, majorVer);
    if (flags & 0x04) beat.textAnnotation = r.readIntByteSizeString();

    if (flags & 0x08) {
        // Beat effects
        uint8_t ef1 = r.readU8();
        uint8_t ef2 = (majorVer >= 4) ? r.readU8() : 0;
        if (ef1 & 0x20) {
            uint8_t tap = r.readU8();
            if (majorVer == 3) r.readI32();
            (void)tap;
        }
        if (ef2 & 0x04) {
            Note dummy;
            skipBend(r, dummy); // tremolo bar
        }
        if (ef1 & 0x40) {
            int8_t up = r.readI8();
            int8_t down = r.readI8();
            beat.upstroke = up > 0;
            beat.downstroke = down > 0;
        }
        if (ef2 & 0x02) {
            r.readI8(); // pickstroke
        }
    }

    if (flags & 0x10) {
        skipMixTableChange(r, majorVer, minorVer);
    }

    uint8_t stringFlags = r.readU8();
    for (int s = 6; s >= 0; --s) {
        if (stringFlags & (1 << s)) {
            int strIdx = 6 - s;
            Note n = readNote(r, strIdx, majorVer);
            if (strIdx >= 0 && strIdx < stringCount)
                beat.notes.push_back(n);
        }
    }

    if (majorVer >= 5) {
        uint16_t flags2 = static_cast<uint16_t>(r.readI16());
        if (flags2 & 0x0800)
            r.readU8(); // break secondary beams
    }

    if (beat.notes.empty())
        beat.isRest = true;

    return beat;
}

} // namespace

bool GuitarProImporter::importFile(const juce::File& file, Song& outSong, juce::String& errorOut) {
    auto ext = file.getFileExtension().toLowerCase();
    if (ext == ".gp" || ext == ".gpx") {
        if (importGp7Zip(file, outSong, errorOut))
            return true;
        // Fallback check if not zip
        if (ext == ".gpx") {
            errorOut = "GPX (BCFZ sikistirmali) dosya formati yerine .gp (GP7/8) veya .gp5/.gp4/.gp3 kullanabilirsiniz.";
            return false;
        }
        return false;
    }

    juce::MemoryBlock data;
    if (!file.loadFileAsData(data)) {
        errorOut = "Dosya okunamadi.";
        return false;
    }
    return importGpBinary(data, outSong, errorOut);
}

bool GuitarProImporter::importGpBinary(const juce::MemoryBlock& data, Song& outSong, juce::String& errorOut) {
    BinReader r(data.getData(), data.getSize());
    juce::String versionStr = r.readByteSizeString(30);

    int majorVer = 0;
    int minorVer = 0;
    if (versionStr.contains("v3.")) { majorVer = 3; minorVer = 0; }
    else if (versionStr.contains("v4.")) { majorVer = 4; minorVer = 0; }
    else if (versionStr.contains("v5.1")) { majorVer = 5; minorVer = 1; }
    else if (versionStr.contains("v5.")) { majorVer = 5; minorVer = 0; }
    else {
        errorOut = "Desteklenmeyen Guitar Pro surumu: " + versionStr;
        return false;
    }

    Song song;
    // Song Info
    song.title = r.readIntByteSizeString();
    /* subtitle */ r.readIntByteSizeString();
    song.artist = r.readIntByteSizeString();
    song.album = r.readIntByteSizeString();
    if (majorVer >= 5) /* words */ r.readIntByteSizeString();
    /* author */ r.readIntByteSizeString();
    /* copyright */ r.readIntByteSizeString();
    /* tabber */ r.readIntByteSizeString();
    /* instructions */ r.readIntByteSizeString();

    int32_t noticeLines = r.readI32();
    for (int32_t i = 0; i < noticeLines && !r.eof(); ++i)
        r.readIntByteSizeString();

    if (majorVer <= 4)
        r.readU8(); // triplet feel

    // Lyrics (GP4+)
    if (majorVer >= 4) {
        r.readI32(); // lyrics track
        for (int i = 0; i < 5; ++i) {
            r.readI32(); // start bar
            r.readIntSizeString();
        }
    }

    // GP5 RSE master effects & page setup
    if (majorVer >= 5) {
        if (minorVer >= 1)
            r.skip(19); // RSE master effect (volume, reverb, 10-band EQ + gain)
        // Page setup
        r.skip(28); // width, height, 4 margins, size proportion
        r.skip(2);  // header/footer flags
        for (int i = 0; i < 10; ++i)
            r.readIntByteSizeString();
    }

    // Tempo
    if (majorVer >= 5)
        r.readIntByteSizeString(); // tempo label
    int32_t tempo = r.readI32();
    song.tempo = std::clamp(static_cast<double>(tempo), 25.0, 340.0);
    if (majorVer >= 5 && minorVer >= 1)
        r.readU8(); // hide tempo

    // Key signature + octave
    r.readI32(); // key
    if (majorVer >= 4)
        r.readU8(); // octave

    // 64 MIDI channels (12 bytes each)
    struct GpChannelInfo { int instrument = 0; uint8_t vol = 100; uint8_t pan = 64; };
    std::vector<GpChannelInfo> channels(64);
    for (int i = 0; i < 64; ++i) {
        channels[static_cast<size_t>(i)].instrument = r.readI32();
        channels[static_cast<size_t>(i)].vol = r.readU8();
        channels[static_cast<size_t>(i)].pan = r.readU8();
        r.skip(6); // chorus, reverb, phaser, tremolo, 2 blank
    }

    if (majorVer >= 5) {
        r.skip(38); // directions (19 x i16)
        r.readI32(); // master reverb
    }

    int32_t measureCount = r.readI32();
    int32_t trackCount = r.readI32();

    if (measureCount <= 0 || measureCount > 2000 || trackCount <= 0 || trackCount > 64) {
        errorOut = "Guitar Pro dosya basligi gecersiz veya bozuk.";
        return false;
    }

    // Measure Headers
    struct MeasHeader {
        int num = 4;
        int den = 4;
        bool repeatStart = false;
        bool repeatEnd = false;
        int repeatCount = 2;
        juce::String marker;
    };
    std::vector<MeasHeader> headers(static_cast<size_t>(measureCount));
    int curNum = 4, curDen = 4;

    for (int m = 0; m < measureCount && !r.eof(); ++m) {
        if (m > 0 && majorVer >= 5)
            r.readU8(); // GP5 blank byte between measure headers
        uint8_t flags = r.readU8();
        if (flags & 0x01) curNum = std::max(1, static_cast<int>(r.readI8()));
        if (flags & 0x02) curDen = std::max(1, static_cast<int>(r.readI8()));
        headers[static_cast<size_t>(m)].num = curNum;
        headers[static_cast<size_t>(m)].den = curDen;
        headers[static_cast<size_t>(m)].repeatStart = (flags & 0x04) != 0;
        if (flags & 0x08) {
            int8_t rc = r.readI8();
            headers[static_cast<size_t>(m)].repeatEnd = true;
            headers[static_cast<size_t>(m)].repeatCount = std::max(2, static_cast<int>(rc) + (majorVer >= 5 ? 0 : 1));
        }
        if (majorVer < 5 && (flags & 0x10)) r.readU8(); // alt ending
        if (flags & 0x20) {
            headers[static_cast<size_t>(m)].marker = r.readIntByteSizeString();
            r.skip(4); // marker color
        }
        if (majorVer >= 5 && (flags & 0x10)) r.readU8(); // alt ending (after marker in GP5)
        if (flags & 0x40) {
            r.readI8(); // key
            r.readI8(); // minor
        }
        if (majorVer >= 5) {
            if (flags & 0x03) r.skip(4); // beam eighth notes
            if ((flags & 0x10) == 0) r.readU8(); // placeholder
            r.readU8(); // triplet feel
        }
    }

    // Tracks
    song.tracks.clear();
    for (int t = 0; t < trackCount && !r.eof(); ++t) {
        if (majorVer >= 5 && (t == 0 || minorVer == 0))
            r.readU8(); // blank byte

        uint8_t flags = r.readU8();
        Track tr;
        tr.id = juce::Uuid().toString();
        tr.isPercussion = (flags & 0x01) != 0;
        tr.name = r.readByteSizeString(40);
        if (tr.name.isEmpty()) tr.name = "Track " + juce::String(t + 1);

        int32_t strCount = std::clamp(r.readI32(), 1, 7);
        tr.stringTuning.clear();
        for (int s = 0; s < 7; ++s) {
            int32_t tuning = r.readI32();
            if (s < strCount)
                tr.stringTuning.push_back(std::clamp(static_cast<int>(tuning), 12, 108));
        }

        /* port */ r.readI32();
        int32_t chIdx = r.readI32();
        /* chEffects */ r.readI32();
        int32_t rawFrets = r.readI32();
        tr.fretCount = tr.isPercussion ? 127 : std::clamp(static_cast<int>(rawFrets), 12, 30);
        tr.capo = std::clamp(static_cast<int>(r.readI32()), 0, 12);
        uint8_t cr = r.readU8(), cg = r.readU8(), cb = r.readU8();
        r.readU8(); // alpha/unused
        tr.colour = juce::Colour(cr, cg, cb).withMultipliedSaturation(0.9f).brighter(0.25f);
        if (tr.colour.getBrightness() < 0.35f)
            tr.colour = juce::Colour(0xff4ea8de);

        tr.midiChannel = tr.isPercussion ? 10 : std::clamp(static_cast<int>(chIdx), 1, 16);
        if (tr.isPercussion)
            tr.clef = ClefType::Percussion;
        else if (!tr.stringTuning.empty() && tr.stringTuning.back() <= 34)
            tr.clef = ClefType::Bass;
        else
            tr.clef = ClefType::TrebleGuitar;

        tr.fxPlugins.resize(4);

        if (majorVer >= 5) {
            r.skip(2);  // flags2
            r.readU8(); // auto accentuation
            r.readU8(); // midi bank
            r.readU8(); // humanize
            r.skip(12); // 3x i32
            r.skip(12); // unknown 12 bytes
            r.skip(2);  // RSE instrument effect
            r.skip(16); // RSE instrument (i32 instrument, unknown, soundbank, effectNumber)
            if (minorVer >= 1) {
                r.skip(4); // 4-band EQ (3 bands + gain)
                r.readIntByteSizeString(); // effect name
                r.readIntByteSizeString(); // effect category
            }
        }

        tr.measures.resize(static_cast<size_t>(measureCount));
        song.tracks.push_back(std::move(tr));
    }

    if (majorVer >= 5)
        r.skip(minorVer >= 1 ? 1 : 2);

    // Measures x Tracks data
    for (int m = 0; m < measureCount && !r.eof(); ++m) {
        for (int t = 0; t < trackCount && t < static_cast<int>(song.tracks.size()) && !r.eof(); ++t) {
            auto& track = song.tracks[static_cast<size_t>(t)];
            if (m >= static_cast<int>(track.measures.size())) continue;
            auto& meas = track.measures[static_cast<size_t>(m)];
            const auto& hdr = headers[static_cast<size_t>(m)];
            meas.timeSigNumerator = hdr.num;
            meas.timeSigDenominator = hdr.den;
            meas.repeatStart = hdr.repeatStart;
            meas.repeatEnd = hdr.repeatEnd;
            meas.repeatCount = hdr.repeatCount;
            meas.markerText = hdr.marker;

            int voices = (majorVer >= 5) ? 2 : 1;
            for (int v = 0; v < voices && !r.eof(); ++v) {
                int32_t beatCount = r.readI32();
                if (beatCount < 0 || beatCount > 256)
                    break;
                for (int b = 0; b < beatCount && !r.eof(); ++b) {
                    Beat beat = readBeat(r, track.getStringCount(), majorVer, minorVer);
                    if (v == 0) // Keep voice 1
                        meas.beats.push_back(std::move(beat));
                }
            }
            if (majorVer >= 5)
                r.readU8(); // line break
        }
    }

    if (song.tracks.empty()) {
        errorOut = "Guitar Pro dosyasinda kanal bulunamadi.";
        return false;
    }

    for (auto& tr : song.tracks) {
        for (auto& meas : tr.measures) {
            if (meas.beats.empty())
                meas.normalizeToCapacity();
        }
    }

    if (song.title.isEmpty())
        song.title = "Imported Guitar Pro";

    song.ensureUniformMeasureCount();
    outSong = std::move(song);
    return true;
}

bool GuitarProImporter::importGp7Zip(const juce::File& file, Song& outSong, juce::String& errorOut) {
    juce::ZipFile zip(file);
    int idx = zip.getIndexOfFileName("Content/score.gpif");
    if (idx < 0) {
        errorOut = "GP7/GP8 ZIP icinde Content/score.gpif bulunamadi.";
        return false;
    }

    std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(idx));
    if (!stream) {
        errorOut = "score.gpif okunamadi.";
        return false;
    }

    auto xmlText = stream->readEntireStreamAsString();
    auto root = juce::XmlDocument::parse(xmlText);
    if (!root) {
        errorOut = "score.gpif XML ayristirilamadi.";
        return false;
    }

    Song song;
    if (auto* scoreEl = root->getChildByName("Score")) {
        song.title = scoreEl->getChildElementAllSubText("Title", "Imported GP");
        song.artist = scoreEl->getChildElementAllSubText("Artist", "");
        song.album = scoreEl->getChildElementAllSubText("Album", "");
    }

    // Parse tempo from MasterTrack/Automations
    if (auto* mt = root->getChildByName("MasterTrack")) {
        if (auto* autos = mt->getChildByName("Automations")) {
            for (auto* a : autos->getChildWithTagNameIterator("Automation")) {
                if (a->getChildElementAllSubText("Type", "") == "Tempo") {
                    auto val = a->getChildElementAllSubText("Value", "120 2");
                    double bpm = val.upToFirstOccurrenceOf(" ", false, false).getDoubleValue();
                    if (bpm >= 20.0 && bpm <= 350.0) {
                        song.tempo = bpm;
                        break;
                    }
                }
            }
        }
    }

    // Index lookup tables: Notes, Beats, Rhythms, Voices, Bars
    std::unordered_map<int, juce::XmlElement*> notesMap, beatsMap, rhythmsMap, voicesMap, barsMap;

    auto indexCollection = [](juce::XmlElement* parent, const char* childTag, std::unordered_map<int, juce::XmlElement*>& map) {
        if (!parent) return;
        for (auto* el : parent->getChildWithTagNameIterator(childTag))
            map[el->getIntAttribute("id", -1)] = el;
    };

    indexCollection(root->getChildByName("Notes"), "Note", notesMap);
    indexCollection(root->getChildByName("Beats"), "Beat", beatsMap);
    indexCollection(root->getChildByName("Rhythms"), "Rhythm", rhythmsMap);
    indexCollection(root->getChildByName("Voices"), "Voice", voicesMap);
    indexCollection(root->getChildByName("Bars"), "Bar", barsMap);

    // MasterBars -> bars per track
    struct MasterBarInfo { int num = 4; int den = 4; std::vector<int> barIds; };
    std::vector<MasterBarInfo> masterBars;
    if (auto* mbs = root->getChildByName("MasterBars")) {
        for (auto* mb : mbs->getChildWithTagNameIterator("MasterBar")) {
            MasterBarInfo info;
            auto timeStr = mb->getChildElementAllSubText("Time", "4/4");
            info.num = std::max(1, timeStr.upToFirstOccurrenceOf("/", false, false).getIntValue());
            info.den = std::max(1, timeStr.fromFirstOccurrenceOf("/", false, false).getIntValue());
            auto barsStr = mb->getChildElementAllSubText("Bars", "").trim();
            juce::StringArray tokens;
            tokens.addTokens(barsStr, " \t\r\n", "");
            tokens.removeEmptyStrings(true);
            for (const auto& tok : tokens)
                info.barIds.push_back(tok.getIntValue());
            masterBars.push_back(std::move(info));
        }
    }

    auto parseNoteVal = [](const juce::String& nv) -> Duration {
        if (nv == "Whole") return Duration::Whole;
        if (nv == "Half") return Duration::Half;
        if (nv == "Quarter") return Duration::Quarter;
        if (nv == "Eighth") return Duration::Eighth;
        if (nv == "16th") return Duration::Sixteenth;
        return Duration::ThirtySecond;
    };

    // Tracks
    if (auto* tracksEl = root->getChildByName("Tracks")) {
        int tIdx = 0;
        for (auto* trEl : tracksEl->getChildWithTagNameIterator("Track")) {
            bool isDrumTrack = false;
            if (auto* instSet = trEl->getChildByName("InstrumentSet")) {
                auto instType = instSet->getChildElementAllSubText("Type", "").toLowerCase();
                if (instType.contains("drum") || instType.contains("percussion"))
                    isDrumTrack = true;
            }
            if (auto* midiConn = trEl->getChildByName("MidiConnection")) {
                int pCh = midiConn->getChildElementAllSubText("PrimaryChannel", "0").getIntValue();
                if (pCh == 9) isDrumTrack = true; // 0-based MIDI Ch 10
            }

            auto trName = trEl->getChildElementAllSubText("Name", "Track " + juce::String(tIdx + 1));
            Track track = isDrumTrack ? Track::createDrums(trName) : Track::createGuitar6String(trName);
            if (!isDrumTrack)
                track.midiChannel = std::clamp(tIdx + 1 == 10 ? 11 : tIdx + 1, 1, 16);

            // Tuning from Properties -> Property[name="Tuning"] -> Pitches
            if (!isDrumTrack) {
                if (auto* staves = trEl->getChildByName("Staves")) {
                    if (auto* staff = staves->getChildByName("Staff")) {
                        if (auto* props = staff->getChildByName("Properties")) {
                            for (auto* prop : props->getChildWithTagNameIterator("Property")) {
                                if (prop->getStringAttribute("name") == "Tuning") {
                                    auto pitches = prop->getChildElementAllSubText("Pitches", "").trim();
                                    juce::StringArray nums;
                                    nums.addTokens(pitches, " \t\r\n", "");
                                    nums.removeEmptyStrings(true);
                                    if (nums.size() >= 4) {
                                        track.stringTuning.clear();
                                        // GPIF lists lowest to highest string; Notate stores highest (0) to lowest
                                        for (int i = nums.size() - 1; i >= 0; --i)
                                            track.stringTuning.push_back(nums[i].getIntValue());
                                    }
                                }
                            }
                        }
                    }
                }

                if (!track.stringTuning.empty() && track.stringTuning.back() <= 34)
                    track.clef = ClefType::Bass;
            }

            for (const auto& mb : masterBars) {
                Measure meas;
                meas.timeSigNumerator = mb.num;
                meas.timeSigDenominator = mb.den;

                if (tIdx < static_cast<int>(mb.barIds.size())) {
                    auto barIt = barsMap.find(mb.barIds[static_cast<size_t>(tIdx)]);
                    if (barIt != barsMap.end()) {
                        auto voicesStr = barIt->second->getChildElementAllSubText("Voices", "").trim();
                        int firstVoiceId = voicesStr.isNotEmpty() ? voicesStr.upToFirstOccurrenceOf(" ", false, false).getIntValue() : -1;
                        auto voiceIt = voicesMap.find(firstVoiceId);
                        if (voiceIt != voicesMap.end()) {
                            auto beatsStr = voiceIt->second->getChildElementAllSubText("Beats", "").trim();
                            juce::StringArray bToks;
                            bToks.addTokens(beatsStr, " \t\r\n", "");
                            bToks.removeEmptyStrings(true);
                            for (const auto& bt : bToks) {
                                auto bIt = beatsMap.find(bt.getIntValue());
                                if (bIt == beatsMap.end()) continue;
                                auto* beatEl = bIt->second;

                                Beat beat;
                                if (auto* rRef = beatEl->getChildByName("Rhythm")) {
                                    auto rIt = rhythmsMap.find(rRef->getIntAttribute("ref", -1));
                                    if (rIt != rhythmsMap.end()) {
                                        beat.duration = parseNoteVal(rIt->second->getChildElementAllSubText("NoteValue", "Quarter"));
                                        if (auto* dot = rIt->second->getChildByName("AugmentationDot"))
                                            beat.isDotted = dot->getIntAttribute("count", 0) > 0;
                                        if (auto* tup = rIt->second->getChildByName("PrimaryTuplet")) {
                                            beat.tupletNumerator = std::max(1, tup->getIntAttribute("num", 1));
                                            beat.tupletDenominator = std::max(1, tup->getIntAttribute("den", 1));
                                        }
                                    }
                                }

                                auto notesStr = beatEl->getChildElementAllSubText("Notes", "").trim();
                                juce::StringArray nToks;
                                nToks.addTokens(notesStr, " \t\r\n", "");
                                nToks.removeEmptyStrings(true);
                                for (const auto& nt : nToks) {
                                    auto nIt = notesMap.find(nt.getIntValue());
                                    if (nIt == notesMap.end()) continue;
                                    auto* noteEl = nIt->second;

                                    Note n;
                                    int gpString = 0;
                                    int gpMidi = -1;
                                    if (auto* props = noteEl->getChildByName("Properties")) {
                                        for (auto* p : props->getChildWithTagNameIterator("Property")) {
                                            auto pname = p->getStringAttribute("name");
                                            if (pname == "String") gpString = p->getChildElementAllSubText("String", "0").getIntValue();
                                            else if (pname == "Fret") n.fret = p->getChildElementAllSubText("Fret", "0").getIntValue();
                                            else if (pname == "Midi") gpMidi = p->getChildElementAllSubText("Midi", "-1").getIntValue();
                                            else if (pname == "PalmMuted") n.isPalmMute = true;
                                            else if (pname == "Muted") n.isDead = true;
                                            else if (pname == "HopoOrigin") n.isHammerOnPullOff = true;
                                            else if (pname == "Slide") n.slideType = SlideType::LegatoSlide;
                                            else if (pname == "Bended") {
                                                n.bendType = BendType::Bend;
                                                n.bendSemitones = 2.0f;
                                            } else if (pname == "HarmonicType") {
                                                n.harmonicType = HarmonicType::Natural;
                                            }
                                        }
                                    }
                                    if (auto* tie = noteEl->getChildByName("Tie")) {
                                        if (tie->getStringAttribute("destination") == "true")
                                            n.isTied = true;
                                    }
                                    if (noteEl->getChildByName("Vibrato") != nullptr)
                                        n.isVibrato = true;
                                    if (noteEl->getChildByName("LetRing") != nullptr)
                                        n.isLetRing = true;

                                    if (track.isPercussion) {
                                        int gm = (gpMidi >= 27 && gpMidi <= 87) ? gpMidi : std::clamp(n.fret, 27, 87);
                                        int lane = 3;
                                        if (gm == 35 || gm == 36) lane = 5;
                                        else if (gm == 42 || gm == 44 || gm == 46) lane = 1;
                                        else if (gm == 37 || gm == 38 || gm == 39 || gm == 40) lane = 3;
                                        else if (gm == 41 || gm == 43 || gm == 45) lane = 4;
                                        else if (gm == 47 || gm == 48 || gm == 50) lane = 2;
                                        else if (gm >= 49) lane = 0;
                                        for (int attempt = 0; attempt < track.getStringCount(); ++attempt) {
                                            int cand = (lane + attempt) % track.getStringCount();
                                            if (beat.findNoteOnString(cand) == nullptr) { lane = cand; break; }
                                        }
                                        n.stringIndex = lane;
                                        n.fret = gm;
                                    } else {
                                        // GPIF string 0 is lowest string; invert to Notate (0 = highest)
                                        n.stringIndex = std::clamp(track.getStringCount() - 1 - gpString, 0, track.getStringCount() - 1);
                                    }
                                    // Avoid duplicate notes on the same string
                                    if (beat.findNoteOnString(n.stringIndex) == nullptr)
                                        beat.notes.push_back(n);
                                }

                                std::sort(beat.notes.begin(), beat.notes.end(), [](const Note& a, const Note& b) {
                                    return a.stringIndex < b.stringIndex;
                                });

                                if (beat.notes.empty())
                                    beat.isRest = true;
                                meas.beats.push_back(std::move(beat));
                            }
                        }
                    }
                }
                if (meas.beats.empty())
                    meas.normalizeToCapacity();
                track.measures.push_back(std::move(meas));
            }

            song.tracks.push_back(std::move(track));
            ++tIdx;
        }
    }

    if (song.tracks.empty()) {
        errorOut = "GP7/GP8 dosyasinda kanal bulunamadi.";
        return false;
    }

    song.ensureUniformMeasureCount();
    outSong = std::move(song);
    return true;
}

} // namespace notate
