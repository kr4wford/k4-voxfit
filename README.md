# k4 VoxFit 🎤

A free **vocal retime & rekey tool** for FL Studio (and any VST3 music software) on **Windows**
and **Mac**. Drop a vocal in, tell it what key and tempo the take was performed at, click where
beat 1 is — and drag out a version that fits your project. No more fighting the sampler's
stretch modes or hand-nudging playlist clips.

- **Edison-style** — the audio lives *inside the plugin*, not the playlist. Load a file, fit it, drag it back out.
- **Retime** — stretches the vocal to your project tempo (follows FL automatically, or set a manual BPM). A **Feel** switch fits at half or double time — sync a 70 BPM vocal to a 140 project.
- **Rekey** — shifts from the take's key to your project's key by the smallest interval, major and minor aware (A minor → C major is correctly *no* shift). Formant preservation keeps the singer sounding like themselves.
- **Cleanup** — optionally turns down breaths between phrases and tames plosive pops (p/b thumps).
- **Anchor anywhere** — click any downbeat on the waveform, not just the first; everything before it is kept and padded to whole bars so it still drops on a bar line.
- **DRAG TO FL** — grab the chip, drop it on the playlist, get a fresh fitted WAV. Or preview in place, synced to your project's transport.
- Hover **tips** on every control (turn them off with the Tips box), and an **Advanced** view when you want the deeper knobs.

---

## 🎚️ The workflow

1. **Drop a vocal** on the waveform (wav / aiff / flac / mp3), or hit **Load…**
2. Set **File BPM** and the **From** key — what the take *was performed at*. Get File BPM right
   and the beat grid on the waveform sits on the words.
3. **Click the waveform** to place the pink **beat 1 flag** (any downbeat works). **Auto Beat 1**
   re-guesses it from the first sound.
4. The fitted version renders automatically in the background — watch the status line.
5. **Preview** it, or turn on **Play with host** and hit play in FL to hear it in context.
6. Grab **DRAG TO FL** and drop it on your playlist. Done.

## 🎛️ Controls

| Control | What it does |
|---|---|
| **Retime** | Stretch the vocal to the target tempo. Off = keep original timing. |
| **File BPM** | The tempo the vocal was performed at. |
| **Feel** | Fit at **half-time** (70 vocal ↔ 140 project), normal, or **double-time**. |
| **Rekey** | Shift to the target key. Off = keep original pitch. |
| **From / To** | The take's key → your project's key, each with major/minor. Relative keys (Am ↔ C) need no shift, and VoxFit knows it. |
| **Cleanup** | Turn down breaths and tame plosive pops. Tune it under Advanced. |
| **Play with host** | The fitted vocal plays along with FL's transport, beat 1 landing on the Start Bar. |

### Advanced

| Control | What it does |
|---|---|
| **Target** | Host follows FL's tempo; Manual uses the BPM knob next to it. |
| **Transpose** | Extra semitones on top of the key change (+12 = octave up). |
| **Fine** | Cents, for takes that drift a little sharp or flat. |
| **Keep character** | Formant preservation. Untick for classic chipmunk/giant artifacts. |
| **Breath** | How hard detected breaths are turned down. 100% removes them. |
| **De-pop** | Filters the low-end thump out of plosives. |
| **Gain** | Output level (applied live — no re-render). |
| **Keep lead-in** | Keep audio before beat 1, padded to whole bars — drop the file that many bars early. Untick to start exactly on beat 1. |
| **Start Bar** | Which bar of your project beat 1 lands on when playing with the host. |

---

## ⬇️ Download

Get the latest version from the **[Releases page](https://github.com/kr4wford/k4-voxfit/releases/latest)** and download the file for your computer:

| Your computer | Download this |
|---|---|
| **Windows** | `k4VoxFit-Windows.zip` |
| **Mac (Apple Silicon — M1/M2/M3/M4)** | `k4VoxFit-macOS-AppleSilicon.zip` |

> Not sure which Mac you have? Click the  Apple menu → **About This Mac**. If it says **Apple M1/M2/M3/M4**, you're on Apple Silicon. (Intel Macs aren't supported.)

## 🪟 Install on Windows

1. **Unzip** the downloaded file. You'll get a folder named **`k4 VoxFit.vst3`**.
2. **Copy that folder** into:
   ```
   C:\Program Files\Common Files\VST3
   ```
3. Open **FL Studio** → **Options → Manage plugins → Find more plugins**.
4. "k4 VoxFit" now appears in your plugin list. 🎉

## 🍎 Install on Mac (Apple Silicon)

1. **Unzip** the downloaded file. You'll get **`k4 VoxFit.vst3`**.
2. In Finder, press **Go → Go to Folder…**, paste this and hit Enter, then drop the file in:
   ```
   ~/Library/Audio/Plug-Ins/VST3
   ```
3. **One-time unblock step.** This is a free plugin and it is **not signed with an Apple
   developer certificate**, so macOS will warn about it or silently block it the first time.
   That's expected — to clear it, open the **Terminal** app, paste the line below, and press Enter:
   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"k4 VoxFit.vst3"
   ```

---

## 🔧 Build from source

Needs CMake 3.24+ and a C++17 compiler. JUCE is found next to the project (`../JUCE`) or fetched
automatically; same for [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch)
(`../signalsmith-stretch` + `../signalsmith-linear`).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
```

The plugin lands in `build/k4VoxFit_artefacts/Release/VST3/`. Engine smoke tests:

```sh
cmake --build build --target k4VoxFitTests && ./build/k4VoxFitTests_artefacts/Release/k4VoxFitTests
```

### How it's put together

- `RetimeEngine` — offline pipeline: cleanup → stretch/shift (exact-length seek/process/flush) → bar-grid alignment. Pure, tested from the console app.
- `VocalCleanup` — frame-level breath detection (quiet + noisy = breath) and plosive taming (crossfade to a 150 Hz-highpassed copy on LF thumps).
- `PluginProcessor` — APVTS (frozen IDs in `ParamIDs.h`), background render thread with debounce, result swapped under a try-lock so the audio thread never blocks, host-tempo tracking re-renders on change.
- `WaveformView` — thumbnail, click-to-place anchor, beat grid at file BPM, busy overlay.
- `PluginEditor` — simple/advanced modes, gated tooltips, external drag export.

### Credits

The time-stretch / pitch-shift core is **[Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch)**
by Signalsmith Audio, used under the MIT license — thank you!
