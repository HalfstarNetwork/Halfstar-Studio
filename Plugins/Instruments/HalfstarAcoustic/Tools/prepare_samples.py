#!/usr/bin/env python3
"""Prepares the recordings used by Halfstar Acoustic.

    prepare_samples.py <folder with one sub-folder of recordings per instrument>

Every source is CC0 (public domain), see ../Resources/SOURCES.md. For each note: trims the
silence, measures the real pitch, finds a loop for the sustained instruments (crossfaded, so it
is seamless), evens out the level and writes an Ogg file plus a line in zones.txt:

    <file> <key> <tuning in cents> <loop start> <loop end> <gain>

Needs numpy and ffmpeg. Only used when changing the sounds, not during the build.
"""
import math
import pathlib
import re
import subprocess
import sys

import numpy as np

SR = 44100
OUT = pathlib.Path(__file__).resolve().parent.parent / "Resources"
NOTES = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}

# folder: (name, channels, seconds kept, looped, octave to add to the note in the file name)
INSTRUMENTS = {
    "piano": ("Piano", 2, 6.0, False, 0),
    "guitar": ("Nylon guitar", 1, 4.0, False, 0),
    "bass": ("Upright bass", 1, 2.5, False, 1),
    "violin": ("Violins", 2, 3.6, True, 1),
    "cello": ("Cellos", 2, 3.6, True, 1),
    "flute": ("Flute", 1, 3.2, True, 1),
    "trumpet": ("Trumpet", 1, 3.0, True, 1),
    "harp": ("Harp", 1, 4.0, False, 0),
    "marimba": ("Marimba", 1, 1.6, False, 1),
    "glock": ("Glockenspiel", 1, 2.5, False, 1),
}


def read(path, channels):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-f", "f32le", "-ac", str(channels), "-ar", str(SR), "-"],
                         check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.float32).reshape(-1, channels).copy()


def write(path, audio):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ac", str(audio.shape[1]), "-ar", str(SR), "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "5", "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact", str(path)],
                   input=audio.astype(np.float32).tobytes(), check=True)


def pitch(mono, guess):
    """Fundamental in MIDI notes: normalized autocorrelation around the named note."""
    seg = mono[int(0.12 * SR):int(0.12 * SR) + 16384].astype(np.float64)
    seg = seg - seg.mean()
    size = 1 << 16
    ac = np.fft.irfft(np.abs(np.fft.rfft(seg, size)) ** 2)[: len(seg)]
    energy = np.cumsum((seg ** 2)[::-1])[::-1]
    norm = ac / np.sqrt(energy[0] * np.maximum(energy, 1e-12))
    f = 440 * 2 ** ((guess - 69) / 12)
    lo, hi = int(SR / f / 2 ** (0.7 / 12)), int(math.ceil(SR / f * 2 ** (0.7 / 12))) + 1
    i = lo + int(np.argmax(norm[lo:hi]))
    a, b, c = norm[i - 1], norm[i], norm[i + 1]
    shift = float(np.clip(0.5 * (a - c) / (a - 2 * b + c), -0.5, 0.5)) if a - 2 * b + c < 0 else 0.0
    midi = 69 + 12 * math.log2(SR / (i + shift) / 440)
    if f > 400:
        # short periods are only a few samples long: refine on the spectrum
        spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), size))
        lo, hi = int(f * 2 ** (-0.7 / 12) * size / SR), int(f * 2 ** (0.7 / 12) * size / SR) + 1
        i = lo + int(np.argmax(spec[lo:hi]))
        a, b, c = np.log(spec[i - 1: i + 2] + 1e-12)
        midi = 69 + 12 * math.log2((i + (0.5 * (a - c) / (a - 2 * b + c) if a - 2 * b + c < 0 else 0)) * SR / size / 440)
    return midi


def make_loop(x):
    """Loop points for a sustained note, with the end crossfaded into what precedes the start."""
    mono = x.mean(axis=1)
    fade = int(0.25 * SR)
    start = int(1.0 * SR)
    end_min, end_max = int(2.4 * SR), len(x) - 64
    probe = mono[start - 2048: start + 2048]
    window = mono[end_min - 2048: end_max + 2048]
    corr = np.correlate(window, probe, "valid")
    power = np.sqrt(np.convolve(window ** 2, np.ones(len(probe)), "valid")) + 1e-9
    end = end_min + int(np.argmax(corr / power))
    end = min(end, len(x) - 1)
    t = np.linspace(0, 1, fade)[:, None]
    x[end - fade:end] = x[end - fade:end] * np.sqrt(1 - t) + x[start - fade:start] * np.sqrt(t)
    return x[: end + 32], start, end


def main(source):
    for folder, (name, channels, seconds, looped, octave) in INSTRUMENTS.items():
        files = sorted((source / folder).glob("*"))
        zones = []
        dest = OUT / name
        dest.mkdir(parents=True, exist_ok=True)
        for old in dest.glob("*"):
            old.unlink()
        for f in files:
            m = re.match(r"([A-G]#?)(\d)", f.stem)
            if not m or f.stem.endswith("_l"):
                continue
            x = read(f, channels)
            mono = x.mean(axis=1)
            loud = np.flatnonzero(np.abs(mono) > np.abs(mono).max() * 0.02)
            x = x[max(0, loud[0] - 64):]
            guess = NOTES[m[1]] + 12 * (int(m[2]) + 1 + octave)
            midi = pitch(x.mean(axis=1), guess)
            if abs(midi - guess) > 0.3:
                midi = guess  # stiff strings at the ends of the piano: trust the name, not the partials
            key = round(midi)
            x = x[: int(seconds * SR)]
            start = end = 0
            if looped:
                x, start, end = make_loop(x)
            else:
                n = min(len(x), int(0.4 * SR))
                x[-n:] *= (np.linspace(1, 0, n) ** 2)[:, None]
            x[:32] *= np.linspace(0, 1, 32)[:, None]
            zones.append([key, midi, x, start, end, f.name])
        zones.sort(key=lambda z: z[0])
        lines = []
        seen = set()
        for key, midi, x, start, end, src in zones:
            if key in seen:
                continue
            seen.add(key)
            peak = np.abs(x).max()
            x = x * (0.8 / peak)
            loudness = math.sqrt(float((x[: int(0.6 * SR)] ** 2).mean()))
            file = f"{key:03d}.ogg"
            write(dest / file, x)
            lines.append(f"{file} {key} {round((midi - key) * 100, 1)} {start} {end} {min(3.0, 0.16 / loudness):.3f}")
            print(f"{name:14s} {src:22s} -> key {key:3d} {(midi - key) * 100:+6.1f} ct")
        (dest / "zones.txt").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main(pathlib.Path(sys.argv[1]))
