# "Hrdzavá továreň" - a little song in the spirit of old-machine adventure-game music (original, not a copy):
# a wobbly clarinet, a music box, a wheezing pump organ, a toy piano, a soft plucked bass and ticking clicks.
# Rust-Cat plays almost everything; Fat-Cat the bass, Brute-Cat the clicks. D minor: Dm Bb Gm A7, two bars each.
import os, subprocess, numpy as np, wave

B = '/home/claude/build/'
DR = B + 'Tests/DemoRender_artefacts/Release/DemoRender'
RUST = 'RustCat/RustCat_artefacts/Release/VST3/Rust-Cat.vst3'
BPM = 60.0 / (2.24 / 4)
BARS = 32
SECS = BARS * 2.24 + 6
OUT = '/tmp/rust_song/'
os.makedirs(OUT, exist_ok=True)

def render(name, plugin, preset, env, mode='inst'):
    e = dict(os.environ, DEMO_SECONDS=str(SECS), DEMO_BPM='%.6f' % BPM, DISPLAY=':99', **env)
    r = subprocess.run([DR, OUT + name + '.wav', mode, B + plugin, preset], env=e, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=900)
    bad = [l for l in (r.stdout + r.stderr).splitlines() if 'no param' in l.lower() or 'not found' in l.lower()]
    print(name, 'ok' if r.returncode == 0 else 'FAIL', bad[:3])

def seq(units): return ' '.join(('r' if p is None else ('+'.join(map(str, p)) if isinstance(p, tuple) else str(p))) + ':%g' % d for p, d in units)
def bars(fn): return '|'.join('%g' % fn(b) for b in range(BARS + 2))
chords = ['Dm', 'Bb', 'Gm', 'A7']
def chord_at(bar): return chords[(bar // 2) % 4]

# ---- the clarinet: a sad little tune, the leading tone (C#) over A7 pulls it home
tune = {
 'Dm': [(69,1.5),(65,.5),(64,1),(62,1),(69,1),(70,.5),(69,.5),(None,2)],
 'Bb': [(70,1.5),(65,.5),(62,1),(65,1),(74,2),(None,2)],
 'Gm': [(67,1),(70,.5),(74,.5),(72,1),(70,1),(69,1.5),(67,.5),(None,2)],
 'A7': [(73,1),(76,1),(73,.5),(70,.5),(69,1),(67,1),(64,1),(None,2)],
}
cl = []
for u in range(BARS // 2):
    bar = u * 2
    on = 8 <= bar < 16 or 24 <= bar < 30
    cl += [(p if on else None, d) for p, d in tune[chord_at(bar)]]
render('clarinet', RUST, 'Rusty Clarinet', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(cl)})

# ---- the music box: broken chords in eighths, all the way through (thinner in the middle)
arp = {'Dm': [74,77,81,77], 'Bb': [70,74,77,74], 'Gm': [79,82,86,82], 'A7': [81,85,88,91]}
mb = []
for bar in range(BARS):
    a = arp[chord_at(bar)]
    if bar >= 31: mb.append((None, 4)); continue
    sparse = 16 <= bar < 24
    for k in range(8): mb.append((a[k % 4] if (not sparse or k % 2 == 0) else None, .5))
render('musicbox', RUST, 'Tiny Music Box', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(mb)})

# ---- the pump organ: long chords from bar 4
org = {'Dm': (50,57,62,65), 'Bb': (46,53,58,62), 'Gm': (43,50,55,58), 'A7': (45,52,55,61)}
og = []
for u in range(BARS // 2):
    bar = u * 2
    og.append((org[chord_at(bar)] if 4 <= bar < 30 else None, 8))
render('organ', RUST, 'Attic Pump Organ', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(og)})

# ---- the toy piano answers the clarinet in the middle part (bars 16-24): little falling figures
ans = {'Dm': [(81,.5),(77,.5),(74,1)], 'Bb': [(82,.5),(77,.5),(74,1)], 'Gm': [(79,.5),(74,.5),(70,1)], 'A7': [(85,.5),(81,.5),(76,1)]}
tp = []
for u in range(BARS // 2):
    bar = u * 2
    if 16 <= bar < 24: tp += [(None, 2)] + ans[chord_at(bar)] + [(None, 2)] + ans[chord_at(bar)][::-1][:2] + [(None, .5)]   # 2+2+2+1.5+.5 = 8 beats
    else: tp.append((None, 8))
render('toypiano', RUST, 'Toy Piano Factory', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(tp)})

# ---- a soft plucked bass: root and fifth, a walk up into the next chord
root = {'Dm': 38, 'Bb': 34, 'Gm': 31, 'A7': 33}
bs = []
for bar in range(BARS):
    r = root[chord_at(bar)]
    if 4 <= bar < 30: bs += [(r, 1), (None, 1), (r + 7, 1), (r + (10 if bar % 2 else 12), 1)]
    else: bs.append((None, 4))
render('bass', 'FatCat/FatCat_artefacts/Release/VST3/Fat-Cat.vst3', 'Bass', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(bs)})

# ---- ticking clicks: Brute-Cat's tiny glitch kit, quietly, from bar 4
render('clicks', 'BruteCat/BruteCat_artefacts/Release/VST3/Brute-Cat.vst3', 'Frozen Clicks',
       {'DEMO_NOTES': 'none', 'DEMO_SET': 'Play (own clock)=1,Tempo (own clock)=%g,Pad=0' % ((BPM - 60) / 180),
        'DEMO_BARS': ';'.join('Voice %d Mute=%s' % (v, bars(lambda b: 0 if 4 <= b < 30 else 1)) for v in range(1, 9))})

def load(n):
    with wave.open(OUT + n + '.wav') as w:
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16 if w.getsampwidth() == 2 else np.int32).astype(np.float64)
        x = x.reshape(-1, w.getnchannels()); return x / np.abs(x).max(), w.getframerate()
mix = {'clarinet': 0.55, 'musicbox': 0.3, 'organ': 0.33, 'toypiano': 0.3, 'bass': 0.42, 'clicks': 0.22}
M = None
for n, g in mix.items():
    x, sr = load(n)
    if M is None: M = x * g
    else:
        k = min(len(M), len(x)); M = M[:k] + x[:k] * g
M /= np.abs(M).max() / 0.9
with wave.open(OUT + 'mix.wav', 'w') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(sr); w.writeframes((M * 32767).astype(np.int16).tobytes())
print('mix', round(len(M) / sr, 1), 's')
