# Contributing

Everything in this repository is written in English: code, comments, labels, documentation, commit messages and pull requests. How the parts work together is described in [ARCHITECTURE.md](ARCHITECTURE.md).

## Adding an amp or effect

A module is one class in `dsp_core/src/modules/`. **Two new files are all it takes:** the build finds them, and the module is available everywhere (presets, editor, host parameters, `guitar_render`, tests). No existing file changes, neither in the engine nor in the plugin, the editor or the tests. The example is a tremolo. An amp works the same way, see [Adding a complete amp](#adding-a-complete-amp).

### 1. Declare the module

`dsp_core/src/modules/Tremolo.h`

```cpp
#pragma once

#include "gtr/core/IAudioModule.h"
#include "gtr/dsp/Smoothing.h"

namespace gtr
{

/** Moves the volume up and down with a sine. */
class Tremolo final : public ModuleBase
{
public:
    static const ModuleInfo& moduleInfo();
    explicit Tremolo(const ModuleContext& context);

    void prepare(double sampleRate, int maxBlockSize) override;
    void process(AudioBuffer& buffer) noexcept override;
    void reset() noexcept override;

private:
    ParameterRef<float> rate, depth;

    double sampleRate = 48000;
    double phase = 0;
    LinearRamp depthRamp;
};

} // namespace gtr
```

### 2. Implement it

`dsp_core/src/modules/Tremolo.cpp`

```cpp
#include "Tremolo.h"

#include "gtr/core/ModuleRegistry.h"

#include <cmath>
#include <numbers>

namespace gtr
{

const ModuleInfo& Tremolo::moduleInfo()
{
    static const ModuleInfo info{"effect.tremolo", "Tremolo", ModuleCategory::Effect};
    return info;
}

Tremolo::Tremolo(const ModuleContext&)
    : ModuleBase(moduleInfo()),
      rate(add(ParameterInfo::continuous("rate", "Rate", 0.5f, 12, 5, "Hz", ParameterScale::Logarithmic))),
      depth(add(ParameterInfo::continuous("depth", "Depth", 0, 100, 50, "%")))
{
}

void Tremolo::prepare(double newSampleRate, int)
{
    sampleRate = newSampleRate;
    depthRamp.prepare(sampleRate, 0.02);
    reset();
}

void Tremolo::reset() noexcept
{
    phase = 0;
    depthRamp.restart();
}

void Tremolo::process(AudioBuffer& buffer) noexcept
{
    const auto step = double(rate.get()) / sampleRate;
    depthRamp.setTarget(depth.get() * 0.01f);
    for (int i = 0; i < buffer.numFrames(); ++i)
    {
        const auto wave = 0.5f - 0.5f * float(std::cos(2.0 * std::numbers::pi * phase));
        const auto gain = 1.0f - depthRamp.next() * wave;
        for (int channel = 0; channel < kNumChannels; ++channel)
            buffer.channel(channel)[i] *= gain;
        phase += step;
        if (phase >= 1.0)
            phase -= 1.0;
    }
}

/** Found by the build through the name of this file. */
void registerTremolo(ModuleRegistry& registry)
{
    registry.add<Tremolo>();
}

} // namespace gtr
```

The function at the end is the registration. It is called `register` plus the name of the file, and a file with several modules adds all of them there. If it is missing, the linker stops the build and names it. Code that is not a module, such as the microphone model that the cabinet uses, belongs in `dsp_core/src/modules/parts/`.

The category decides in which menu the module appears and where the editor allows it, see `gtr/graph/PlacementRules.h`. New modules are last in their menu. A fourth value in `ModuleInfo`, `menuPosition`, puts them elsewhere.

### 3. Test it

The tests find the module by themselves. They check its description, run it through all of its parameters and make sure that it stays stable and neither clicks, allocates nor locks. Add tests for what is special about yours, such as a frequency response, in a new file `tests/TremoloTests.cpp` with its own `TEST_SUITE_BEGIN`, which is found as well.

```sh
cmake -S . -B build -DGUITAR_PLUGIN=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### 4. Put it into a rig

A preset is a graph of nodes and connections. Copy one from [`presets/`](presets), add a node and lead a connection through it:

```json
{ "id": "tremolo", "type": "effect.tremolo", "parameters": { "rate": 6, "depth": 70 } }
```

```json
{ "from": "overdrive", "to": "tremolo" },
{ "from": "tremolo", "to": "distortion" }
```

Listen without a host, then load the same file with "Load Preset" in the plugin:

```sh
build/guitar_render --in dry.wav --out wet.wav --preset my_rig.json --set tremolo/depth=90
```

The editor draws the controls from the parameter descriptions. Only change `makeDefaultPreset()` if the module should be part of the rig that every new instance starts with. This moves the fixed host parameters, so after the first release it would break the automation of existing projects.

## Adding a complete amp

An amp is two modules, so that effects fit into the loop between them:

- The **preamp** has `ModuleCategory::Preamp`. Its `ModuleInfo` also gives `ampName`, the label of the complete amp, and `powerAmp`, the type id of the other half. The editor then offers the complete amp in its menu.
- The **power amp** has `ModuleCategory::PowerAmp`.

Scale the output of the preamp to about the level of a guitar and compensate for it in the power amp. `CleanAmp.cpp` and `HighGainAmp.cpp` show both halves. An amp without a loop can be a single module with `ModuleCategory::Amplifier`.

## Settings that are not numbers

Files and texts are described in `properties()`. The editor shows a button for each of them, presets store the values, and `setProperty()` receives what the user has entered. `PropertyInfo::activatedBy` names a parameter that the editor then sets, so that a new file is heard at once. `Cabinet.cpp` shows all of it.

## When the framework does have to change

| What is new | Where |
|---|---|
| A category of modules with its own place in the signal flow | `ModuleCategory`, the rules in `PlacementRules.cpp`, colour and menu title in `plugin/Theme.h`, the order of the menus in `RoutingView::addModuleItems()` |
| Something that modules need from outside, for example the tempo of the host | A member of `ModuleContext`. Existing modules stay as they are. |
| A control that is no knob, switch, list, file or text, for example a curve | `ParameterKind` or `PropertyInfo::Kind` and `plugin/Editor.cpp` |
| A new parameter for a module of the default rig | One line in `parametersAddedLater()`, so that the host parameters of existing projects stay in place |

## Rules for modules

1. **`listen()`, `process()` and `reset()` run on the audio thread.** No allocation, lock, file access, logging or exception. Allocate in `prepare()`.
2. **The buffer is always stereo** and never longer than announced, but may be shorter.
3. **Read parameters once per block** and smooth everything that would click: gains with `LinearRamp`, filter settings with `BlockSmoother`. `Biquad` and `ToneStack` glide to new coefficients by themselves. Restart both in `reset()`.
4. **Ids are forever.** Presets and automation refer to type ids and parameter ids. Labels may change.
5. **Oversample distortion.** Offer `Oversampler::parameter()`, get the factor from `Oversampler::factorFor()` with the factor that the module needs at 48 kHz, run the nonlinear part in `Oversampler::process()` and return `Oversampler::kLatency` from `latencySamples()`.
6. **React to the playing** by overriding `listen()`, which receives the clean guitar before every `process()`. See `NoiseGate.cpp`.
7. **Report latency** in `latencySamples()`. It must stay constant between two calls of `prepare()`.
8. **Aim for the level of the input** at default settings, so that modules can be exchanged freely.
9. **Larger data** such as an impulse response goes from the main thread to the audio thread through a `RealtimeSlot`. See `Cabinet.cpp`.
10. **No brand names** of amps, pedals, cabinets or microphones in labels, ids or file names.

Useful parts in `dsp_core/include/gtr/dsp/`: `ToneStack` calculates the passive tone circuit from its component values, `TubeStage` is a triode stage with grid and cathode behaviour, `Filters` has one-pole filters and biquads, and `DelayLine` interpolates for modulation effects. `HighGainAmp.cpp` shows how they form an amp.

## Documentation of the interfaces

Everything public in `dsp_core/include/` has a Doxygen comment: a sentence about the purpose, `@param` and `@return`, and `@par Thread` where the thread matters. `mkdir -p build && doxygen` in the main folder writes the pages to `build/docs/html` and lists what is missing. Continuous integration refuses gaps. Start with `gtr::IAudioModule`.

## Style

`.clang-format` defines the layout. Warnings are errors in continuous integration. Comments explain why, not what.

## Dependencies

Only MIT, BSD, ISC, Apache 2.0, Boost, Zlib and similar licences. **No GPL or LGPL, and no JUCE.** This also applies to copied code and to impulse responses. [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) lists the steps.

## Commits and pull requests

- One topic per commit. The first line says what the commit does, in the imperative and under 72 characters: `Add tremolo effect`. If the reason is not obvious, explain it after an empty line.
- Add a line to `CHANGELOG.md` for everything that users notice.
- The pull request template asks for the rest.
