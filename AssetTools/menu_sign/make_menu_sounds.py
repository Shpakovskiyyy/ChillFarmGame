"""Synthesises the main menu signpost's sounds (D90): no recordings are used.

  W:\\Dev\\Blender\\5.3\\python\\bin\\python.exe AssetTools\\menu_sign\\make_menu_sounds.py

Writes mono 16 bit WAV files into Saved/AssetBuild/MenuSign; ue_import_menu_sign.py imports them.

  SignCreak  wood and rope taking weight: stick-slip clicks ringing in a few wooden resonances
  SignKnock  a knuckle on a plank: a short burst of noise and four quickly dying modes
  SignThud   the same plank damp and dead: lower modes, no bright ones
"""
import os
import wave

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'Saved', 'AssetBuild', 'MenuSign')
RATE = 44100


def seconds(length):
    return np.arange(int(length * RATE)) / RATE


def resonate(signal, frequency, decay):
    """A two-pole resonator: rings at the frequency and dies out in about decay seconds."""
    r = np.exp(-1.0 / (decay * RATE))
    a1, a2 = 2 * r * np.cos(2 * np.pi * frequency / RATE), -r * r
    out = np.zeros_like(signal)
    y1 = y2 = 0.0
    for i, x in enumerate(signal):
        y = (1 - r) * x + a1 * y1 + a2 * y2
        out[i] = y
        y1, y2 = y, y1
    return out


def low_pass(signal, cutoff):
    k = 1 - np.exp(-2 * np.pi * cutoff / RATE)
    out = np.zeros_like(signal)
    y = 0.0
    for i, x in enumerate(signal):
        y += k * (x - y)
        out[i] = y
    return out


def modes(t, partials):
    """(frequency, decay in seconds, level) per partial."""
    return sum(level * np.sin(2 * np.pi * f * t) * np.exp(-t / decay) for f, decay, level in partials)


def creak():
    rng = np.random.default_rng(3)
    t = seconds(0.42)
    pulses = np.zeros_like(t)
    at = 0.01
    while at < 0.34:
        progress = at / 0.34
        rate = 55 + 75 * np.sin(np.pi * progress)          # the slips speed up, then slow down
        pulses[int(at * RATE)] = np.sin(np.pi * progress) ** 0.7 * rng.uniform(0.5, 1.0)
        at += rng.uniform(0.82, 1.18) / rate
    body = (resonate(pulses, 430, 0.012) + 0.8 * resonate(pulses, 910, 0.007)
            + 0.45 * resonate(pulses, 1650, 0.004) + 0.3 * resonate(pulses, 190, 0.02))
    return low_pass(body, 4200)


def knock():
    rng = np.random.default_rng(5)
    t = seconds(0.26)
    click = low_pass(low_pass(rng.uniform(-1, 1, len(t)), 1600), 1600) * np.exp(-t / 0.004)
    ring = modes(t, ((196, 0.055, 1.0), (437, 0.035, 0.7), (893, 0.018, 0.4), (1520, 0.009, 0.22)))
    return ring + click * 0.9


def thud():
    rng = np.random.default_rng(9)
    t = seconds(0.22)
    click = low_pass(rng.uniform(-1, 1, len(t)), 700) * np.exp(-t / 0.008)
    ring = modes(t, ((104, 0.038, 1.0), (167, 0.026, 0.6), (281, 0.014, 0.25)))
    return low_pass(ring + click * 1.6, 900)


def write(name, signal, peak_db):
    signal = signal - np.mean(signal)
    fade_in, fade_out = int(0.001 * RATE), int(0.02 * RATE)
    signal[:fade_in] *= np.linspace(0, 1, fade_in)
    signal[-fade_out:] *= np.linspace(1, 0, fade_out)
    signal = signal / np.max(np.abs(signal)) * 10 ** (peak_db / 20)
    data = np.round(signal * 32767).astype('<i2')
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes(data.tobytes())
    spectrum = np.abs(np.fft.rfft(signal))
    centroid = np.sum(spectrum * np.fft.rfftfreq(len(signal), 1 / RATE)) / np.sum(spectrum)
    print(f'{name}: {len(signal) / RATE:.2f} s, peak {20 * np.log10(np.max(np.abs(signal))):.1f} dB, '
          f'rms {20 * np.log10(np.sqrt(np.mean(signal ** 2))):.1f} dB, offset {np.mean(signal):.5f}, '
          f'spectral centre {centroid:.0f} Hz, ends {data[0]} {data[-1]}')


def main():
    os.makedirs(OUT, exist_ok=True)
    write('SignCreak', creak(), -11.0)
    write('SignKnock', knock(), -6.0)
    write('SignThud', thud(), -8.0)


main()
