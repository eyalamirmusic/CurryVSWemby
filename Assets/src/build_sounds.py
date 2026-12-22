"""Synthesise every sound of the scene (numpy only, nothing sampled).

    python3 build_sounds.py OUTPUT_DIRECTORY

48 kHz, 16-bit WAV. The effects are mono, the crowd is stereo. Each sound has
its own random seed, so changing one leaves the others as they were.
"""

import math
import sys
import wave
import zlib
from pathlib import Path

import numpy as np

RATE = 48000
TAU = 2 * math.pi
SOUNDS = {}


def sound(peak):
    """Register a maker under its function name, normalised to a peak level."""
    def register(make):
        SOUNDS[make.__name__] = (make, peak)
        return make
    return register


def clock(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def decay(t, seconds, attack=.001):
    """An exponential fall of 60 dB in `seconds`, after a short attack."""
    return np.minimum(1, t / attack) * 10 ** (-3 * t / seconds)


def band(x, low, high, soft=.35):
    """Keep the frequencies from low to high Hz, with soft edges in octaves."""
    f = np.fft.rfftfreq(x.shape[-1], 1 / RATE)
    octave = np.log2(np.maximum(f, 1))
    rise = 1 / (1 + np.exp(-(octave - math.log2(low)) / (soft / 3)))
    fall = 1 / (1 + np.exp((octave - math.log2(high)) / (soft / 3)))
    return np.fft.irfft(np.fft.rfft(x) * rise * fall, x.shape[-1])


def noise(rng, count, low, high):
    x = band(rng.standard_normal(count), low, high)
    return x / np.abs(x).max()


def glide(t, start, end, seconds):
    """The phase of a tone that falls or rises from one pitch to another."""
    f = end + (start - end) * np.exp(-t / seconds)
    return TAU * np.cumsum(f) / RATE


def bell(t, pitch, seconds, partials=((1, 1), (2.76, .5), (5.4, .25), (8.9, .1))):
    return sum(g * np.sin(TAU * pitch * k * t) * decay(t, seconds / k ** .5) for k, g in partials)


def place(target, x, seconds, gain=1.0):
    i = int(seconds * RATE)
    n = min(len(x), len(target) - i)
    if n > 0:
        target[i:i + n] += x[:n] * gain


def hall(rng, x, wet=.25, seconds=1.1, channels=1):
    """A sports hall: a dense, darkening tail after the direct sound."""
    t = clock(seconds)
    size = len(x) if x.ndim == 1 else x.shape[1]
    total = size + len(t)
    out = []
    for c in range(channels):
        tail = band(rng.standard_normal(len(t)), 150, 3800) * decay(t, seconds, .012)
        tail /= np.sqrt((tail ** 2).sum())
        source = x if x.ndim == 1 else x[c]
        y = np.fft.irfft(np.fft.rfft(source, total) * np.fft.rfft(tail, total), total)
        y[:size] = y[:size] * wet + source
        y[size:] *= wet
        out.append(y)
    return out[0] if channels == 1 else np.stack(out)


# --- Ball and floor ------------------------------------------------------------


def dribble(rng, pitch, knock):
    t = clock(.32)
    thump = np.sin(glide(t, pitch * 2.1, pitch, .018)) * decay(t, .2)
    skin = np.sin(TAU * pitch * 5.3 * t) * decay(t, .09) * .22
    wood = noise(rng, len(t), 280, 1700) * decay(t, .05) * knock
    return hall(rng, thump + skin + wood, .2, .7)


@sound(.8)
def dribble1(rng):
    return dribble(rng, 82, .55)


@sound(.8)
def dribble2(rng):
    return dribble(rng, 87, .45)


@sound(.8)
def dribble3(rng):
    return dribble(rng, 78, .65)


@sound(.7)
def catch(rng):
    t = clock(.2)
    return hall(rng, noise(rng, len(t), 700, 3600) * decay(t, .05) + np.sin(glide(t, 260, 130, .02)) * decay(t, .1), .15, .5)


@sound(.95)
def block(rng):
    t = clock(.45)
    slap = noise(rng, len(t), 500, 5500) * decay(t, .09)
    second = np.roll(noise(rng, len(t), 900, 4500) * decay(t, .05), int(.012 * RATE)) * .6
    return hall(rng, slap + second + np.sin(glide(t, 190, 70, .04)) * decay(t, .3), .35, 1.2)


@sound(.5)
def release(rng):
    t = clock(.3)
    return noise(rng, len(t), 500, 2600) * np.sin(np.pi * np.minimum(1, t / .3)) ** 2


@sound(.8)
def swish(rng):
    t = clock(.55)
    sweep = noise(rng, len(t), 2200, 9000) * np.exp(-((t - .09) / .055) ** 2)
    net = np.zeros(len(t))
    for i in range(16):
        u = clock(.03)
        place(net, noise(rng, len(u), 1500, 7000) * decay(u, .018), .05 + .2 * rng.random() ** 1.4, .55 * rng.random())
    return hall(rng, sweep + net + noise(rng, len(t), 1200, 4000) * np.exp(-((t - .2) / .08) ** 2) * .35, .18, .7)


@sound(.95)
def dunk(rng):
    t = clock(1.3)
    rim = sum(g * np.sin(TAU * f * t + rng.random() * 6) * decay(t, s) for f, g, s in
              ((187, .8, .9), (311, .7, .8), (523, .6, .6), (742, .45, .5), (1130, .3, .35), (1710, .2, .25)))
    rattle = 1 + .5 * np.sin(TAU * 17 * t) * np.exp(-t * 4)
    slam = np.sin(glide(t, 170, 48, .05)) * decay(t, .5) * 1.6
    hit = noise(rng, len(t), 300, 4200) * decay(t, .08) * 1.3
    out = rim * rattle * .55 + slam + hit
    place(out, swish(rng)[:RATE // 2], .06, .25)
    return hall(rng, out, .3, 1.4)


def squeak(rng, start, end, seconds):
    t = clock(seconds + .04)
    phase = glide(t, start, end, seconds * .5) + 1.6 * np.sin(TAU * 63 * t)
    tone = sum(np.sin(k * phase) / k ** 1.3 for k in (1, 2, 3))
    shape = np.minimum(1, t / .008) * np.clip((seconds + .03 - t) / .03, 0, 1)
    return hall(rng, (tone + noise(rng, len(t), 1800, 6000) * .4) * shape, .25, .8)


@sound(.35)
def squeak1(rng):
    return squeak(rng, 1750, 2500, .1)


@sound(.35)
def squeak2(rng):
    return squeak(rng, 2700, 1900, .14)


def footfall(rng, pitch, seconds):
    t = clock(seconds)
    return hall(rng, np.sin(glide(t, pitch * 2, pitch, .02)) * decay(t, seconds * .8)
                + noise(rng, len(t), 200, 1300) * decay(t, .04) * .5, .2, .6)


@sound(.4)
def step_small(rng):
    return footfall(rng, 120, .12)


@sound(.8)
def step_big(rng):
    return footfall(rng, 54, .3)


@sound(.9)
def land_big(rng):
    t = clock(.6)
    return hall(rng, np.sin(glide(t, 130, 38, .05)) * decay(t, .55)
                + noise(rng, len(t), 120, 900) * decay(t, .13) * .7, .3, 1.0)


# --- Cartoon -------------------------------------------------------------------


@sound(.9)
def bonk(rng):
    t = clock(1.1)
    knock = bell(t, 410, .12, ((1, 1), (2.3, .5), (3.9, .2)))
    wobble = 11 - 4 * t
    spring = np.sin(TAU * np.cumsum(190 + 120 * np.exp(-t * 2.5) * (1 + .55 * np.sin(TAU * wobble * t))) / RATE)
    return hall(rng, knock * 1.4 + spring * decay(t, 1.1, .02) * .7, .15, .7)


@sound(.5)
def stars(rng):
    """Dizzy: small bells running round in circles over a slow, seasick wobble."""
    seconds = 4.9
    out = np.zeros(int(seconds * RATE))
    ring = [1318.5, 1760, 1480, 1975.5, 1661.2]
    at, i = 0.0, 0
    while at < seconds - .5:
        u = clock(.5)
        place(out, bell(u, ring[i % 5] * (1 + .012 * math.sin(at * 7)), .45), at, .4 + .2 * math.sin(at * 3.4))
        at += .115
        i += 1
    t = clock(seconds)
    swoon = np.sin(TAU * np.cumsum(330 + 45 * np.sin(TAU * 1.0 * t)) / RATE) * .22
    fade = np.minimum(1, t / .2) * np.clip((seconds - t) / .6, 0, 1)
    return hall(rng, (out + swoon) * fade, .25, 1.0)


def bubble(rng, start, end):
    t = clock(.14)
    return hall(rng, np.sin(glide(t, start, end, .03)) * decay(t, .13, .004), .12, .4)


@sound(.6)
def puff1(rng):
    return bubble(rng, 330, 760)


@sound(.6)
def puff2(rng):
    return bubble(rng, 420, 980)


@sound(.6)
def balloon(rng):
    out = np.zeros(int(1.6 * RATE))
    t = clock(.3)
    place(out, np.sin(glide(t, 250, 900, .09)) * decay(t, .3, .01), 0, .9)
    for i, pitch in enumerate((880, 1108.7, 1318.5, 1661.2)):
        u = clock(1.0)
        place(out, bell(u, pitch, .9), .1 + i * .07, .38)
    return hall(rng, out, .25, 1.0)


@sound(.6)
def idea(rng):
    out = np.zeros(int(1.4 * RATE))
    u = clock(1.2)
    place(out, bell(u, 1568, 1.1), 0, .7), place(out, bell(u, 2093, 1.2), .11, .8)
    return hall(rng, out, .25, 1.0)


@sound(.8)
def pop(rng):
    t = clock(.16)
    return hall(rng, noise(rng, len(t), 600, 8000) * decay(t, .035) + np.sin(glide(t, 700, 120, .012)) * decay(t, .08), .2, .6)


@sound(.75)
def buzzer(rng):
    t = clock(1.5)
    tone = sum(np.sign(np.sin(TAU * f * t)) * g for f, g in ((233, 1), (311, .8), (349, .6)))
    shape = np.minimum(1, t / .015) * np.clip((1.5 - t) / .05, 0, 1)
    return hall(rng, band(tone, 150, 3200) * shape, .35, 1.8)


# --- Crowd ---------------------------------------------------------------------

VOWELS = {"a": ((800, 1), (1200, .6), (2600, .25)), "e": ((560, 1), (1850, .55), (2550, .3)),
          "o": ((470, 1), (850, .55), (2500, .1)), "u": ((330, 1), (720, .35), (2300, .06))}


def voices(rng, seconds, count, vowel, low, high, bend, shape, spread=.12, harmonics=14):
    """A choir of strangers. bend(t) scales each pitch, shape(t) each loudness."""
    t = clock(seconds)
    out = np.zeros((2, len(t)))
    for _ in range(count):
        base = math.exp(rng.uniform(math.log(low), math.log(high)))
        late = rng.uniform(0, spread)
        u = np.clip(t - late, 0, None)
        waver = 1 + .018 * np.sin(TAU * rng.uniform(4, 6.5) * t + rng.uniform(0, 6)) + .02 * np.sin(TAU * rng.uniform(.6, 1.6) * t + rng.uniform(0, 6))
        pitch = base * bend(u) * waver
        phase = TAU * np.cumsum(pitch) / RATE
        tract = rng.uniform(.88, 1.16)
        voice = np.zeros(len(t))
        for k in range(1, harmonics + 1):
            f = pitch.mean() * k
            gain = sum(g * math.exp(-((f - c * tract) / (150 + c * .09)) ** 2) for c, g in VOWELS[vowel]) + .02
            if f < 6500:
                voice += np.sin(k * phase) * gain / k ** .35
        voice *= shape(u) * rng.uniform(.5, 1)
        pan = rng.uniform(.15, .85)
        out[0] += voice * math.cos(pan * PI2)
        out[1] += voice * math.sin(pan * PI2)
    return out / math.sqrt(count)


PI2 = math.pi / 2


def breath(rng, seconds, low, high, shape):
    t = clock(seconds)
    return np.stack([noise(rng, len(t), low, high) * shape(t) for _ in range(2)])


def swell(rise, hold, fall):
    def shape(t):
        return np.clip(t / rise, 0, 1) ** 1.5 * np.where(t > rise + hold, 10 ** (-2.2 * np.clip(t - rise - hold, 0, None) / fall), 1)
    return shape


def claps(rng, seconds, per_second, shape):
    out = np.zeros((2, int(seconds * RATE)))
    kinds = []
    for _ in range(12):
        u = clock(.05)
        centre = rng.uniform(900, 2100)
        kinds.append(noise(rng, len(u), centre * .6, centre * 1.8) * decay(u, .03))
    for at in rng.uniform(0, seconds, int(per_second * seconds)):
        k, pan, g = kinds[rng.integers(12)], rng.uniform(.1, .9), rng.uniform(.2, 1) * float(shape(np.array(at)))
        place(out[0], k, at, g * math.cos(pan * PI2)), place(out[1], k, at, g * math.sin(pan * PI2))
    return out


def cheer(rng, seconds, count, shape):
    bend = lambda t: .82 + .3 * np.clip(t / .35, 0, 1) - .05 * t / seconds
    out = voices(rng, seconds, count // 2, "a", 190, 480, bend, shape)
    out += voices(rng, seconds, count // 2, "e", 230, 620, bend, shape, .25)
    out += breath(rng, seconds, 700, 4200, shape) * .5
    return out


def fade_out(x, seconds=.3):
    n = int(seconds * RATE)
    x[..., -n:] *= np.linspace(1, 0, n)
    return x


@sound(.6)
def crowd_cheer1(rng):
    x = cheer(rng, 2.4, 26, swell(.25, .7, 1.6)) + claps(rng, 2.4, 60, swell(.3, .8, 1.5)) * .5
    return fade_out(hall(rng, x, .4, 1.2, 2))


@sound(.75)
def crowd_cheer2(rng):
    x = cheer(rng, 3.0, 36, swell(.18, 1.1, 1.9)) + claps(rng, 3.0, 110, swell(.3, 1.2, 1.8)) * .5
    return fade_out(hall(rng, x, .4, 1.3, 2))


@sound(.95)
def crowd_roar(rng):
    x = cheer(rng, 6.8, 48, swell(.15, 4.2, 3.2)) + claps(rng, 6.8, 190, swell(.6, 4.8, 2.5)) * .55
    return fade_out(hall(rng, x, .45, 1.5, 2), .6)


@sound(.7)
def crowd_ooh(rng):
    bend = lambda t: .85 + .28 * np.sin(np.pi * np.clip(t / 1.1, 0, 1)) - .12 * t
    x = voices(rng, 1.7, 38, "u", 130, 330, bend, swell(.18, .5, 1.0))
    return fade_out(hall(rng, x + breath(rng, 1.7, 250, 900, swell(.2, .4, .9)) * .12, .4, 1.2, 2))


@sound(.6)
def crowd_aww(rng):
    bend = lambda t: 1.12 - .3 * np.clip(t / 1.3, 0, 1)
    x = voices(rng, 1.8, 36, "o", 140, 340, bend, swell(.15, .5, 1.1))
    return fade_out(hall(rng, x, .4, 1.2, 2))


@sound(.65)
def crowd_gasp(rng):
    x = breath(rng, .8, 900, 5000, swell(.22, .03, .3))
    bend = lambda t: 1 + .5 * np.clip(t / .3, 0, 1)
    x += voices(rng, .8, 24, "a", 220, 420, bend, swell(.2, .05, .4)) * .6
    return fade_out(hall(rng, x, .35, 1.1, 2))


@sound(.32)
def crowd_loop(rng):
    """A murmuring hall whose end runs into its start."""
    seconds, seam = 16.0, 2.0
    total = seconds + seam
    t = clock(total)
    out = np.zeros((2, len(t)))
    for i in range(22):
        steps = np.repeat(rng.random(int(total * 5) + 2) > .42, RATE // 5)[:len(t)].astype(float)
        gate = np.convolve(steps, np.hanning(4801) / 2400, "same") * (.5 + .5 * np.sin(TAU * t / rng.uniform(5, 9) + rng.uniform(0, 6)))
        pitch = rng.uniform(95, 230)
        phase = TAU * np.cumsum(pitch * (1 + .09 * np.sin(TAU * rng.uniform(.7, 1.9) * t + rng.uniform(0, 6)))) / RATE
        voice = np.zeros(len(t))
        formants = VOWELS["aeou"[i % 4]]
        for k in range(1, 11):
            voice += np.sin(k * phase) * (sum(g * math.exp(-((pitch * k - c) / 260) ** 2) for c, g in formants) + .03)
        pan = rng.uniform(.1, .9)
        out[0] += voice * gate * math.cos(pan * PI2)
        out[1] += voice * gate * math.sin(pan * PI2)
    out /= np.abs(out).max()
    out += breath(rng, total, 180, 1500, lambda u: np.ones(len(u))) * .16
    out = hall(rng, out, .7, 1.5, 2)[:, :len(t)]
    n, m = int(seconds * RATE), int(seam * RATE)
    blend = np.sin(np.linspace(0, PI2, m))
    loop = out[:, :n].copy()
    loop[:, :m] = loop[:, :m] * blend + out[:, n:n + m] * blend[::-1]
    return loop


def main(output):
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    for name, (make, peak) in SOUNDS.items():
        x = np.atleast_2d(make(np.random.default_rng(zlib.crc32(name.encode()))))
        x = x - x.mean(1, keepdims=True)
        x = np.round(x * peak / np.abs(x).max() * 32767).astype("<i2")
        with wave.open(str(output / f"{name}.wav"), "wb") as f:
            f.setnchannels(len(x)), f.setsampwidth(2), f.setframerate(RATE)
            f.writeframes(x.T.tobytes())
        print(f"{name:14} {x.shape[1] / RATE:5.2f} s  {len(x)} ch")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else ".")
