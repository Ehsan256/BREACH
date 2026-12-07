"""Rebuild original, deterministic mechanical lift cues (no third-party samples)."""
import math, random, struct, wave
from pathlib import Path
root=Path(__file__).resolve().parents[1]/'assets'/'sfx'
root.mkdir(parents=True,exist_ok=True)
for name,duration in [('motor',.9),('door',.7),('chime',.8)]:
    rng=random.Random(724);sr=22050;out=[];smooth=0
    for i in range(int(sr*duration)):
        t=i/sr;u=t/duration;env=min(1,t/.04,(duration-t)/.07);noise=rng.uniform(-1,1);smooth=.93*smooth+.07*noise
        if name=='motor':v=(.22*math.sin(2*math.pi*84*t)+.09*math.sin(2*math.pi*168*t)+smooth*.6)*env
        elif name=='door':v=(smooth*.9+.11*math.sin(2*math.pi*(150*t+50*t*t)))*env*(.6+.4*math.sin(math.pi*u))+.25*noise*math.exp(-t*90)
        else:v=.28*math.sin(2*math.pi*660*t)*math.exp(-t*7)+(.22*math.sin(2*math.pi*880*(t-.16))*math.exp(-(t-.16)*8) if t>.16 else 0)
        out.append(struct.pack('<h',int(max(-.9,min(.9,v))*32767)))
    with wave.open(str(root/f'night_lift_{name}_0.wav'),'wb') as w:
        w.setnchannels(1);w.setsampwidth(2);w.setframerate(sr);w.writeframes(b''.join(out))
