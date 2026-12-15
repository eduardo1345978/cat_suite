# "Kocúr v mozgu" - a braindance piece made only with Cat Suite plug-ins.
# 107.14 BPM (one bar = 2.24 s, the demo renderer's bar), D minor, 40 bars.
import os, subprocess, numpy as np, wave

B = '/home/claude/build/'
DR = B + 'Tests/DemoRender_artefacts/Release/DemoRender'
BPM = 60.0 / (2.24 / 4)
BARS = 40
SECS = BARS * 2.24 + 4
OUT = '/tmp/bd/'
os.makedirs(OUT, exist_ok=True)

def render(name, plugin, preset, env):
    e = dict(os.environ, DEMO_SECONDS=str(SECS), DEMO_BPM='%.6f' % BPM, **env)
    r = subprocess.run([DR, OUT + name + '.wav', 'inst', B + plugin, preset], env=e, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=900)
    bad = [l for l in (r.stdout + r.stderr).splitlines() if 'no param' in l.lower() or 'not found' in l.lower()]
    print(name, 'ok' if r.returncode == 0 else 'FAIL %d' % r.returncode, bad[:3])

def bars(fn):  # a value for every bar, as the renderer's "a|b|c" list
    return '|'.join('%g' % fn(b) for b in range(BARS + 2))

def seq(units):  # [(pitch or None, beats)]
    return ' '.join(('r' if p is None else str(p)) + ':%g' % d for p, d in units)

chords = ['Dm', 'Am', 'Bb', 'C']          # two bars each, five times round
def chord_at(bar): return chords[(bar // 2) % 4]

# ---------------- music box melody (Glide-Cat "Dusty Music Box")
motif = {
 'Dm': [(74,.5),(81,.5),(77,.5),(81,.5),(74,.5),(81,.5),(77,.5),(76,.5),(74,1),(72,.5),(69,.5),(72,1),(None,1)],
 'Am': [(72,.5),(76,.5),(81,.5),(76,.5),(72,.5),(76,.5),(81,.5),(84,.5),(81,1),(79,.5),(76,.5),(77,1),(None,1)],
 'Bb': [(70,.5),(74,.5),(77,.5),(74,.5),(70,.5),(74,.5),(77,.5),(82,.5),(81,1),(77,.5),(74,.5),(77,1),(None,1)],
 'C':  [(72,.5),(76,.5),(79,.5),(76,.5),(72,.5),(76,.5),(79,.5),(84,.5),(81,1),(79,.5),(76,.5),(79,1.5),(None,.5)],
}
mel = []
for unit in range(BARS // 2):
    bar = unit * 2
    on = bar < 8 or 16 <= bar < 20 or 20 <= bar < 32 or bar >= 36
    up = 12 if 24 <= bar < 32 else 0
    mel += [((p + up) if p and on else None, d) for p, d in motif[chord_at(bar)]]
render('mel', 'GlideCat/GlideCat_artefacts/Release/VST3/Glide-Cat.vst3', 'Dusty Music Box', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(mel)})

# ---------------- pad (Glide-Cat "VHS Pad"), one render per chord tone
tones = {'Dm': (62,65,69), 'Am': (60,64,69), 'Bb': (62,65,70), 'C': (64,67,72)}
for k in range(3):
    s = []
    for unit in range(BARS // 2):
        bar = unit * 2
        s.append((tones[chord_at(bar)][k] if bar < 36 else None, 8))
    render('pad%d' % k, 'GlideCat/GlideCat_artefacts/Release/VST3/Glide-Cat.vst3', 'VHS Pad', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(s)})

# ---------------- choir on top (Sing-Cat "Glass Ahh")
top = {'Dm': 77, 'Am': 76, 'Bb': 77, 'C': 79}
s = []
for unit in range(BARS // 2):
    bar = unit * 2
    on = 2 <= bar < 4 or 16 <= bar < 20 or 28 <= bar < 36
    s.append((top[chord_at(bar)] if on else None, 8))
render('choir', 'SingCat/SingCat_artefacts/Release/VST3/Sing-Cat.vst3', 'Glass Ahh', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(s)})

# ---------------- acid line (Fat-Cat "Acid Line"), 16ths
root = {'Dm': 38, 'Am': 33, 'Bb': 34, 'C': 36}
pat = [0, None, 12, 0, 7, None, 12, 10, 0, 0, 12, None, 3, 5, 12, 7]
s = []
for bar in range(BARS):
    on = 8 <= bar < 16 or 20 <= bar < 36
    for i, o in enumerate(pat):
        s.append((root[chord_at(bar)] + o if (on and o is not None) else None, 0.25))
cut = bars(lambda b: 0.25 + 0.5 * ((b % 8) / 7.0) if b < 32 else 0.8)   # the filter opens over every 8 bars
render('acid', 'FatCat/FatCat_artefacts/Release/VST3/Fat-Cat.vst3', 'Acid Line', {'DEMO_NOTES': 'seq', 'DEMO_SEQ': seq(s), 'DEMO_BARS': 'Cutoff=' + cut})

# ---------------- drums (Brute-Cat "Cat Brain Dance")
def section(b):
    if b < 4 or b >= 36: return 'none'
    if b < 8: return 'intro'
    if 16 <= b < 20: return 'break'
    if 32 <= b < 36: return 'chaos'
    return 'full'
plays = {'none': set(), 'intro': {1, 3, 7}, 'break': {3, 4, 7}, 'full': {1, 2, 3, 4, 6, 7}, 'chaos': {1, 2, 3, 4, 6, 7}}
bars_spec = ['Voice %d Mute=%s' % (v, bars(lambda b, v=v: 0 if v in plays[section(b)] else 1)) for v in range(1, 9)]
bars_spec.append('Buzz Rolls=' + bars(lambda b: 1 if (12 <= b < 16 or b in (26, 27, 30, 31) or 32 <= b < 36) else 0))
bars_spec.append('XY Filter=' + bars(lambda b: 0.2 if b in (15, 31) else 0.85 if 32 <= b < 36 and b % 2 else 0.5))
bars_spec.append('XY Heat=' + bars(lambda b: 0.55 if 32 <= b < 36 else 0.0))
render('drums', 'BruteCat/BruteCat_artefacts/Release/VST3/Brute-Cat.vst3', 'Cat Brain Dance',
       {'DEMO_NOTES': 'none', 'DEMO_SET': 'Play (own clock)=1', 'DEMO_BARS': ';'.join(bars_spec)})
