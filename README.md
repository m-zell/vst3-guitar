# ZAT Amp Sim

[![Build](https://github.com/m-zell/vst3-guitar/actions/workflows/build.yml/badge.svg)](https://github.com/m-zell/vst3-guitar/actions/workflows/build.yml)

**Zell Audio Tech Amp Simulation**: modular guitar amp and effects plugin for Windows and macOS, as VST3 and Audio Unit. Written in C++20, under the MIT licence, and built only on permissively licensed libraries.

> **Status: 0.1.0, the core of the platform.** Engine, first modules and tests work. The sound has been tuned by measurement, not yet by ear.

![The editor with the template Black Anvil](docs/editor.png)

## What it does

- **Tuner** in front of everything, with mute
- **Free routing:** effects in any order in front of the amp, in its loop and behind the speaker, two or more amps in parallel, each path with level, pan and phase invert, up to five stereo outputs. Latency differences between paths are compensated.
- **Effects:** Noise Gate, Overdrive, Heavy Distortion, [Swedish Chainsaw](docs/CHAINSAW.md), Chorus, Flanger
- **Amps:** American Clean/Edge, Modern High-Gain. Each consists of a preamp and a power amp with an **effects loop** between them, and the halves of different amps can be combined.
- **Cabinet & Microphone:** 1x10, 1x12, 2x12 and 4x12 or your own WAV impulse responses, exchanged while playing. Dynamic, condenser and ribbon microphones with position and distance.
- **Oversampling** for everything that distorts. *Auto* picks the factor from the sample rate of the project, 1x, 2x and 4x set it by hand
- **Built-in sounds** for quick changes while playing, without a gap: *Morning Glass* (clean), *Velvet Ember* (warm overdrive), *Black Anvil* (high gain with noise gate) and *Comet Trail* (lead, about 3 dB louder)
- **Master level** with meter and clip warning. The auxiliary outputs keep their own level.
- **Your own presets** in a list that all projects share, with search and favorites for quick switching. Each one is a readable JSON file with the whole rig

## Using the editor

| Action | How |
|---|---|
| Choose a sound | Click the name at the top to open the list, or go through it with **<** and **>**. Choosing the same sound again discards your changes to it. |
| Switch quickly | Click a favorite in the row below. The star in the list decides what is there, up to eight sounds. |
| Save a sound | *Save As* asks for a name. *Save* replaces your own preset. The built-in sounds always stay as they are. |
| Rename or delete a preset | Point at it in the list |
| Use a preset file from somewhere else | *Import File...* in the list copies it into your presets |
| Insert a module | Click a **+** between two blocks |
| Put an effect into the loop of an amp | Click a **+** in the area marked *Loop*, between preamp and power amp |
| Move a module | Drag its block onto another **+** |
| Edit, bypass | Click the block, click its lamp. The lamp of a path strip mutes the path. |
| Split the signal into a parallel path | Click the **fork** below a **+** and choose where the path ends, or drag the fork to a later block |
| Copy a path with all its modules | *Duplicate Path* |
| Set level, pan and phase of a path | Click its path strip |
| Adapt the plugin to your guitar | Click *Input / Tuner* and turn up *Level* until hard strumming reaches about -6 dB. |
| Set the volume of the whole rig | Click *Master Out*. It turns red when the signal was louder than 0 dB, until you click the meter. |
| Replace, rename, remove, send to an auxiliary output | Buttons next to the name of the module, or right-click the block |
| Enter a number, reset a knob | Click the number, double-click the knob |

**What can go where:** the signal changes on its way through the rig, so not every order makes sense. The editor only offers what suits a place: the menus only list modules that can go there, and while you drag a block, a crossed circle marks the places where it cannot be dropped.

| Module | Place |
|---|---|
| Effects | Anywhere but between a power amp and its cabinet |
| Preamp | Before power amp and cabinet, one in each path. A path without an amp gets preamp and power amp together, from *Amplifiers* in the menu. |
| Power amp | Behind the preamp and before the cabinet, one in each path. It also works without a preamp, for example behind a distortion pedal. |
| Cabinet | Behind a power amp, one in each path. No parallel path may bring it a signal that has not passed a power amp. |
| Path strip | Anywhere |

A power amp belongs to its path for good. *Replace* exchanges it, and it only disappears with *Remove Path*, except for the last one of the rig. Older projects and presets with another order sound as before. The editor marks the blocks concerned with the crossed circle, and they can be dragged to a suitable place.

Chorus and Flanger are in the loop of the first amp by default. Effects can also be placed after the cabinet, like in a studio after the recording. The editor marks them with *Behind Speaker*.

**Noise gate:** put it into the loop of a high-gain amp, directly behind the preamp, where the default rig has *Noise Gate B*. It always listens to the clean guitar, so it closes in the pauses but lets long notes ring. To set it, click its block, mute the strings and read the level of the guitar at the bottom of the window. Turn *Threshold* a little above it. *Attack* is the time the gate takes to open, *Hold* and *Release* decide how it closes, *Hysteresis* how far below the threshold. With *Mute Detection* it also closes as soon as you damp the strings: a smaller *Mute Drop* reacts earlier, a longer *Mute Memory* keeps quiet sounds behind loud notes out for longer. Everything can be changed while playing. The second gate in front of the overdrive is off by default.

Choosing a sound replaces the whole rig, including the routing and impulse responses, but not the tuner, the input level and the master level. *Undo* brings all of it back. As long as the rig differs from the saved sound, the name is marked with *edited*. Projects contain the complete rig, so they play the same when a preset was changed or is missing on another computer.

The presets are in `~/Library/Application Support/Zell Audio Tech/ZAT Amp Sim/Presets` on macOS and in `%LOCALAPPDATA%\Zell Audio Tech\ZAT Amp Sim\Presets` on Windows. *Show Folder* opens it. Impulse responses are not part of a preset, it only contains their path.

Apart from choosing a sound, *Undo* and *Redo* only affect the routing, not the settings of the modules. The corner at the lower right scales the window.

The four stock cabinets are calculated, not recorded. For a realistic sound load an impulse response of a real cabinet.

## Limits of this version

- The Audio Unit has only the main output. The auxiliary outputs exist in the VST3.
- The plugins are not signed or notarised by Apple or Microsoft.

## Building

You need CMake 3.22 or later, Git and an internet connection for the first run, in which CMake downloads the pinned dependencies.

**macOS** 13 or later with Xcode:

```sh
cmake -S . -B build -G Xcode
cmake --build build --config Release
```

**Windows** 10 or later with Visual Studio 2022 and the C++ workload:

```sh
cmake -S . -B build -A x64
cmake --build build --config Release
```

`ZATAmpSim.vst3` and, on macOS, `ZATAmpSim.component` are then in `build/out`. The steps to install them are in [docs/INSTALL_macOS.txt](docs/INSTALL_macOS.txt) and [docs/INSTALL_Windows.txt](docs/INSTALL_Windows.txt).

**Only the DSP core with its tests**, on any system including Linux, takes a minute:

```sh
cmake -S . -B build -DGUITAR_PLUGIN=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

| Option | Default | Meaning |
|---|---|---|
| `GUITAR_PLUGIN` | `ON` | Build the plugin and not only the core |
| `GUITAR_TESTS` | `ON` | Build the tests |
| `GUITAR_WARNINGS_AS_ERRORS` | `OFF` | For continuous integration |

`guitar_render` plays a WAV file through the engine without a host:

```sh
guitar_render --in dry.wav --out wet.wav --preset presets/dual_amp.json --set preamp_a/treble=7
guitar_render --in dry.wav --out lead.wav --template comet_trail
guitar_render --list
```

## Continuous integration

Every push tests the core on Linux, also with address, undefined behaviour and thread sanitizers. Pushes to `main` and pull requests also build and validate the plugins for macOS and Windows, which can be downloaded from the run under *Actions*. A tag such as `v0.1.0` creates a release.

## Repository

| Folder | Content |
|---|---|
| `dsp_core/` | Engine and modules, a static library without any plugin or interface code |
| `plugin/` | VST3 and Audio Unit wrapper with the editor, based on iPlug2 |
| `presets/` | Example rigs |
| `tests/` | Tests of the core and of the finished plugin |
| `tools/` | `guitar_render` |

- [ARCHITECTURE.md](ARCHITECTURE.md): how it works and why
- [CONTRIBUTING.md](CONTRIBUTING.md): how to add an amp or effect
- [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md): dependencies and their licences
