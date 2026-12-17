<p align="center">
  <img src="assets/tab_io_icon.png" alt="tab.io logo" width="112" />
</p>

<h1 align="center">tab.io</h1>

<p align="center">
  <strong>Guitar Pro-style Tablature, Standard Notation & Real-Time VST2/VST3 Studio for Windows</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/status-Early%20Alpha%20(v0.4.0)-f2a93b?style=for-the-badge" alt="Early Alpha" />
  <img src="https://img.shields.io/badge/platform-Windows%20x64-5992ff?style=for-the-badge" alt="Windows x64" />
  <img src="https://img.shields.io/badge/C%2B%2B17-JUCE%207.0.12-34c77b?style=for-the-badge" alt="C++17 + JUCE 7" />
  <img src="https://img.shields.io/badge/VST2%20%2F%20VST3-Built--in%20DSP%20%26%20Drum%20Rack-75b8ff?style=for-the-badge" alt="VST2/VST3 & Built-in DSP" />
</p>

> [!WARNING]
> **Early Version / Active Development (Erken Sürüm — Geliştirme Aşamasında)**
>
> **EN:** `tab.io` is currently in an **early preview stage (`v0.4.0-alpha`)** and is **actively being developed**. New features, built-in studio instruments/FX, notation improvements, and bug fixes are continuously being added. You may encounter rough edges or unfinished behaviors — feedback and issue reports are always welcome!
>
> **TR:** `tab.io` şu anda **erken geliştirme aşamasında (`v0.4.0-alpha`)** olup **aktif olarak geliştirilmeye devam edilmektedir**. Yeni özellikler, dahili stüdyo enstrümanları/efektleri, arayüz iyileştirmeleri ve hata düzeltmeleri düzenli olarak eklenmektedir. Erken sürüm olduğu için ufak eksikler veya hatalarla karşılaşabilirsiniz — geri bildirimleriniz ve hata bildirimleriniz her zaman değerlidir!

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

### Real-Time VST2/VST3 Hosting, Built-in Studio DSP & Audio Engine
- **Per-Track Instrument + 4-Slot Drag-and-Drop FX Chain (`AudioProcessorGraph`)**: Load any VST2/VST3 or **tab.io Built-in Studio** instrument and up to 4 real-time effects per track with native plugin GUI windows, **drag-and-drop FX slot reordering** (instant live audio rewiring without unloading plugins or closing GUIs), bypass toggles, live stereo metering, and full preset/state persistence inside project files (`.tabio`).
- **Built-in Ableton-Style 8-Pad Drum Rack (`tab.io Drum Rack`)**: Paginated **4 pages × 8 pads (32 pads)** sampler instrument mapped directly to Drum TAB numbers (`TAB 35`–`TAB 75`), featuring an integrated **Ableton-style Left Sample Browser** with **Hover-to-Preview** (LRU-cached 0 ms instant audition), persistent folder bookmarks, live search, **drag-and-drop from Browser or Windows Explorer directly onto any pad**, Simpler-style waveform viewer, per-pad Volume / Pan / Pitch / Decay / Velocity / Mute / Solo / Hi-Hat Choke Groups, and `.tkit` custom kit Save/Load.
- **Built-in `Warmolate` One-Knob Guitar Tone Warmer**: Zero-latency, auto-gain compensated boutique analog warmer DSP (Class-A tube/transformer 2nd-harmonic bloom, optical pick-click softener, Pultec-style 215 Hz low-mid warmth, digital fizz tamer, and silky tape roll-off) ready in any FX slot with 1 click.
- **Cached VST Scanner & Manager**: Scans standard VST3/VST2 directories plus custom folders, pins Built-in Studio plugins to the top, or lets you load a specific `.vst3` / `.dll` file directly.
- **WAV Audio Export (`Ctrl+E`)**: Render your song straight through your active VST & Built-in instruments/FX chains to **16 / 24 / 32-bit WAV** (44.1–96 kHz), with both Fast Offline and **1x Real-Time** (Kontakt DFD-friendly) render modes, tail padding, and optional normalization.
- **Guitar VST Articulation, Keyswitch & MPE Mapper**: Verified 1:1 presets for **Impact Soundworks Shreddage 3.5** (*6-String Telos/Stratus/Rogue `C0/C#0`*, *7/8-String Hydra/Argent/Serpent `C-1/C#-1`*, *Velocity Split*, *Power Chords*, and *Bass*), **Ample Sound** (*Ample Guitar Electric/Acoustic `C0..F0`*, *Ample Metal Eclipse*, *Ample Metal Hellrazer 9-String*, *Ample Bass*), **Orange Tree Evolution** (Velocity Ranges + MIDI Guitar per-string mode), and **Odin II** — complete with **live `Test` keyswitch audition buttons**, **`KS -1/+1 Oct`** octave shift, tempo-independent 10 ms keyswitch lead time, and **Full MPE Polyphonic Expression** (`±48` semitones).
- **Editable Drum MIDI Register & 12 Built-In Presets**: Customize every drum piece's output MIDI note with live VST pad auditioning, plus 1-click presets for **General MIDI (Default)**, **GetGood Drums Native (Invasion / P4 / Matt Halpern)**, **GetGood Drums M&M / OKW**, **Soundblind Drums Counterkit**, **6 MixWave Drum Libraries** (Gojira I & II, Sleep Token II, Jay Weinberg / Lorna Shore, Luke Holland / Royster / Pridgen, Turnstile Daniel Fang, Brooks Wackerman / Mike Mangini), **Superior Drummer 3 / EZdrummer**, and **Addictive Drums 2**.

### Guitar Pro-Style Dual Score Editor (Standard Notation + TAB + Drums)
- **Welcome Start Page**: Clean Guitar Pro 8-inspired start screen with Recent Files, Local Files, Templates, Examples, and live sheet preview.
- **Full Multi-Instrument Support**: 6/7/8-string guitars (Standard E, Drop D, Eb, D Standard, Drop C, Open G/D, DADGAD, custom per-string tuning, capo), 4/5-string bass guitars, **Turkish & Arabic Fretless Oud (Ud)** (with authentic double-course fretless neck, rosette, and Bolahenk / Arabic tunings), and full **GM Drums / Percussion (Ch 10)** with percussion noteheads (`X`, `⊗`, `◇`).
- **Track Inspector with Instrument Icons & Drag-and-Drop Reordering**: Custom vector icons per instrument type (Guitar, Acoustic, Bass, Oud, Drums, Keys, Vocals), right-click track management, and smooth drag-and-drop track reordering (moving both tracks and their loaded VST chains together).
- **Interactive Bend & Pitch Curve Studio (`B`)**: Guitar Pro 8-style visual bend curve editor (12-column × ¼-tone grid up to 3 full steps / +6 semitones) with draggable control points, S-curve finger-push feel, peak finger vibrato, live VST audition with animated playhead sweep, and integrated **Standard / Per-String MIDI Guitar / MPE** output routing (`~100 Hz` 14-bit pitch-wheel automation with zero release-tail snap-back!).
- **Inline DAW Velocity Lane (`Ctrl+Shift+L`)**: Dedicated per-note velocity lane directly beneath every tab system (color-coded `1–127`, aligned to every note & multi-note chord/drum hit). Drag any stem up/down, sweep horizontally to paint velocity curves, hold `Shift` to lock a single note, or select multiple notes (`Ctrl+A` / range) to raise/lower **all selected velocities together** while preserving relative dynamics.
- **Swing Feel & Groove Module (`Ctrl+Shift+W`)**: Non-destructive, tempo-independent **8th (1/8)** and **16th (1/16)** swing generator (`50%–75%`) with live visual groove grid, musical presets (*Classic Blues Shuffle*, *Jazz Swing*, *MPC/Funk 16th Pocket*, *Neo-Soul*, *Hard Boogie*), upbeat velocity feel, automatic groove gate, live Play preview, and Guitar Pro-style measure swing badges — works on **exact selected notes** or **measure ranges / all tracks**.
- **Humanize Performance Module (`Ctrl+Shift+H`)**: Studio-grade humanizer with 5 feel presets (*Tight Studio / Metal*, *Natural Rock / Groove*, *Acoustic*, *Live Drummer*, *Loose Jazz / Blues*), VST articulation-safe velocity variation, groove/backbeat accents, micro-timing jitter & rush/laid-back pocket, note gate variation, chord micro-spread, and one-click **Reset / Quantize**.
- **Rich Guitar Techniques & Multi-Note Editing**:
  - Cross-measure **Ties (`L`)** — pressing `L` on any empty beat automatically searches backwards on that string (even across barlines) and extends the note up to the cursor!
  - Cross-measure **Hammer-On / Pull-Off (`H`)** and **Slides (`S`)** (both visually across barlines/system breaks and in legato playback).
  - **Bends** (`B` opens the interactive Bend & Pitch Curve Editor; `Shift+B` instant remove), **Palm Mute (`P`)**, **Dead Note (`X`)**, **Vibrato (`V`)**, **Natural & Pinch Harmonics (`F`/`N`)**, **Let Ring (`I`)**, **Ghost Note (`O`)**, **Accent**, and **Dynamics** (`ppp`–`fff`).
  - Distinct **`Backspace`** (replace note with rest) vs **`Delete`** (completely delete notes & rests), **Multi-note selection** for articulations, copy/paste, and **`Ctrl+Shift+C`** Copy All Tracks / Paste All Tracks.
  - Unsaved changes indicator (`*` on filename in window title) and save confirmation prompt before exiting.
- **Guitar Pro Chord Library & Strum Duration (`A`)**: Interactive chord diagram builder & library with live VST audition, mini chord diagrams above the staff, and musical note-value brush/strum speed (`1/128` to `1/4`) for Downstrum (`D`) and Upstrum (`U`).

### Interactive Fretboard, Oud Neck, Scale / Makam Overlay, Find Scale & Drum Kit Map
- **Scale & Turkish Makam Library (39 Scales × 12 Keys)**: Full Western scale & mode library plus **13 dedicated Turkish Makam / Oud scales** (*Hicaz Hümayun, Hicaz Uzzal, Hicazkar, Nihavend Doğal/Yedenli, Kürdi/Kürdilihicazkar, Hüseyni/Uşşak, Rast/Mahur, Saba, Hüzzam, Karcığar, Suzinak, Nikriz*), with per-project scale persistence saved inside `.tabio` files and **Notes / Intervals** toggle.
- **Authentic Fretless Oud Fingerboard**: Selecting an Oud track switches the bottom neck into an ebony/rosewood fretless Oud fingerboard with spruce rosette detail, paired double-course strings + bass bam string, and Makam-first scale selection.
- **Find Scale (`Ctrl+Shift+K`)**: Analyzes notes in selected measures or the entire track and ranks the best matching scales (or Turkish Makams on Oud tracks!) with `%` match accuracy.
- **Interactive GM Drum Kit Map**: Automatically switches the bottom fretboard into a color-coded clickable GM Drum Kit Map (Kick, Snare, Hi-Hat, Toms, Cymbals, Percussion) whenever a drum track is selected.

### Extras, AI Composition Tools & File Formats
- **AI Riff Generator (`Ctrl+Shift+R`)**: Generates scale/makam-locked riffs for Guitar, Bass, and Oud (Offline Smart Music Engine + optional Gemini / Ollama), automatically locking harmonically & rhythmically to companion tracks!
- **AI Strum & Chord Progression Generator (`Ctrl+Shift+T`)**: Generates authentic 10-pattern rhythmic strumming grooves (Campfire, Pop Chuck, 16th Indie, Boom-Chicka, Rock Push, Funk Scratch, Ballad Arpeggio, Metal Gallop, Reggae Skank, Anatolian Rasgueado) with optional **companion-track harmony detection** (builds chord progressions from notes in Bass/Lead/Oud tracks!).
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
| `C` | Repeat / duplicate current beat cleanly to the unwritten end of the measure (never overwrites existing notes or interior rests) |
| `Space` / `Shift + Space` | Play–Pause / Stop |
| `+` / `-` | Shorten / lengthen note duration (`1/4` ↔ `1/8`, etc.) |
| `.` / `/` / `R` | Dotted note / Triplet / Rest |
| `L` | Smart Tie — automatically extends previous note on string to cursor (cross-measure!) |
| `B` / `Shift + B` | Open **Bend & Pitch Curve Editor (VST / MPE)** / Remove Bend |
| `H` / `S` | Hammer-On & Pull-Off / Slide (supports cross-measure connections) |
| `P` / `X` / `V` | Palm Mute / Dead Note (`X`) / Vibrato (`~`) |
| `F` (or `N`) / `I` / `O` | Harmonic (`N.H.` → `P.H.`) / Let Ring / Ghost Note |
| `D` / `U` | Downstrum (`↓`) / Upstrum (`↑`) with musical strum duration |
| `A` | Open Chord Diagram Library & Editor |
| `Alt + Up / Down` | Move note to adjacent string keeping identical pitch |
| `Shift + Up / Down` | Transpose selected note(s) ±1 semitone |
| `Alt + Shift + Up / Down` | Transpose selected note(s) **±1 octave (±12 semitones)** with smart string remapping |
| `Ctrl + Shift + L` | Toggle **Inline Velocity Lane** below staff |
| `Ctrl + Shift + W` | Open **Swing Feel & Groove** module (8th / 16th, selected notes or measures) |
| `Ctrl + Shift + H` | Open **Humanize Performance** dialog (velocity, groove, timing, gate, pocket) |
| `Backspace` / `Delete` | Replace note(s) with rest / Delete beats & rests completely |
| `Insert` / `Ctrl + Shift + X` | Insert beat / Delete current measure (`Ctrl + Z` undoable) |
| `Ctrl + Shift + K` | **Find Scale** on fretboard from written notes |
| `Ctrl + Shift + R` / `Ctrl + Shift + T` | **AI Riff Generator** / **AI Strum & Chord Progression Generator** |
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
