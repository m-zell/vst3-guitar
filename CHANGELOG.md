# Changelog

## Unreleased

- For developers: a new module needs only its own files. The build finds and registers it, and no list in the framework has to be extended. All public interfaces have Doxygen comments, which continuous integration checks
- An impulse response that was just loaded is now also heard at once when the cabinet has no free host parameter for *IR Source*
- Placement rules in the editor: amps and cabinets can only be placed where the signal suits them, for example a cabinet only behind a power amp. Menus disable what does not fit, and a crossed circle marks unsuitable places while a block is dragged. Power amps come with a complete amp and can be replaced, but not removed on their own. Projects and presets with another order load and sound as before, and the blocks concerned are marked
- Presets in the plugin: a list with the built-in sounds and your own presets, with search, renaming, deleting and import. The name of the current sound is always visible and marked when it was edited, and **<** and **>** go through the list. *Save* and *Save As* replace the file dialog
- The row for quick switching shows favorites, up to eight built-in sounds or own presets. It starts with the four built-in ones
- Choosing a preset keeps the tuner, the input level and the master level and can be undone. *Load Preset* used to replace them
- New look of the editor: a drawn ZAT logo in place of the plain title, controls and blocks with depth, lamps that glow, larger knobs with scale marks. Modules that are on but in a muted path now have a dim lamp. The window is 16 points higher
- New level control for the input, from -24 to +24 dB, with a level meter. It is in the first block, together with the tuner. With a quiet guitar signal the clean templates were up to 14 dB quieter than the lead sound. Turned up until hard strumming reaches about -6 dB, the templates are close to equally loud. It can be automated as "Input Level", and projects from before this change play as they did. It uses the second to last host parameter
- The template Black Anvil has more mids and less boom, so that it stands out better in a mix
- Cabinets are equally loud at every sample rate. Projects at 88.2 and 96 kHz were about 3 dB too loud and those at 176.4 and 192 kHz about 6 dB. They now play at the level of a project at 48 kHz
- Heavy Distortion no longer thumps when it is switched on or when playback starts
- Tone controls, equalisers, presence and the microphone settings move without small clicks, also with automation and when templates change
- Inserting a module with latency while playing no longer clicks
- A single invalid sample from another plugin no longer silences the rig until the next reset
- Level control for the master output, from silence to +12 dB, with a level meter and a clip warning. It changes neither the balance of the amps nor their distortion, does not affect the auxiliary outputs and can be automated as "Master Output Level". Projects and presets from before this change play at 0 dB as they did. It uses the last host parameter, so the others keep their places
- Oversampling has the new setting Auto, which is the default. It picks the factor from the sample rate of the project: at 96 kHz the distorting modules sound as clean as at 48 kHz and need half the factor. Overdrive now uses 4x at 48 kHz instead of 2x. Presets and projects with 1x, 2x or 4x keep their setting. Host automation of this parameter needs to be drawn again, because it now has four steps
- Four built-in templates in a row at the top of the editor, from clean to lead: Morning Glass, Velvet Ember, Black Anvil and Comet Trail. They switch without a gap while playing, and *Undo* brings back the previous rig with all its settings
- New effect Noise Gate. It listens to the clean guitar wherever it is placed, also in the effects loop. The default rig has one in front of the effects (off) and one in the loop of the high-gain amp (on). Threshold, hysteresis, attack, hold, release, reduction and the detection of damped strings can be changed while playing. It closes as soon as the strings are damped, even if handling noise is louder than the threshold
- Graphical editor: the signal flow is shown as blocks. Modules can be inserted, moved, replaced, renamed and removed, parallel paths added and copied, with undo and redo
- Effects loop in every amp: amps consist of a preamp and a power amp, and effects can be inserted between them. Chorus and Flanger of the default rig are now in the loop of the first amp. This replaces the types `amp.american_clean` and `amp.modern_high_gain`, so presets from before this change need to be adapted
- The signal can be split at every place of the routing: a fork below each + adds a parallel path and asks where it ends
- New effect Swedish Chainsaw: component-level model of the heavy metal pedal behind the Swedish death metal sound, with the preset `swedish_death.json`
- The plugin is called ZAT Amp Sim, short for Zell Audio Tech Amp Simulation, and has new identifiers. Hosts see it as a different plugin than the earlier test builds named "Guitar".

## 0.1.0

First version of the platform.

- Engine: module interface and registry, lock-free parameters, graph with parallel paths, latency compensation and five stereo outputs, tuner in front of everything
- Modules: Overdrive, Heavy Distortion, Chorus, Flanger, American Clean/Edge, Modern High-Gain, Cabinet & Microphone, Path Strip
- Cabinets: four calculated enclosures, WAV impulse responses that can be exchanged while playing, three microphones with position and distance
- 1x, 2x and 4x oversampling for all distorting modules
- Presets as JSON, with the whole graph and the paths of the impulse responses
- VST3 and Audio Unit with a generic editor
- `guitar_render` plays files through the engine without a host
