# Architecture

## Framework and licences

The plugin formats, the window and the drawing come from **iPlug2** (Zlib-style licence) with the **VST 3 SDK 3.8.1**. Steinberg publishes the SDK under the MIT licence [since version 3.8](https://forums.steinberg.net/t/vst-3-8-0-sdk-released/1011988), so VST3 no longer forces a choice between the GPL and a contract.

| Option | Licence | Why (not) |
|---|---|---|
| **iPlug2** | Zlib style | VST3 and Audio Unit from one source, CMake support, its own drawing library with file dialogs. The other plugins of this account already use it. |
| DPF | ISC | Also possible, but it needs a separate solution for the interface. |
| CLAP with clap-wrapper | MIT | Modern interface, but the way through a wrapper adds a layer for VST3 and Audio Unit, and an editor has to come from elsewhere. |
| Own wrapper over both SDKs | MIT, Apache 2.0 | Full control for a lot of code that others have already tested in many hosts. |
| JUCE | AGPL or commercial | Not allowed in this project. |

The choice can be reversed. `plugin/` is the only folder that knows iPlug2, and it uses a single class of the core, `gtr::Engine`.

## Layers

```text
 Host ── VST3 / Audio Unit
          │
 plugin/  Plugin.cpp   host parameters, state, latency, buses
          Editor.cpp   window, controls built from the module descriptions, undo
          RoutingView  the signal flow, drawn and edited with the mouse
          Presets.cpp  choosing and saving sounds, PresetControls shows them
          Drawing      logo, shadows, lamps; the colours are in Theme.h
          │
          │  gtr::Engine
 ─────────┼──────────────────────────────────────────────────────
 dsp_core/│            C++20 and nlohmann/json, nothing else
          ├─ Tuner, InputLevel, MasterOutput
          ├─ AudioGraph ──► GraphProcessor ──► IAudioModule ...
          ├─ HostParameterMap, Preset
          └─ IRLoader
```

| Folder in `dsp_core/include/gtr` | Content |
|---|---|
| `core/` | Module interface, registry, parameters, lock-free queue and slot |
| `dsp/` | Building blocks: filters, oversampler, tone stack, tube stage, tuner |
| `ir/` | WAV reader, loader thread, FFT, partitioned convolver, stock cabinets |
| `graph/` | Description of the routing and its real-time player |
| `state/` | Presets and the list of host parameters |

The modules in `dsp_core/src/modules` have no public headers. The rest of the code knows them only as `IAudioModule`.

## Signal flow

```text
                                                          effects loop
Tuner ─► Level ─► Gate ─► Overdrive ─► Distortion ─┬─► Preamp A ─► Chorus ─► Flanger ─► Power A ─► Cabinet A ─► Path A ─┬─► output.main
                  (default rig)                    ├─► Preamp B ─► Gate B ────────────► Power B ─► Cabinet B ─► Path B ─┤
                                                   └─► Direct path (muted) ─────────────────────────────────────────────┘
```

The tuner and the **input level** are part of the engine and not of the graph, so nothing can be placed in front of them. The input level adapts the plugin to the guitar and the audio interface: everything in the graph, also a send of the dry guitar, gets the changed level. Templates, *Undo* and preset files loaded in the editor leave it alone, while projects save it. Everything after it is an `AudioGraph`: nodes and connections without loops. Behind `output.main` the engine applies the **master level** and measures the peaks for the meter. Like the tuner this is not part of the graph: it cannot be removed, and templates and *Undo* leave it alone. The auxiliary outputs do not pass through it.

- **Splitting** is a node with several outgoing connections, **summing** a node or output with several incoming ones.
- **Level, pan, phase invert and mute** of a path are a normal module, `utility.path`.
- **Outputs** are `output.main` and `output.aux1` to `output.aux4`, all stereo. An amp that is connected to its own output instead of the sum appears separately in the host.

### Amps and their effects loop

An amp is two modules, a preamp and a power amp. The **effects loop is the connection between them**, so an effect in the loop is an ordinary node, and loops need no support from the engine or the preset format. It also makes parallel paths inside a loop possible, and a preamp can drive the power amp of another model.

`ModuleInfo::powerAmp` names the matching other half and `ModuleInfo::ampName` the complete amp. With them the editor offers amps as a whole and inserts both halves at once. `gtr::editing::effectsLoopOf()` finds the loop that the editor shades. The preamps bring the loop to about the level of a guitar, so effects distort there no more than in front of the amp.

### Modules that listen to the guitar

Before every block the player calls `IAudioModule::listen()` of each module with the guitar in front of the input level. A gate therefore keeps its threshold when the input level changes. The noise gate uses it: wherever it sits, the clean guitar opens and closes it. Behind a high-gain preamp the noise is almost as loud as the notes, so a gate that listened to its own signal could not tell them apart. The guitar is not delayed for this, so a gate behind other modules opens slightly before the note arrives.

Every signal is stereo and in 32-bit float. A mono input feeds both sides. The engine replaces NaN and infinity at its input by silence, because filters would keep them forever.

### Editing the graph

`gtr::editing` in `graph/GraphEditing.h` contains the changes that a user makes: insert, move, replace, remove, add or copy a path. They are functions on the plain `AudioGraph` and never leave a loop or a dead end behind, which the tests check with random sequences. If the last module of a parallel path is removed, the path disappears with it, because a bare wire would suddenly let the dry signal through.

**Placement rules** are in `graph/PlacementRules.h`. They depend only on the `ModuleCategory`, so a new module needs nothing for them. `GuitarPlugin::changeRouting()` compares the rig before and after every change and refuses it if it breaks a rule in a new way. Menus and dragging try each change on a copy first, so that they only offer what is possible. The editor does not explain the rules in words. It offers a power amp alone only as a replacement, or where an older rig lacks one. Otherwise it comes with a complete amp and goes with its path. Neither the engine nor `gtr::editing` enforces the rules, so that existing projects and presets keep playing unchanged, and problems that a rig already has do not block editing or repairing it. Every problem is found by following the connections, because parallel paths can bring a cabinet both an amplified and a plain signal.

`plugin/RoutingLayout` calculates the position of every block from the connections, so presets contain no coordinates. The editor works on a copy of the graph, passes the result to `Engine::setGraph()` and then builds its controls again. Controls keep no pointers to modules, because these can disappear with any change.

## Threads

| Thread | May do | Examples |
|---|---|---|
| Audio | Read atomics, compute | `Engine::process()`, `IAudioModule::process()` |
| Main | Everything except waiting for the audio thread | `setGraph()`, presets, editor, `housekeeping()` |
| Loader | Read files, resample, prepare the convolver | `IRLoader` |

The audio thread **never allocates, locks, waits or touches files**. `tests/RealtimeGuard` counts allocations and locks during `process()` and fails the tests at the first one.

| Data | Way to the audio thread |
|---|---|
| Parameter values | One atomic float each. Modules read it at the start of a block and smooth it. |
| New settings for the same graph | Only the parameter values above change. |
| A new graph | `Engine` builds a complete plan and publishes a pointer in a `RealtimeSlot`. The audio thread fades out for 4 ms, switches, waits in silence for the latency of the new plan (usually 2 ms) until its delays are filled, and fades in. |
| An impulse response | The same slot in the cabinet. Old and new convolver are crossfaded for 20 ms. |
| Replaced objects | Come back through a queue. `housekeeping()` deletes them on the main thread. |

Modules whose id and type stay the same survive a change of the graph, so a delay or a reverb tail is only touched by the short fade.

## Graph player

`GraphProcessor` compiles the description into a list of steps in processing order. All buffers are allocated then. `process()` cuts the block of the host into pieces of at most 64 samples and runs the list, so modules never see large or unexpected blocks.

**Latency:** at every sum the player delays the faster paths, and at the end it aligns all outputs. A bypassed module is replaced by a delay of the same length. This keeps parallel amps in phase, whatever is switched on. The oversampler has the same latency for every factor (27 samples), and the convolver has none. The default rig reports 108 samples.

**Oversampling:** every distorting module names the factor it needs at 44.1 and 48 kHz. *Auto* takes the smallest factor that reaches the same internal rate, because that rate decides how much aliasing becomes audible:

| Project | Clean amp, high-gain power amp | Overdrive, Heavy Distortion, Swedish Chainsaw, high-gain preamp |
|---|---|---|
| 44.1 or 48 kHz | 2x | 4x |
| 88.2 or 96 kHz | 1x | 2x |
| 176.4 or 192 kHz | 1x | 1x |

## Parameters

A module describes each parameter once: id, label, unit, range and scale. Host, editor, presets and `guitar_render` use this description. The address of a parameter is `node/parameter`, for example `preamp_a/treble`.

Hosts expect a list of parameters that never changes, while the graph can. `HostParameterMap` therefore offers 160 fixed slots:

- The first 95 belong to the tuner and the **default rig**. They have real names and ranges and never move.
- The last one is the master level, the one in front of it the input level, and before these come the controls that the modules of the default rig got later (slots 151 to 158, from the noise gates, listed in `parametersAddedLater()`). There they stay, however many parameters the default rig gets.
- The others are called "Slot 96" and so on. Modules that a preset adds take them. Their display text comes from the module behind them.
- Presets and projects save the assignment. The slot of a removed module stays reserved until no unused slot is left.

Automation takes effect at the start of a host block, not at the exact sample.

## Presets

`Preset` converts the graph, all parameter values, properties such as the path of an impulse response, and the slot assignment to JSON. The state that the host saves with a project is the same text. Unknown parameters are ignored and missing ones get their defaults, so older and newer versions can exchange files. An impulse response that cannot be found is reported in the editor and the rest of the preset still loads.

### Preset library

`PresetLibrary` manages the presets of the user: one file each in a folder that all projects share, named like the preset. Nothing else has to be kept in step, and files can be added and removed outside of the plugin. Files are written completely before they replace the old one. The favorites are in `favorites.json` next to the folder and refer to sounds as `builtin:black_anvil` or `user:My Rig`.

Choosing a preset goes through `Engine::setGraph()` like a template, so tuner, master level and the host slots of the remaining modules stay, and it can be undone. Loading a project uses `Engine::loadPreset()` and replaces everything. To mark a sound as edited, the plugin compares the rig with a copy from the moment it was chosen or saved. The project stores the name and this mark (`name`, `modified`), but never depends on the file.

### Templates

`rigTemplates()` contains the sounds that are built into the plugin. Each one is the default rig with other settings, never with another routing. `Engine::setGraph()` notices that and keeps the current plan, so the modules glide to their new values and the two amps crossfade in their path strips. There is no gap, the latency stays the same and automation keeps its slots. Both amps therefore always run. Coming from a rig with another routing, the change uses the short fade of a new graph.

A project remembers which template was chosen last (`template` in the JSON), but only for the display. To add one, extend `RigTemplates.cpp`. The list in the editor scrolls, so there is no limit. `tests/TemplateTests.cpp` compares the loudness and switches between all pairs in the middle of a chord.

## Sound modules

| Module | Method |
|---|---|
| Noise Gate | Level of the clean guitar between 120 Hz and 4 kHz with hysteresis and hold. With mute detection it also closes when the level drops by 24 dB (adjustable) below the recent playing, which means that the strings were damped. The recent level is a peak that falls by 20 dB within the mute memory. The gate opens linearly within the attack time, closes evenly in decibels |
| Overdrive | Clipping beside the clean signal, with gain and filters from the component values of the classic circuit |
| Heavy Distortion | Two clipping stages with a tight control in front and a three-band equaliser |
| Swedish Chainsaw | Nodal simulation of the complete pedal circuit, compared with ngspice, see [docs/CHAINSAW.md](docs/CHAINSAW.md) |
| Chorus, Flanger | Modulated delay lines with interpolation, stereo offset of the oscillator |
| Amps | Triode stages with grid conduction and moving bias, tone stack calculated from the circuit, power stage with presence. Split into preamp and power amp at the effects loop. |
| Cabinet | Uniformly partitioned convolution (64 samples) without latency, then the microphone |
| Microphone | Equaliser for type, position and distance, and a reflection from the floor |

The tone stack is compared with a nodal analysis of its circuit in the tests. The stock cabinets are synthetic. They follow the typical resonances and roll-off of each size and contain no recorded data.

Impulse responses are cut to 0.2 seconds, resampled to the project and normalised to equal energy, independent of the sample rate. Only the left channel of a stereo file is used.

## Adding modules

The framework knows modules only through three interfaces: `IAudioModule` (sound, parameters, state), `ModuleInfo` (name, category, other half of an amp) and `ModuleRegistry` (creates instances from type ids). Nothing in the engine, the routing rules or the editor asks for a certain effect, amp or cabinet.

`registerBuiltinModules()` is written by the build: `dsp_core/CMakeLists.txt` takes every `Name.cpp` in `src/modules` and calls its function `registerName()`. So there is no central list, and a file without its function stops the build. Modules that register themselves through static objects would need no such function, but linkers drop such objects from static libraries without a warning. The order of the menus comes from `ModuleInfo::menuPosition`.

Two places name concrete modules on purpose:

- **Content:** `makeDefaultPreset()` and `rigTemplates()` are sounds that happen to be written in C++. New modules do not need to be there.
- **The path strip** (`editing::kPathType`) is a part of the framework. Splitting a path inserts it, and its block shows level, pan and polarity.

`tests/ModuleTests.cpp` proves this with an effect, an amp and a cabinet that exist only in the test. [CONTRIBUTING.md](CONTRIBUTING.md) shows the steps for a new module and lists the cases in which the framework does have to change.

## Next steps

1. Tune the amps and effects by ear against recordings, and add recorded impulse responses with a clear licence
2. Tempo sync from the host, delay and reverb
3. Signing and notarisation
