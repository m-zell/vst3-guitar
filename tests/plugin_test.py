"""Load the finished plugin into a host and check parameters, saved state and that it sounds exactly like the engine.

Usage: python tests/plugin_test.py ZATAmpSim.vst3 guitar_render   (needs numpy and pedalboard)
"""
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from pedalboard import load_plugin
from pedalboard.io import AudioFile

RATE = 48000
failures = 0


def check(passed, what):
    global failures
    print("ok   " if passed else "FAIL ", what, flush=True)
    failures += not passed


def pluck(frequency, seconds=1.0):
    time = np.arange(int(RATE * seconds)) / RATE
    waves = [np.sin(2 * np.pi * frequency * n * time + n) * np.exp(-time * (1 + 0.6 * n)) / n for n in range(1, 13)]
    return (0.2 * sum(waves)).astype("f4")


def reference(signal, *options):
    """The same sound from the engine without a plugin around it."""
    with tempfile.TemporaryDirectory() as folder:
        source, target = (str(Path(folder) / name) for name in ("in.wav", "out.wav"))
        with AudioFile(source, "w", RATE, 1, bit_depth=32) as file:
            file.write(signal)
        subprocess.run([render, "--in", source, "--out", target, *options], check=True)
        with AudioFile(target) as file:
            return file.read(file.frames)


path, render = (str(Path(name).resolve()) for name in sys.argv[1:])    # hosts on Windows want whole paths
guitar = load_plugin(path)
check(guitar.is_effect, "is an effect")
check(guitar.preamp_a_volume == 4 and guitar.cabinet_b_enclosure == "4x12", "starts with the default rig")
check("slot_158" in guitar.parameters, "offers all host slots")
check(guitar.master_output_level_db == 0, "has the master level at 0 dB")
check(guitar.input_level_db == 0, "has the input level at 0 dB")

signal = pluck(110)
stereo = np.stack([signal, signal])


def compare(plugin, what, *options):
    sound, expected = plugin(stereo, RATE, buffer_size=512, reset=True), reference(signal, *options)
    # The host may or may not remove the latency, so accept both
    best = min(np.abs(sound[:, shift:shift + 40000] - expected[:, :40000]).max() for shift in (0, 108))
    check(np.abs(expected).max() > 0.02 and best < 1e-3, f"{what}, difference {best:.1e}")


compare(guitar, "sounds like the engine itself")

guitar.path_a_mute = True
guitar.path_b_mute = False
guitar.preamp_b_gain = 8
guitar.master_output_level_db = -6
settings = ("--set", "path_a/mute=1", "--set", "path_b/mute=0", "--set", "preamp_b/gain=8",
            "--set", "output.main/level=-6")
compare(guitar, "follows its parameters", *settings)

copy = load_plugin(path)
copy.raw_state = guitar.raw_state
check(abs(copy.preamp_b_gain - 8) < 0.01 and abs(copy.master_output_level_db + 6) < 0.01 and copy.path_a_mute, "a project keeps all settings")
compare(copy, "sounds the same after loading a project", *settings)

print(failures, "failed")
sys.exit(failures > 0)
