"""Deterministic, synthesised wooden UI sounds.

Each strike is built from separate layers. Every layer is normalised on its own and then mixed at an
explicit level, so no layer silently drowns the others:
  modes    damped wooden-bar partials, smeared by a millisecond mallet contact
  grain    many weak, very short random partials (the irregularity of real timber)
  contact  a dry band-limited "tock" at the onset
  body     a low hollow resonance under the fundamental
"""
from pathlib import Path
import math, random, struct, wave

ROOT = Path(__file__).resolve().parent
RATE = 48000


def biquad(data, kind, freq, q):
    w = 2 * math.pi * freq / RATE
    alpha, c = math.sin(w) / (2 * q), math.cos(w)
    b = {'low': ((1 - c) / 2, 1 - c, (1 - c) / 2), 'high': ((1 + c) / 2, -(1 + c), (1 + c) / 2),
         'band': (alpha, 0.0, -alpha)}[kind]
    a0, a1, a2 = 1 + alpha, -2 * c, 1 - alpha
    x1 = x2 = y1 = y2 = 0.0
    out = []
    for x in data:
        y = (b[0] * x + b[1] * x1 + b[2] * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1, y2, y1 = x1, x, y1, y
        out.append(y)
    return out


def normalised(data):
    top = max(map(abs, data)) or 1.0
    return [v / top for v in data]


def damped(count, partials):
    """Sum of decaying sines; partials are (frequency, amplitude, time constant in seconds)."""
    out = [0.0] * count
    for freq, amp, tau in partials:
        w = 2 * math.pi * freq / RATE
        k = math.exp(-1 / (tau * RATE))
        env = amp
        for i in range(count):
            out[i] += env * math.sin(w * i)
            env *= k
    return out


def smear(data, rng, seconds):
    """Convolve with a short, slightly noisy contact pulse."""
    n = max(2, round(seconds * RATE))
    pulse = [math.sin(math.pi * (j + .5) / n) * (1 + .6 * rng.uniform(-1, 1)) for j in range(n)]
    total = sum(pulse)
    pulse = [p / total for p in pulse]
    out = [0.0] * len(data)
    for j, p in enumerate(pulse):
        for i in range(j, len(data)):
            out[i] += p * data[i - j]
    return out


def strike(count, rng, f0, tau, mix):
    jitter = lambda spread: 1 + rng.uniform(-spread, spread)
    # Strike position changes the balance of the upper modes from one variation to the next.
    modes = [(f0 * ratio * jitter(.025), amp * jitter(.35), tau * short * jitter(.2))
             for ratio, amp, short in ((1.0, 1.0, 1.0), (2.57, .75, .5), (2.76, .35, .42),
                                       (5.40, .40, .22), (8.93, .16, .12))]
    grain = [(f0 * rng.uniform(1.15, 7.5), rng.uniform(.2, 1.0), rng.uniform(.0015, .006)) for _ in range(14)]
    noise = [rng.uniform(-1, 1) for _ in range(count)]
    contact = biquad(biquad(noise, 'high', 1100, .8), 'low', 3800, .8)
    contact = [v * math.exp(-i / (RATE * mix['contact_tau'])) for i, v in enumerate(contact)]
    # A resonant noise tail around the fundamental keeps the knock from sounding like a pure tone.
    rough = biquad([rng.uniform(-1, 1) for _ in range(count)], 'band', f0 * 1.6, 2.5)
    rough = [v * math.exp(-i / (RATE * tau * .55)) for i, v in enumerate(rough)]
    layers = [
        (normalised(smear(damped(count, modes), rng, rng.uniform(.0007, .0012))), 1.0),
        (normalised(damped(count, grain)), mix['grain']),
        (normalised(contact), mix['contact']),
        (normalised(rough), mix['rough']),
        (normalised(damped(count, [(f0 * .52 * jitter(.04), 1.0, tau * 1.25)])), mix['body']),
    ]
    return [sum(level * layer[i] for layer, level in layers) for i in range(count)]


def sound(name, f0, tau, duration, peak_db, seed, mix, knocks=((0.0, 1.0),)):
    rng = random.Random(seed)
    count = round(duration * RATE)
    samples = [0.0] * count
    for offset, level in knocks:
        start = round(offset * RATE)
        for i, v in enumerate(strike(count - start, rng, f0 * rng.uniform(.98, 1.02), tau, mix)):
            samples[start + i] += level * v
    # Two very quiet early reflections, then tame the top end.
    dry = samples[:]
    for delay, level in ((.0043, .12), (.0097, .07)):
        d = round(delay * RATE)
        for i in range(d, count):
            samples[i] += level * dry[i - d]
    samples = biquad(biquad(samples, 'low', mix['top'], .7), 'high', 70, .7)
    attack, release = round(.0005 * RATE), round(.016 * RATE)
    for i in range(count):
        samples[i] *= min(1.0, i / attack) * min(1.0, (count - 1 - i) / release)
    mean = sum(samples) / count
    samples = [v - mean for v in samples]
    scale = (32767 * 10 ** (peak_db / 20)) / max(map(abs, samples))
    pcm = [round(v * scale) for v in samples]
    pcm[0] = pcm[-1] = 0
    with wave.open(str(ROOT / 'sfx' / (name + '.wav')), 'wb') as out:
        out.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
        out.writeframes(struct.pack('<%dh' % count, *pcm))


HOVER = dict(grain=.40, contact=.55, contact_tau=.0018, rough=.22, body=.10, top=7500)
CLICK = dict(grain=.35, contact=.50, contact_tau=.0028, rough=.38, body=.45, top=6000)
DISABLED = dict(grain=.18, contact=.22, contact_tau=.0035, rough=.45, body=.60, top=2200)


def main():
    (ROOT / 'sfx').mkdir(parents=True, exist_ok=True)
    names = []
    semitones = (-1.0, -.3, .35, 1.0)
    for kind, base, tau, durations, level, mix in (
            ('hover', 660, .009, (.062, .068, .074, .080), -14, HOVER),
            ('click', 320, .024, (.150, .165, .180, .195), -7, CLICK)):
        for i, (step, duration) in enumerate(zip(semitones, durations), 1):
            name = 'ui_%s_%02d' % (kind, i)
            sound(name, base * 2 ** (step / 12), tau, duration, level, i + (100 if kind == 'hover' else 200), mix)
            names.append(name)
    sound('ui_disabled_01', 165, .022, .27, -10, 300, DISABLED, ((0.0, 1.0), (.105, .72)))
    names.append('ui_disabled_01')
    row = '<p>%s.wav<br><audio controls src="%s"></audio></p>\n'
    html = '<!doctype html>\n<html lang="en"><meta charset="utf-8"><title>Wooden UI sounds</title><body>\n'
    html += '<h1>Wooden UI sounds</h1>\n<h2>Current</h2>\n'
    html += ''.join(row % (n, n + '.wav') for n in names)
    html += '<h2>First attempt, for comparison</h2>\n'
    html += ''.join(row % (n, '../ref/sfx_v1/%s.wav' % n) for n in names)
    (ROOT / 'sfx' / 'index.html').write_text(html + '</body></html>\n', encoding='utf-8')


if __name__ == '__main__':
    main()
