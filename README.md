# Drum Machine (Windows VST3)

Host-synced 8-lane hybrid drum machine / step sequencer (VST3, Windows-only).

## Features (v1)
- 8 drum lanes with per-lane polymeter length (1-64 steps), mute/solo, volume/pan.
- Per-lane engine dropdown (Kick/Snare/Clap/Hat-Metal/Tom-Perc/FM Perc). Switching engine changes sound/label/color only and preserves pattern data.
- Hybrid sound per lane: analog-style synth engine + sample layer (WAV/AIFF/MP3) with blend levels.
- Sample controls: drag-and-drop load, start/end, tune, gain, HP/LP, reverse, per-lane choke groups.
- Sequencer: 16-step default, expandable to 64, 1/16, 1/32, 1/8T, 1/16T grids.
- Per-step: trigger, velocity, probability, ratchet (2/3/4/6/8), timing nudge, trig conditions (1/1,1/2,2/2,1/4..4/4, Fill/!Fill), ratchet ramp.
- A/B patterns per lane (shared length), manual switch, bar-quantized switch option, auto-alternate every N bars, copy A->B / B->A.
- Global swing (0-100%), swing preset toggle, 8th/16th swing mode.
- Humanize macro (timing+velocity blend) with expandable timing/velocity/decay depth controls.
- Randomization: pattern/sound/all, global/per-lane, modes (Free/Euclidean/Syncopated/Sparse/Busy), density, syncopation bias, amount, locks, undo, seed.
- Master stereo output + 8 individual lane stereo outputs.
- State save/restore (patterns, samples refs/settings, macros, locks, seed, global settings).

## Build (Windows, Codespaces or local)

### Prereqs
- CMake 3.22+
- Visual Studio 2022 Build Tools (MSVC) or VS 2022
- Git

### Commands (PowerShell)
```powershell
git clone <YOUR_REPO_URL> drum-machine
cd drum-machine
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The VST3 will be built by JUCE (and copied after build if `COPY_AFTER_BUILD=ON`).
Build output is typically under:
`build/DrumMachine_artefacts/Release/VST3/Drum Machine.vst3`

To disable auto-copy:
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCOPY_AFTER_BUILD=OFF
cmake --build build --config Release
```

## Git instructions (create your own repo)
```powershell
cd drum-machine
git init
git add .
git commit -m "Initial drum machine VST3"
git branch -M main
git remote add origin https://github.com/<YOUR_USER>/<YOUR_REPO>.git
git push -u origin main
```

## Notes
- Windows-only VST3 target.
- Host sync uses the DAW playhead (tempo/PPQ/transport/time signature).
- Drag-and-drop samples onto the plugin window to load into the selected lane.
- Sample paths are saved in project/preset state; keep sample files available on disk for reload.
