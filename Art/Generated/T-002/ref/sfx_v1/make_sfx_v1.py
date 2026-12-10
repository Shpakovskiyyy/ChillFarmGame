"""Deterministic, synthesised wooden UI sounds."""
from pathlib import Path
import math, random, struct, wave

ROOT = Path(__file__).resolve().parent
RATE = 48000

def sound(name, frequency, duration, peak_db, seed, double=False):
    rng = random.Random(seed)
    count = round(duration * RATE)
    noise = 0.0
    samples = []
    for i in range(count):
        t = i / RATE
        value = 0.0
        for offset in ((0.0, 0.105) if double else (0.0,)):
            u = t - offset
            if u < 0: continue
            attack = min(1.0, u / 0.003)
            decay = math.exp(-u * (26 if not double else 23))
            value += attack * decay * sum(a * math.sin(2 * math.pi * frequency * ratio * u) for ratio, a in ((1, 1), (1.51, .32), (2.12, .15)))
        noise = .8 * noise + .2 * rng.uniform(-1, 1)
        value += noise * math.exp(-t * 420) * .28
        value *= min(1, (duration - t) / .012)
        samples.append(value)
    mean = sum(samples) / len(samples)
    samples = [v - mean for v in samples]
    scale = (32767 * 10 ** (peak_db / 20)) / max(map(abs, samples))
    pcm = [round(x * scale) for x in samples]
    pcm[0] = pcm[-1] = 0
    with wave.open(str(ROOT / 'sfx' / (name + '.wav')), 'wb') as out:
        out.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
        out.writeframes(struct.pack('<%dh' % len(pcm), *pcm))


def main():
    (ROOT / 'sfx').mkdir(parents=True, exist_ok=True)
    names = []
    for kind, freqs, durations, level in [('hover', (620, 680, 740, 790), (.085, .095, .105, .115), -14), ('click', (285, 320, 355, 390), (.16, .18, .20, .22), -7)]:
        for i, (f, d) in enumerate(zip(freqs, durations), 1):
            name = 'ui_%s_%02d' % (kind, i)
            sound(name, f, d, level, i + (0 if kind == 'hover' else 10))
            names.append(name)
    name = 'ui_disabled_01'
    sound(name, 165, .27, -10, 30, True)
    names.append(name)
    html = '<!doctype html>\n<html lang="en"><meta charset="utf-8"><title>Wooden UI sounds</title><body><h1>Wooden UI sounds</h1>\n'
    html += ''.join('<p>%s.wav<br><audio controls src="%s.wav"></audio></p>\n' % (n, n) for n in names)
    (ROOT / 'sfx' / 'index.html').write_text(html + '</body></html>\n', encoding='utf-8')

if __name__ == '__main__':
    main()
