import subprocess, numpy as np, sys, glob, os
A='/mnt/user-data/attachments/d35b16f9-e2de-5395-8176-af964aff171d/'
OUT='/home/claude/cat_suite/instruments/FxCat/Resources/'
SR=22050
rng=np.random.default_rng(7)
def load(pat, maxs=None, start=0):
    f=glob.glob(A+pat)[0]
    cmd=['ffmpeg','-v','error','-ss',str(start)]+(['-t',str(maxs)] if maxs else [])+['-i',f,'-ac','1','-ar',str(SR),'-f','f32le','-']
    a=np.frombuffer(subprocess.run(cmd,capture_output=True).stdout,np.float32).copy()
    # trim silence
    e=np.abs(a)>0.01*np.abs(a).max(); idx=np.where(e)[0]
    return a[idx[0]:idx[-1]] if len(idx) else a
def resample(x,ratio):
    n=int(len(x)/ratio); t=np.arange(n)*ratio
    return np.interp(t,np.arange(len(x)),x)
def granulate(srcs, seconds, gmin=0.025, gmax=0.12, dens=60, prange=(0.6,1.6), rev=0.3):
    n=int(seconds*SR); out=np.zeros(n+SR)
    for _ in range(int(dens*seconds)):
        s=srcs[rng.integers(len(srcs))]
        gl=int(rng.uniform(gmin,gmax)*SR); r=rng.uniform(*prange)
        need=int(gl*r)+2
        if len(s)<need: continue
        p=rng.integers(0,len(s)-need); g=resample(s[p:p+need],r)[:gl]
        if rng.random()<rev: g=g[::-1]
        g=g*np.hanning(len(g))*rng.uniform(0.3,1.0)
        o=rng.integers(0,n); out[o:o+len(g)]+=g[:len(out)-o]
    return out[:n]
def smear(x, amt=0.6, nfft=1024):
    hop=nfft//4; w=np.hanning(nfft); frames=[]
    for i in range(0,len(x)-nfft,hop): frames.append(np.fft.rfft(x[i:i+nfft]*w))
    F=np.array(frames); mag=np.abs(F); ph=np.angle(F)
    # blur magnitude over time (3 frames) and frequency, randomize phase partly
    from numpy.lib.stride_tricks import sliding_window_view
    pad=np.pad(mag,((2,2),(1,1)),mode='edge')
    blur=sliding_window_view(pad,(5,3)).mean(axis=(2,3))
    mag2=mag*(1-amt)+blur*amt
    ph2=ph+amt*rng.uniform(-np.pi,np.pi,ph.shape)
    out=np.zeros(len(x)+nfft); 
    for k,f in enumerate(mag2*np.exp(1j*ph2)): out[k*hop:k*hop+nfft]+=np.fft.irfft(f)*w
    return out[:len(x)]/1.5
def norm(x): x=x-np.mean(x); return x/(np.abs(x).max()+1e-9)*0.95
def save(name,x):
    x=norm(x); (np.clip(x,-1,1)*32767).astype('<i2').tofile(OUT+name+'.raw'); print(name, round(len(x)/SR,2),'s')

voices=[load(p) for p in ['*cat-meow*','*horse-whinny*','*pig-oink*','*pig-squeal*','*pig-grunt*','*elephant*','*bark-fart*','*man-talking*']]
save('voice', smear(granulate(voices,7,0.03,0.11,70,(0.55,1.7),0.35),0.55))
save('purr', smear(granulate([load('*purring-cat*')],5,0.06,0.2,30,(0.85,1.2),0.25),0.35))
kicks=[load('*kick-hardstyle-149795*')]+[load('*gabber*',0.42,30+i*0.339*3) for i in range(6)]
hit=np.zeros(0)
for i,k in enumerate(kicks):  # each kick at a new pitch, shortened, a little smeared
    k=resample(k,rng.uniform(0.7,1.3))[:int(0.35*SR)]; k*=np.linspace(1,0,len(k))**0.5
    hit=np.concatenate([hit,k,np.zeros(int(0.05*SR))])
save('hit', hit)
save('rhythm', smear(granulate([load('*galloping*'),load('*gabber*',20,60)],6,0.04,0.25,25,(0.5,1.5),0.4),0.4))
save('odd', smear(granulate([load('*Russian_Smoker*')],6,0.02,0.15,60,(0.5,2.0),0.5),0.65))
