<p align="center">
  <img src="assets/tab_io_icon.png" alt="tab.io logo" width="112" />
</p>

<h1 align="center">tab.io</h1>

<p align="center">
  <strong>Guitar Pro-style Tablature, Standard Notation & Real-Time VST2/VST3 Studio for Windows</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/status-Early%20Alpha%20(v0.2.0)-f2a93b?style=for-the-badge" alt="Early Alpha" />
  <img src="https://img.shields.io/badge/platform-Windows%20x64-5992ff?style=for-the-badge" alt="Windows x64" />
  <img src="https://img.shields.io/badge/C%2B%2B17-JUCE%207.0.12-34c77b?style=for-the-badge" alt="C++17 + JUCE 7" />
  <img src="https://img.shields.io/badge/VST2%20%2F%20VST3-Real--Time%20Host-75b8ff?style=for-the-badge" alt="VST2/VST3 Host" />
</p>

> [!WARNING]
> **Early Version / Active Development (Erken Sürüm — Geliştirme Aşamasında)**
>
> **EN:** `tab.io` is currently in an **early preview stage (`v0.2.0-alpha`)** and is **actively being developed**. New features, UI refinements, notation improvements, and bug fixes are continuously being added. You may encounter rough edges or unfinished behaviors — feedback and issue reports are always welcome!
>
> **TR:** `tab.io` şu anda **erken geliştirme aşamasında (`v0.2.0-alpha`)** olup **aktif olarak geliştirilmeye devam edilmektedir**. Yeni özellikler, arayüz iyileştirmeleri ve hata düzeltmeleri düzenli olarak eklenmektedir. Erken sürüm olduğu için ufak eksikler veya hatalarla karşılaşabilirsiniz — geri bildirimleriniz ve hata bildirimleriniz her zaman değerlidir!

---

## What is tab.io? / tab.io Nedir?

**tab.io** is a fast, native Windows x64 (`C++17` + `JUCE 7`) Guitar Pro-inspired tablature and standard notation studio built from the ground up around **real-time VST2/VST3 hosting**. Instead of relying on dated soundfonts, every track runs directly through your own **VSTi instruments** (Kontakt, Shreddage 3, Orange Tree Evolution, Ample Guitar, Odin II, Superior Drummer, etc.) and a **4-slot VST/VST3 FX chain** (amp sims, cab IRs, EQ, reverb).

**tab.io**, dahili yapay ses bankaları yerine tüm kanalları doğrudan **gerçek zamanlı VST2/VST3 enstrümanlar ve 4 slotlu efekt zincirleri** (amfi simülasyonları, kabin IR, EQ, reverb) ile çalan, Guitar Pro iş akışından ilham alan native bir Windows x64 (`C++17` + `JUCE 7`) tab ve nota stüdyosudur.

---

## Download (Windows x64)

Grab the latest pre-built Windows x64 binary directly from the **[Releases](https://github.com/Khanette/tab.io/releases)** page — no installation required (`tab.io.exe` is portable).

> **Note:** On first launch, open **Settings → VST / VST3 Plugin Scanner & Manager** to scan your installed VST2/VST3 plugins, and **Settings → Audio Device Settings** to select your WASAPI / DirectSound output device.

---

## Key Features / Öne Çıkan Özellikler

### Real-Time VST2/VST3 Hosting & Audio Engine
- **Per-Track Instrument + 4-Slot FX Chain (`AudioProcessorGraph`)**: Load any VST2 or VST3 instrument and up to 4 real-time effects per track with native plugin GUI windows, bypass toggles, live stereo metering, and full plugin preset/state persistence inside project files (`.tabio`).
- **Cached VST Scanner & Manager**: Scans standard VST3/VST2 directories plus custom folders, or lets you load a specific `.vst3` / `.dll` file directly.
- **WAV Audio Export (`Ctrl+E`)**: Render your song straight through your active VST instruments and FX chains to **16 / 24 / 32-bit WAV** (44.1–96 kHz), with both Fast Offline and **1x Real-Time** (Kontakt DFD-friendly) render modes, tail padding, and optional normalization.
- **Guitar VST Articulation & Keyswitch Mapper**: Built-in 1:1 presets for **Orange Tree Evolution** (Velocity Ranges + MIDI Guitar per-string mode), **Impact Soundworks Shreddage 3** (TACT Keyswitches `C-1..A-1` & Velocity Split), **Ample Guitar**, and **Odin II**, plus full custom keyswitch, pitch-bend range, CC#1 vibrato, and CC#64 let-ring mapping.

### Guitar Pro-Style Dual Score Editor (Standard Notation + TAB + Drums)
- **Welcome Start Page**: Clean Guitar Pro 8-inspired start screen with Recent Files, Local Files, Templates, Examples, and live sheet preview.
- **Full Multi-Instrument Support**: 6/7/8-string guitars (Standard E, Drop D, Eb, D Standard, Drop C, Open G/D, DADGAD, custom per-string tuning, capo), 4/5-string bass guitars, **Turkish & Arabic Fretless Oud (Ud)** (with authentic double-course fretless neck, rosette, and Bolahenk / Arabic tunings), and full **GM Drums / Percussion (Ch 10)** with percussion noteheads (`X`, `⊗`, `◇`).
- **Track Inspector with Instrument Icons & Drag-and-Drop Reordering**: Custom vector icons per instrument type (Guitar, Acoustic, Bass, Oud, Drums, Keys, Vocals), right-click track management, and smooth drag-and-drop track reordering (moving both tracks and their loaded VST chains together).
- **Humanize Performance Module (`Ctrl+Shift+H`)**: Studio-grade humanizer with 5 feel presets (*Tight Studio / Metal*, *Natural Rock / Groove*, *Acoustic*, *Live Drummer*, *Loose Jazz / Blues*), VST articulation-safe velocity variation, groove/backbeat accents, micro-timing jitter & rush/laid-back pocket, note gate variation, chord micro-spread, and one-click **Reset / Quantize**.
- **Rich Guitar Techniques & Multi-Note Editing**:
  - Cross-measure **Ties (`L`)** — pressing `L` on any empty beat automatically searches backwards on that string (even across barlines) and extends the note up to the cursor!
  - Cross-measure **Hammer-On / Pull-Off (`H`)** and **Slides (`S`)** (both visually across barlines/system breaks and in legato playback).
  - **Bends** (`B` cycle: Full → Bend & Release → Half → Off; `Shift+B` instant remove), **Palm Mute (`P`)**, **Dead Note (`X`)**, **Vibrato (`V`)**, **Natural & Pinch Harmonics (`F`/`N`)**, **Let Ring (`I`)**, **Ghost Note (`O`)**, **Accent**, and **Dynamics** (`ppp`–`fff`).
  - **Multi-note selection** support for articulations, copy/paste, and **`Ctrl+Shift+C`** Copy All Tracks / Paste All Tracks.
- **Guitar Pro Chord Library & Strum Duration (`A`)**: Interactive chord diagram builder & library with live VST audition, mini chord diagrams above the staff, and musical note-value brush/strum speed (`1/128` to `1/4`) for Downstrum (`D`) and Upstrum (`U`).

### Interactive Fretboard, Oud Neck, Scale / Makam Overlay, Find Scale & Drum Kit Map
- **Scale & Turkish Makam Library (39 Scales × 12 Keys)**: Full Western scale & mode library plus **13 dedicated Turkish Makam / Oud scales** (*Hicaz Hümayun, Hicaz Uzzal, Hicazkar, Nihavend Doğal/Yedenli, Kürdi/Kürdilihicazkar, Hüseyni/Uşşak, Rast/Mahur, Saba, Hüzzam, Karcığar, Suzinak, Nikriz*), with per-project scale persistence saved inside `.tabio` files and **Notes / Intervals** toggle.
- **Authentic Fretless Oud Fingerboard**: Selecting an Oud track switches the bottom neck into an ebony/rosewood fretless Oud fingerboard with spruce rosette detail, paired double-course strings + bass bam string, and Makam-first scale selection.
- **Find Scale (`Ctrl+Shift+K`)**: Analyzes notes in selected measures or the entire track and ranks the best matching scales (or Turkish Makams on Oud tracks!) with `%` match accuracy.
- **Interactive GM Drum Kit Map**: Automatically switches the bottom fretboard into a color-coded clickable GM Drum Kit Map (Kick, Snare, Hi-Hat, Toms, Cymbals, Percussion) whenever a drum track is selected.

### Extras, AI & File Formats
- **Fill with AI (`Ctrl+Shift+G`)**: Optional Gemini Vision-powered musical tab continuation / gap filler that respects key, rhythm, guitar ergonomics, and harmonic context across tracks (undoable with `Ctrl+Z`).
- **Built-in Discord Rich Presence**: Native Windows IPC integration showing current song, active track/VST, and play/edit status (toggleable under **Settings → Discord Rich Presence**).
- **Live Bilingual UI (English & Turkish)**: Switch instantly between English (default) and Turkish via **Settings → Language**.
- **File Formats**:
  - Native Project: `.tabio` (and legacy `.notate`) with embedded VST/VST3 states
  - Import: **Guitar Pro** (`.gp3`, `.gp4`, `.gp5`, `.gp` GP7/GP8), **Standard MIDI** (`.mid`), and **PDF / Image Tab Import** (`.pdf`, `.png`, `.jpg`)
  - Export: **WAV** (`.wav` via VST) and **Standard MIDI** (`.mid`)

---

## Keyboard Shortcuts / Kısayollar

| Shortcut | Action |
|---|---|
| `0` – `9` / Numpad | Enter fret or GM drum MIDI number (`1` + `2` → fret `12`) |
| `Arrow Keys` | Navigate strings and beats (`Right` at end appends a measure) |
| `Ctrl + Left / Right` | Jump to previous / next measure |
| `Shift + Arrows` / Drag | Select multi-beat or multi-measure range |
| `Ctrl + C` / `Ctrl + X` / `Ctrl + V` | Copy / Cut / Paste selection |
| `Ctrl + Shift + C` | Copy selection across **all tracks** (paste with `Ctrl + V`) |
| `C` | Repeat / duplicate current beat to next empty slot (never overwrites existing notes) |
| `Space` / `Shift + Space` | Play–Pause / Stop |
| `+` / `-` | Shorten / lengthen note duration (`1/4` ↔ `1/8`, etc.) |
| `.` / `/` / `R` | Dotted note / Triplet / Rest |
| `L` | Smart Tie — automatically extends previous note on string to cursor (cross-measure!) |
| `B` / `Shift + B` | Cycle Bend (Full → Bend & Release → Half → None) / Remove Bend |
| `H` / `S` | Hammer-On & Pull-Off / Slide (supports cross-measure connections) |
| `P` / `X` / `V` | Palm Mute / Dead Note (`X`) / Vibrato (`~`) |
| `F` (or `N`) / `I` / `O` | Harmonic (`N.H.` → `P.H.`) / Let Ring / Ghost Note |
| `D` / `U` | Downstrum (`↓`) / Upstrum (`↑`) with musical strum duration |
| `A` | Open Chord Diagram Library & Editor |
| `Alt + Up / Down` | Move note to adjacent string keeping identical pitch |
| `Shift + Up / Down` | Transpose selected note(s) ±1 semitone |
| `Alt + Shift + Up / Down` | Transpose selected note(s) **±1 octave (±12 semitones)** with smart string remapping |
| `Ctrl + Shift + H` | Open **Humanize Performance** dialog (velocity, groove, timing, gate, pocket) |
| `Delete` / `Insert` | Clear note/selection / Insert beat |
| `Ctrl + Shift + X` | Delete current measure (`Ctrl + Z` undoable) |
| `Ctrl + Shift + K` | **Find Scale** on fretboard from written notes |
| `Ctrl + Shift + G` | **Fill with AI** |
| `Ctrl + E` | Export audio to `.wav` via active VST chain |
| `Ctrl + Z` / `Ctrl + Y` | Undo / Redo |
| `Esc` | Clear selection / MIDI Panic (All Notes Off) |

---

## Building from Source (Windows x64)

### Requirements
- Windows 10 / 11 (x64)
- **Visual Studio 2019 or 2022** (Desktop development with C++)
- **CMake 3.22+**
- **Git** (CMake automatically fetches **JUCE 7.0.12** via `FetchContent` if `third_party/JUCE` is not present locally)

### Build Commands

```powershell
git clone https://github.com/Khanette/tab.io.git
cd tab.io
cmake -S . -B build -A x64
cmake --build build --config Release --target tab_io -- /m:1
```

The compiled executable will be generated at:
`build\tab_io_artefacts\Release\tab.io.exe`

---

## Roadmap / Geliştirme Planı

As `tab.io` is in an early alpha stage, upcoming milestones include:
- Multi-voice notation & richer repeat / volta / tempo-change automation
- Expanded Guitar Pro 7/8 (`.gp`) import fidelity
- Additional built-in VST articulation presets & custom keyswitch profiles
- Performance optimizations, print/PDF export, and continuous UI polish
