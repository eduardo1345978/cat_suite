# Adds more CC0 / public-domain sample packs to Brute-Cat's REAL KIT, after the VCSL groups made by brutecat_kit.py.
# usage: python3 brutecat_kit2.py <folder with the cloned packs> <instruments/BruteCat/Kit/>
# Only the audio numbers are kept (mono, 32 kHz, 16-bit raw); nothing from the packs is run or copied as-is.
import subprocess, numpy as np, re, sys, os, glob
P=sys.argv[1]; OUT=sys.argv[2]; SR=32000
DS=P+'/drum_sklad/'; UZ=P+'/uzu-drumkit/'; ML=P+'/meadowlark-factory-library/Drums - One Shot/'
SG=P+'/stargate-sample-pack/stargate-sample-pack/'; SC=P+'/supercontinent/'
groups=[ # name, folder, include regex (on the file name), max takes, max seconds
 ('Polivoks Kick', DS+'Formanta Polivoks/', r'^Bassdrum\d+', 6, 0.8),
 ('Polivoks Crunch', DS+'Formanta Polivoks/', r'^(Bdcrunch|Bdrumble|Bdhip)', 5, 0.9),
 ('Polivoks Snare', DS+'Formanta Polivoks/', r'^Snare0\d', 6, 0.6),
 ('Polivoks Clap', DS+'Formanta Polivoks/', r'^(Clap|Resclap)', 6, 0.6),
 ('Polivoks Hat', DS+'Formanta Polivoks/', r'^(Hat0|Hhv\d\.)', 6, 0.4),
 ('Polivoks Perc', DS+'Formanta Polivoks/', r'^Perc0', 8, 0.6),
 ('Polivoks Tom', DS+'Formanta Polivoks/', r'^Tom0', 6, 0.8),
 ('Drumulator Kick', DS+'Drumulator/', r'^bass', 1, 0.7),
 ('Drumulator Snare', DS+'Drumulator/', r'^snare', 1, 0.6),
 ('Drumulator Clap', DS+'Drumulator/', r'^clap', 1, 0.6),
 ('Drumulator Hat', DS+'Drumulator/', r'^hihat', 2, 0.8),
 ('Drumulator Toms', DS+'Drumulator/', r'tom', 3, 0.8),
 ('Drumulator Perc', DS+'Drumulator/', r'^(rim|clave|cowbell)', 3, 0.5),
 ('SR-88 Kick', DS+'SoundMaster SR-88/', r'^kick', 1, 0.7),
 ('SR-88 Snare', DS+'SoundMaster SR-88/', r'^snare', 2, 0.6),
 ('SR-88 Hat', DS+'SoundMaster SR-88/', r'^hihat', 2, 0.6),
 ('SpecDrum Kick', DS+'Cheetah SpecDrum Electro/', r'^kick', 1, 0.7),
 ('SpecDrum Snare', DS+'Cheetah SpecDrum Electro/', r'^(snare|clap)', 2, 0.6),
 ('SpecDrum Peow', DS+'Cheetah SpecDrum Electro/', r'^peow', 1, 0.8),
 ('PCM DP50 Kick', DS+'Technics PCM DP50/', r'^bd', 1, 0.7),
 ('PCM DP50 Snare', DS+'Technics PCM DP50/', r'^(snare|rim)', 2, 0.6),
 ('PCM DP50 Conga', DS+'Technics PCM DP50/', r'^conga', 2, 0.6),
 ('PCM DP50 Hat', DS+'Technics PCM DP50/', r'^(hihat|phh)', 3, 0.8),
 ('MFB-512 Kick', DS+'Fricke MFB512/', r'kick', 1, 0.7),
 ('MFB-512 Snare', DS+'Fricke MFB512/', r'(snare|clap)', 2, 0.6),
 ('MFB-512 Hat', DS+'Fricke MFB512/', r'hat', 2, 0.6),
 ('Sixties Kick', DS+'Sixties Rock/', r'^K68', 5, 0.8),
 ('Sixties Snare', DS+'Sixties Rock/', r'^Sn6', 5, 0.7),
 ('Sixties Hat', DS+'Sixties Rock/', r'^HHC', 5, 0.4),
 ('Sixties Ride', DS+'Sixties Rock/', r'^RC17', 4, 1.8),
 ('DR-8 Kick', DS+'Lel-DR8/', r'^kick', 2, 0.7),
 ('DR-8 Snare', DS+'Lel-DR8/', r'^snare', 2, 0.6),
 ('DR-8 Perc', DS+'Lel-DR8/', r'^(bongo|cowbell|rimshot|stick|eltom)', 5, 0.6),
 ('CR-7030 Perc', DS+'ELI CompuRhythm CR 7030/', r'^(bongo|claves|guiroshort|tom)', 4, 0.6),
 ('Uzu Kick', UZ+'bd/', r'', 6, 0.8),
 ('Uzu Snare', UZ+'sd/', r'', 5, 0.6),
 ('Uzu Hat', UZ+'hh/', r'', 5, 0.4),
 ('Uzu Clap', UZ+'cp/', r'', 2, 0.6),
 ('Uzu Break', UZ+'brk/', r'', 1, 3.0),
 ('Kickmess Distorted', ML+'Kicks/Distorted/', r'', 3, 0.8),
 ('Kickmess Snappy', ML+'Kicks/Snappy/', r'', 5, 0.6),
 ('Kickmess Deep', ML+'Kicks/Deep/', r'', 5, 1.0),
 ('Karoryfer Kick', SG+'karoryfer/kicks/', r'', 5, 0.8),
 ('Karoryfer Snare', SG+'karoryfer/snares/', r'', 5, 0.7),
 ('Karoryfer Perc', SG+'karoryfer/percussion/', r'', 8, 0.7),
 ('Fugue Toms', SG+'fugue-state-audio/drums/toms/', r'', 6, 0.9),
 ('Fugue Perc', SG+'fugue-state-audio/drums/percussion/', r'', 8, 0.6),
 ('Fugue Hats', SG+'fugue-state-audio/drums/hihats/', r'', 6, 0.5),
 ('Microlag Drums', SG+'microlag/One-Shots/Drums/', r'', 6, 0.7),
 ('Vocal Shots', SG+'microlag/One-Shots/Vocals/', r'', 8, 0.8),
 ('Glitch Pick', SC+'akGlitchpick/', r'', 8, 0.5),
 ('Cut-up', SC+'akCutup/', r'', 8, 0.6),
 ('Blip', SC+'akBlip/', r'', 6, 0.4),
 ('Found Perc', SC+'etPerc/', r'', 8, 0.6),
 ('Mech', SC+'akMech/', r'', 6, 0.6),
]
# the groups already in the kit (from brutecat_kit.py) stay first, in the same order, so saved sounds keep pointing at the same samples
old=open(OUT+'../Source/KitData.h').read()
names=re.search(r'groupNames\(\) \{ static const juce::StringArray n \{ (.*?) \};',old).group(1)
names=re.findall(r'"([^"]*)"',names)
tables=[re.findall(r'BruteKitData::(kit\d+_\d+_raw),',line) for line in old.splitlines() if line.startswith('    { {')]
assert len(names)==len(tables), (len(names),len(tables))
gi=len(names); added=0
for name,folder,rx,cap,maxs in groups:
    cand=sorted(f for f in glob.glob(folder+'*') if f.lower().endswith(('.wav','.flac','.aif','.aiff')) and re.search(rx,os.path.basename(f)))
    if len(cand)>cap: idx=np.linspace(0,len(cand)-1,cap).round().astype(int); cand=[cand[i] for i in idx]
    if not cand: print('MISSING',name); continue
    syms=[]
    for ti,f in enumerate(cand):
        a=np.frombuffer(subprocess.run(['ffmpeg','-nostdin','-v','error','-i',f,'-ac','1','-ar',str(SR),'-f','f32le','-'],capture_output=True).stdout,np.float32).astype(float)
        if len(a)<100 or np.abs(a).max()<1e-4: print('empty',f); continue
        on=np.where(np.abs(a)>0.02*np.abs(a).max())[0][0]; a=a[max(0,on-int(0.001*SR)):]
        a=a[:int(maxs*SR)].copy(); fo=min(len(a)//4,int(0.08*SR)); a[-fo:]*=np.linspace(1,0,fo)**2
        fn=f'kit{gi:02d}_{ti}.raw'
        (np.clip(a/(np.abs(a).max()+1e-9)*0.97,-1,1)*32767).astype('<i2').tofile(OUT+fn)
        syms.append(f'kit{gi:02d}_{ti}_raw')
    if not syms: continue
    names.append(name); tables.append(syms); gi+=1; added+=1
hdr=['// generated by tools/brutecat_kit.py + brutecat_kit2.py - the REAL KIT (CC0 / public domain: VCSL, drum_sklad, uzu-drumkit,',
     '// meadowlark-factory-library, stargate-sample-pack, supercontinent - see licenses/)','#pragma once','#include "BruteKit.h"','namespace brute { namespace kitdata {']
hdr.append('inline const juce::StringArray& groupNames() { static const juce::StringArray n { '+', '.join('"%s"'%n for n in names)+' }; return n; }')
hdr.append('struct Take { const char* data; int bytes; };')
hdr.append('inline const std::vector<std::vector<Take>>& groups() { static const std::vector<std::vector<Take>> g {')
for syms in tables: hdr.append('    { '+', '.join('{ BruteKitData::%s, BruteKitData::%sSize }'%(s,s) for s in syms)+' },')
hdr.append('}; return g; }')
hdr.append('}}')
open(OUT+'../Source/KitData.h','w').write('\n'.join(hdr)+'\n')
print('added',added,'groups; total',len(names),'groups',sum(len(t) for t in tables),'takes')
