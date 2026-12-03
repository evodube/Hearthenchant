"""Hearthenchant's own little sounds, synthesized exactly as the concept preview makes them with WebAudio (the soul,
rune and enchanting sounds are the game's own, read from its archives at run time). Writes assets/sounds/*.wav,
44.1 kHz mono 16-bit, at the preview's own levels (not normalized). Each is made at one pitch and played at others."""
import math, random, struct, wave, os
SR = 44100
OUT = os.path.join(os.path.dirname(__file__), '..', 'assets', 'sounds')

def write(name, xs):
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(b''.join(struct.pack('<h', int(max(-1.0, min(1.0, x)) * 32767)) for x in xs))

def ramp(t, a, attack, dur, floor=0.0001):
    # linear up over attack, then exponential down to floor by dur (WebAudio's linear then exponential ramps)
    if t < attack: return a * t / attack
    return a * math.exp(math.log(floor / a) * (t - attack) / max(1e-6, dur - attack)) if t < dur else 0.0

def bell(f, vol):
    # the preview's bell: four sine partials, each its own decay
    n = int(SR * 2.5); out = []
    for i in range(n):
        t = i / SR; v = 0.0
        for m, a, d in ((1, 1, 2.4), (2.01, .45, 1.2), (3.01, .2, .7), (5.43, .12, .35)):
            v += math.sin(2 * math.pi * f * m * t) * ramp(t, vol * a, 0.006, d)
        out.append(v)
    return out

class Biquad:
    def __init__(self, kind, f, q=0.7071):
        w = 2 * math.pi * f / SR; al = math.sin(w) / (2 * q); c = math.cos(w)
        if kind == 'bandpass': b = (al, 0, -al)
        else: b = ((1 + c) / 2, -(1 + c), (1 + c) / 2)  # highpass
        a = (1 + al, -2 * c, 1 - al)
        self.c = (b[0] / a[0], b[1] / a[0], b[2] / a[0], a[1] / a[0], a[2] / a[0]); self.x1 = self.x2 = self.y1 = self.y2 = 0.0
    def __call__(self, x):
        b0, b1, b2, a1, a2 = self.c
        y = b0 * x + b1 * self.x1 + b2 * self.x2 - a1 * self.y1 - a2 * self.y2
        self.x2, self.x1, self.y2, self.y1 = self.x1, x, self.y1, y
        return y

def noise(dur, vol, kind, f, power=2, seed=1):
    # the preview's noise(): white noise fading out (1 - t)^power through a filter
    random.seed(seed); flt = Biquad(kind, f); n = int(SR * dur)
    return [flt(random.uniform(-1, 1) * (1 - i / n) ** power) * vol for i in range(n)]

def thud():
    # 140 Hz falling to 45 over a quarter second
    n = int(SR * 0.35); out = []; ph = 0.0
    for i in range(n):
        t = i / SR; fr = 140 * (45 / 140) ** min(1.0, t / 0.25)
        ph += 2 * math.pi * fr / SR
        g = 0.4 * (0.001 / 0.4) ** min(1.0, t / 0.3)
        out.append(math.sin(ph) * g)
    return out

b = bell(440.0, 0.5)                                  # played at the note's ratio to A, twice the preview's volume
write('bell_0', b)                                    # the gems' notes
write('chime_0', b)                                   # a tempering layer's (the same bell, a level of its own)
for k, f in enumerate((2400, 3200, 3900)):            # the soul spilling off the line
    write('spill_%d' % k, noise(0.08, 0.18, 'bandpass', f, seed=k + 1))
for k, f in enumerate((3000, 4000, 5000)):            # the rune hissing as it nears white heat
    write('hiss_%d' % k, noise(0.07, 1.0, 'bandpass', f, seed=k + 7))
# (a gem turning, a layer cracking and a layer setting are recorded sounds now: see assets/sounds/CREDITS.txt)
print('wrote', sorted(os.listdir(OUT)))
