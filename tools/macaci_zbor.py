# "Mačací zbor" - a downtempo song made only with Cat Suite: Brute-Cat (drums + its pad), Meow-Cat (the melody
# and a kitten choir), Sing-Cat (a glassy choir) and Dream-Cat (dreams on the meows at the end).
# 107.14 BPM (one bar = 2.24 s, the demo renderer's bar), A minor: Am F C G, two bars each, 32 bars.
import os, subprocess, numpy as np, wave

B = '/home/claude/build/'
DR = B + 'Tests/DemoRender_artefacts/Release/DemoRender'
BPM = 60.0 / (2.24 / 4)
BARS = 32
SECS = BARS * 2.24 + 5
OUT = '/tmp/song/'

def render(name, plugin, preset, env, mode='inst', inp=None):
    e = dict(os.environ, DEMO_SECONDS=str(SECS), DEMO_BPM='%.6f' % BPM, DISPLAY=':99', **env)
    args = [DR, OUT + name + '.wav', mode, B + plugin, preset] + ([inp] if inp else [])
    r = subprocess.run(args, env=e, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=900)
    bad = [l for l in (r.stdout + r.stderr).splitlines() if 'no param' in l.lower() or 'not found' in l.lower()]
    print(name, 'ok' if r.returncode == 0 else 'FAIL %d' % r.returncode, bad[:3], (r.stdout + r.stderr)[-200:] if r.returncode else '')

def bars(fn): return '|'.join('%g' % fn(b) for b in range(BARS + 2))
def seq(units): return ' '.join(('r' if p is None else str(p)) + ':%g' % d for p, d in units)
chords = ['Am', 'F', 'C', 'G']
def chord_at(bar): return chords[(bar // 2) % 4]

# ---- the meow melody: a call and an answer every 2 bars (8 beats)
phrase = {
 'Am': [(76,1),(None,.5),(72,.5),(74,1),(76,1),(None,1),(81,1.5),(None,2)],
 'F':  [(77,1),(None,.5),(76,.5),(72,1),(69,1),(None,1),(72,1.5),(None,2)],
 'C':  [(76,1),(None,.5),(79,.5),(76,1),(72,1),(None,1),(74,1.5),(None,2)],
 'G':  [(74,1),(None,.5),(71,.5),(74,1),(79,1),(None,1),(76,2),(None,1.5)],
}
mel = []
for unit in range(BARS // 2):
    bar = unit * 2
    on = 4 <= bar < 16 or 20 <= bar < 28
    mel += [(p if p and on else None, d) for p, d in phrase[chord_at(bar)]]
render('meow', 'MeowCat/MeowCat_artefacts/Release/VST3/Meow-Cat.vst3', 'Hungry Cat', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(mel)})

# ---- the kitten choir answers on beat 7 of every phrase in the second half
ans = {'Am': 84, 'F': 81, 'C': 84, 'G': 83}
s = []
for unit in range(BARS // 2):
    bar = unit * 2
    on = 12 <= bar < 16 or 20 <= bar < 28
    s += [(None, 6), (ans[chord_at(bar)] if on else None, 1), (None, 1)]
render('kittens', 'MeowCat/MeowCat_artefacts/Release/VST3/Meow-Cat.vst3', 'Happy Chirps', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(s)})

# ---- a glassy Sing-Cat choir in the break and at the end
top = {'Am': 72, 'F': 72, 'C': 67, 'G': 71}
s = []
for unit in range(BARS // 2):
    bar = unit * 2
    on = 16 <= bar < 20 or 24 <= bar < 30
    s.append((top[chord_at(bar)] if on else None, 8))
render('choir', 'SingCat/SingCat_artefacts/Release/VST3/Sing-Cat.vst3', 'Glass Ahh', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(s)})

# ---- drums: Brute-Cat Downtempo with EVOLVE, and its own pad in A minor (its 'Dark' chords are Am F C G)
def section(b):
    if b >= 30: return 'none'
    if b < 4: return 'intro'
    if 16 <= b < 20: return 'break'
    return 'full'
plays = {'none': set(), 'intro': {3, 4}, 'break': {4, 5}, 'full': {1, 2, 3, 4, 5, 6, 7, 8}}
spec = ['Voice %d Mute=%s' % (v, bars(lambda b, v=v: 0 if v in plays[section(b)] else 1)) for v in range(1, 9)]
spec.append('Pad=' + bars(lambda b: 0.0 if b >= 31 else 0.32))
spec.append('Evolve=' + bars(lambda b: 0.55 if 20 <= b < 30 else 0.25))
render('drums', 'BruteCat/BruteCat_artefacts/Release/VST3/Brute-Cat.vst3', 'Hexagon Sun',
       {'DEMO_NOTES': 'none', 'DEMO_SET': 'Play (own clock)=1,Tempo (own clock)=%g,Pad Key=%g,Pad Chords=0' % ((BPM - 60) / 180, 9 / 11),
        'DEMO_BARS': ';'.join(spec)})

# ---- Dream-Cat listens to the meows and keeps dreaming them after the cat goes quiet
render('dream', 'DreamCat/DreamCat_artefacts/Release/VST3/Dream-Cat.vst3', 'Deep Dream', {}, mode='fx', inp=OUT + 'meow.wav')

def load(n):
    with wave.open(OUT + n + '.wav') as w:
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16 if w.getsampwidth() == 2 else np.int32).astype(np.float64)
        x = x.reshape(-1, w.getnchannels()); return x / np.abs(x).max(), w.getframerate()
tracks = {'drums': 0.8, 'meow': 0.62, 'kittens': 0.32, 'choir': 0.3, 'dream': 0.0}
L = None
for n, g in tracks.items():
    x, sr = load(n)
    if n == 'dream':   # only the dream after the meows stop (bar 28 on), fading in
        t = np.arange(len(x)) / sr; env = np.clip((t - 27 * 2.24) / 2.24, 0, 1) * 0.5
        x = x * env[:, None]; g = 1.0
    L = x * g if L is None else L[:min(len(L), len(x))] + (x * g)[:min(len(L), len(x))]
L /= np.abs(L).max() / 0.9
with wave.open('/tmp/song/mix.wav', 'w') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(sr); w.writeframes((L * 32767).astype(np.int16).tobytes())
print('mix', len(L) / sr, 's')
