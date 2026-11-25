"""Original short score and local speech post-production. Python standard library only."""
from pathlib import Path
import array, math, random, sys, wave

rate=22050
source=Path(sys.argv[1]);target=Path(sys.argv[2]);target.mkdir(parents=True,exist_ok=True)
def write(name,samples):
    peak=max([abs(x) for x in samples] or [1]);gain=min(1,.82/max(peak,.001))
    data=array.array('h',(int(max(-1,min(1,x*gain))*32767) for x in samples))
    with wave.open(str(target/(name+'.wav')),'wb') as f:
        f.setnchannels(1);f.setsampwidth(2);f.setframerate(rate);f.writeframes(data.tobytes())
def voice(name):
    with wave.open(str(source/(name+'.wav')),'rb') as f:
        assert f.getsampwidth()==2
        ch=f.getnchannels();sr=f.getframerate();data=array.array('h',f.readframes(f.getnframes()))
        mono=[sum(data[i:i+ch])/(ch*32768) for i in range(0,len(data),ch)]
    pitch=1.04 if name=='home' else .86
    step=sr/rate*pitch;n=int(len(mono)/step);samples=[0.]*(n+int(rate*.44))
    for i in range(n):
        p=i*step;j=int(p);u=p-j;v=mono[j]*(1-u)+mono[min(j+1,len(mono)-1)]*u
        samples[i]+=v
        # Small distant reflection, not a doubled unintelligible voice.
        for delay,gain in ((.079,.18),(.177,.09),(.303,.035)):
            k=i+int(delay*rate)
            if k<len(samples):samples[k]+=v*gain
    write(name,samples)
for name in ('laugh','taunt','snowhit','intro','crunch','home'):voice(name)

def score(name,warm=False):
    duration=12.;data=[0.]*(int(rate*duration));rng=random.Random(730)
    # Authored short celesta phrase; no sampled or borrowed composition.
    notes=[62,69,65,74,72,69,67,65,62,57,60,61] if not warm else [62,66,69,74,73,69,67,66,64,69,66,62]
    for beat,note in enumerate(notes):
        freq=440*2**((note-69)/12);start=int(beat*.75*rate)
        for j in range(int(2.7*rate)):
            k=start+j
            if k>=len(data):break
            t=j/rate;env=(1-math.exp(-t*140))*math.exp(-t*2.1)
            bell=(math.sin(2*math.pi*freq*t)+.28*math.sin(2*math.pi*freq*2.76*t)+.13*math.sin(2*math.pi*freq*5.4*t))*env*.17
            data[k]+=bell
    low=0.
    for i in range(len(data)):
        t=i/rate;low=.996*low+.004*(rng.random()*2-1)
        fade=min(1,t/.3,(duration-t)/.7)
        wind=low*.30*(.6+.4*math.sin(t*.51)**2)
        drone=math.sin(t*2*math.pi*(73.42 if not warm else 146.83))*.012
        data[i]=(data[i]+wind+drone)*max(0,fade)
    write(name,data)
score('winter-score');score('home-score',True)
for name in ('laugh','taunt','snowhit','intro','crunch','home','winter-score','home-score'):
    with wave.open(str(target/(name+'.wav')),'rb') as f:
        print(f'{name}: {f.getnframes()/f.getframerate():.2f}s, {f.getframerate()}Hz PCM mono')
