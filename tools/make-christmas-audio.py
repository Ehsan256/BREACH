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
    pitch=1.04 if name in ('home','arrival','kingdom','cookie-win') else .86
    step=sr/rate*pitch;n=int(len(mono)/step);samples=[0.]*(n+int(rate*.44))
    for i in range(n):
        p=i*step;j=int(p);u=p-j;v=mono[j]*(1-u)+mono[min(j+1,len(mono)-1)]*u
        samples[i]+=v
        # Small distant reflection, not a doubled unintelligible voice.
        for delay,gain in ((.079,.18),(.177,.09),(.303,.035)):
            k=i+int(delay*rate)
            if k<len(samples):samples[k]+=v*gain
    write(name,samples)
voices=('laugh','taunt','snowhit','intro','crunch','home','arrival','siege','kingdom','cookie-win','santa-win','kingdom-taunt')
for name in voices:voice(name)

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
# Distinct, original golden-world harmony: soft chimes over a darker pulse.
def golden_score(name,urgent=False):
    duration=12.;data=[0.]*(int(rate*duration));pulse=.36 if urgent else .75
    notes=[74,81,78,85,83,78,76,73]
    for beat in range(int(11/pulse)):
        note=notes[beat%len(notes)];freq=440*2**((note-69)/12);start=int(beat*pulse*rate)
        for j in range(int(1.9*rate)):
            k=start+j
            if k>=len(data):break
            t=j/rate;env=(1-math.exp(-t*100))*math.exp(-t*3.1)
            data[k]+=(math.sin(2*math.pi*freq*t)+.22*math.sin(2*math.pi*freq*3.9*t))*env*.14
    for i in range(len(data)):
        t=i/rate;fade=max(0,min(1,t/.25,(duration-t)/.65))
        data[i]=(data[i]+math.sin(t*2*math.pi*92.50)*.025*(.5+.5*math.sin(t*2*math.pi/pulse)**8))*fade
    write(name,data)
golden_score('kingdom-score');golden_score('kingdom-urgent',True)

def effect(name):
    duration=1.6;data=[];rng=random.Random(4231);low=0
    for i in range(int(duration*rate)):
        t=i/rate;noise=rng.uniform(-1,1);low=.87*low+.13*noise
        if name=='portal':
            v=(math.sin(2*math.pi*(310*t+360*t*t))*.14+math.sin(2*math.pi*1234*t)*.08+low*.12)*math.sin(math.pi*t/duration)**2
        elif name=='honey-splash':
            v=(low*.8+math.sin(2*math.pi*(190*t-40*t*t))*.2)*math.exp(-t*3.2)*(1-math.exp(-t*130))
        elif name=='wood-crack':
            v=(noise*.38+low*.5)*math.exp(-t*8)*(1+.5*math.sin(t*149))
            if .19<t<.24:v+=noise*.20
        else:
            v=(low*.65+math.sin(2*math.pi*68*t)*.32)*math.exp(-t*14)*(1-math.exp(-t*180))
        data.append(v)
    write(name,data)
for name in ('portal','honey-splash','wood-crack','santa-step'):effect(name)
for name in voices+('winter-score','home-score','kingdom-score','kingdom-urgent','portal','honey-splash','wood-crack','santa-step'):
    with wave.open(str(target/(name+'.wav')),'rb') as f:
        print(f'{name}: {f.getnframes()/f.getframerate():.2f}s, {f.getframerate()}Hz PCM mono')
