#!/usr/bin/env python3
"""Pictures for Cubase's plug-in browser: runs every <Target>Stress with CAT_SNAPSHOT (needs a display,
e.g. Xvfb) and saves snapshots/<Product Name>.png, 800 px wide. CMake copies them into each VST3 bundle
as Contents/Resources/Snapshots/<CID>_snapshot.png (see _cat_snapshot in cmake/CatPlugin.cmake).
usage: tools/make_snapshots.py <build dir>"""
import os, re, subprocess, sys, glob
from PIL import Image

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
build = sys.argv[1]
out = os.path.join(root, 'snapshots'); os.makedirs(out, exist_ok=True)
jobs = [('GrainKeys', 'Grain-Cat Keys')]   # the second plug-in in effects/GrainCat
for cm in glob.glob(os.path.join(root, '*', '*', 'CMakeLists.txt')):
    target = os.path.basename(os.path.dirname(cm))
    m = re.search(r'PRODUCT_NAME\s+"([^"$]+)"', open(cm).read())
    jobs.append((target, m.group(1) if m else ('Negative' if target == 'Negative' else None)))
for target, name in jobs:
    exe = [p for p in glob.glob(os.path.join(build, '**', target + 'Stress'), recursive=True) if os.access(p, os.X_OK) and os.path.isfile(p)]
    if not name or not exe: continue
    tmp = f'/tmp/snap_{target}.png'
    subprocess.run([exe[0]], env=dict(os.environ, CAT_SNAPSHOT=tmp), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    if not os.path.exists(tmp): print('no picture:', target); continue
    im = Image.open(tmp).convert('RGB')
    im = im.resize((800, round(800 * im.size[1] / im.size[0])), Image.LANCZOS)
    im.quantize(256, method=Image.Quantize.MEDIANCUT).save(os.path.join(out, name + '.png'))
    print('ok', name)
