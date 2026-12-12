# Builds FX-Cat's REAL bank: short, trimmed mono clips (22.05 kHz, 16-bit) from the source recordings.
import subprocess, numpy as np, glob, sys
A=sys.argv[1]; OUT=sys.argv[2]; SR=22050
def load(p,t=None,ss=0):
    f=glob.glob(A+p)[0]; c=['ffmpeg','-v','error','-ss',str(ss)]+(['-t',str(t)] if t else [])+['-i',f,'-ac','1','-ar',str(SR),'-f','f32le','-']
    a=np.frombuffer(subprocess.run(c,capture_output=True).stdout,np.float32).astype(float)
    e=np.where(np.abs(a)>0.02*np.abs(a).max())[0]; a=a[e[0]:e[-1]+1] if len(e) else a
    f=int(0.005*SR); a[:f]*=np.linspace(0,1,f); a[-f:]*=np.linspace(1,0,f)
    return a/(np.abs(a).max()+1e-9)*0.95
clips=[('cat','*cat-meow*',None,0),('purr','*purring*',4,1),('horse','*horse-whinny*',2.6,0.2),('pig','*pig-squeal*',1.6,0),
       ('oink','*pig-oink*',None,0),('grunt','*pig-grunt*',None,0),('elephant','*elephant*',None,0),('dog','*bark-fart*',None,0),
       ('voice','*man-talking*',3,1),('kick','*kick-hardstyle-149795*',None,0),('gabber','*gabber*',2.7,40),('hooves','*galloping*',3,0.5)]
for name,p,t,ss in clips:
    a=load(p,t,ss); (np.clip(a,-1,1)*32767).astype('<i2').tofile(OUT+'real_'+name+'.raw'); print(name,round(len(a)/SR,2))
