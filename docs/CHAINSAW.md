# The Swedish Chainsaw module

`effect.chainsaw` models the circuit of the Boss HM-2 Heavy Metal (1983), which with all controls at maximum is the guitar sound of Swedish death metal. It is a simulation of the components, not a set of filters tuned to a recording. The project is not connected to Boss or Roland. The names belong to their owners and are used here only to say which circuit is described.

## Circuit

| Stage | What happens | Model |
|---|---|---|
| Input buffer | Source follower with a JFET | Gain 0.95, 500 ohms, 3.4 Hz high-pass |
| Two transistor stages (NPN, PNP) | Most of the gain, and the first clipping | Nodal analysis with Ebers-Moll transistors, including the shared supply behind 1 kilohm |
| Op-amp with three silicon diodes in the feedback | Asymmetric soft clipping, runs into the supply voltage | Implicit solution of diodes, capacitors and supply limits |
| Two germanium diodes in series | Block small signals: crossover distortion and the sputtering decay | Nodal analysis with both diode pairs |
| Two silicon diodes to ground | Hard clipping | together with the stage above |
| Equaliser with three gyrators | 87 Hz (Low), 958 Hz and 1278 Hz (High), up to 21 dB each | Nodal analysis, the op-amp clips at its supply |
| Output buffer | Emitter follower | 7.2 Hz high-pass |

The distortion pot does two things at once. It shunts the signal between the transistor stages and sets the gain of the op-amp. As in the original, most of its travel changes little.

All stages use the trapezoidal rule and Newton's method at the oversampled rate. `NodalCircuit` contains the solver and can be used for other circuits.

## Comparison with a reference

`tests/reference/chainsaw.cir` is the same circuit for ngspice, solved with its own code and transistor and diode models.

- **Waveform** at 768 kHz: the difference is 40 to 56 dB below the signal for seven combinations of settings, pitch and level.
- **Harmonics** 1 to 8 at 48 kHz with 4x oversampling: within 0.2 dB. A test repeats this in every build.
- **Operating point:** a builder [published voltages](https://tagboardeffects.blogspot.com/2014/05/boss-hm-2-heavy-metal.html) of a working clone. Second stage: emitter 8.2 V, base 7.5 V, collector 3.8 V. Model: 8.17 V, 7.55 V, 3.92 V. Collector of the first stage: 4.6 V, model 4.25 V.

This proves that the equations are solved correctly and that the bias is plausible. It does not prove that the netlist equals an original pedal. No original was measured.

## Sources and assumptions

Component values: parts lists of [Aion FX Graviton](https://aionfx.com/app/files/docs/graviton_documentation.pdf), [DIY Guitar Pedals Swedish Chainsaw](https://www.diyguitarpedals.com.au/shop/boms/Swedish%20Chainsaw.pdf) and PedalPCB Promethium, which agree with each other. Structure: the circuit descriptions in the second document, by [Electric Druid](https://electricdruid.net/?p=3978) and by [Chuck D. Bones](https://forum.pedalpcb.com/threads/tone-stacks-part-3-tube-screamer-hm-2-gyrators.8557). Semiconductors of the original: [Hobby-Hour](https://www.hobby-hour.com/electronics/s/hm2-heavy-metal.php).

The schematic drawing itself was not available, so the connections were reconstructed from values and descriptions. These points are inferred or estimated and are the first to check against a schematic or a pedal:

| Point | Assumption | Effect if wrong |
|---|---|---|
| Two 10 kilohm resistors around the germanium diodes | One to ground behind the pair, one in series to the silicon diodes | Strength of the gating, level behind it |
| Between the clipping and the equaliser | Buffer with unity gain, biased through 68 kilohms | Overdrive of the equaliser, depth of the cut settings |
| Orientation of the three feedback diodes | Two in series for negative half-waves | Phase of the even harmonics |
| Germanium diodes (1S188FM) | Saturation current 0.2 uA, emission coefficient 1.3 | Threshold of the gating |
| Transistors | Current gain 300, saturation current 1e-14 A | Small |
| Op-amp limits | 1.2 V and 7.9 V at a supply of 9 V | Compression at full Low and High |
| Taper of the pots | Audio for Distortion, S-shaped for Low and High | Position of the knobs, not the range of sounds |

Not modelled: noise, the electronic bypass switches, an ageing battery and the tolerance of the parts.

## Level

A sample value of 1.0 at the input counts as 1 V at the pedal. Typical guitar recordings of 0.1 to 0.5 fit. The gain is so high that the input level matters mostly for the decay. The output is scaled by 0.3, because the circuit delivers up to 4 V.
