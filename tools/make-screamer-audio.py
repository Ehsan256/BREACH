"""Rebuild the credited CC0 scream sample (requires numpy and soundfile)."""
from pathlib import Path
import hashlib
import io
import json
import urllib.request
import numpy as np
import soundfile as sf

root = Path(__file__).resolve().parents[1]
metadata = root/'assets/infection/audio/screamer-source.json'
source = json.loads(metadata.read_text(encoding='utf-8'))
raw = urllib.request.urlopen(source['download'], timeout=60).read()
if hashlib.sha256(raw).hexdigest() != source['source_sha256']:
    raise ValueError('The upstream recording changed; review its contents and license first.')
x, sr = sf.read(io.BytesIO(raw))
if x.ndim > 1:
    x = x.mean(axis=1)
length = min(int(3.1*sr), int(len(x)*1.22))
main = np.interp(np.arange(length)/1.12, np.arange(len(x)), x, left=0, right=0)
low = np.interp(np.arange(length)*.56, np.arange(len(x)), x, left=0, right=0)
y = main+.22*low
for delay, gain in [(.075, .20), (.16, .12), (.29, .07)]:
    n = int(sr*delay)
    y[n:] += main[:-n]*gain
n = min(int(sr*.025), len(y)); y[:n] *= np.linspace(0, 1, n)
n = min(int(sr*.20), len(y)); y[-n:] *= np.linspace(1, 0, n)
y *= .90/max(abs(y))
out = root/'assets/sfx/infection_scream_0.wav'
sf.write(out, y, sr, subtype='PCM_16')
print('Wrote', out, 'SHA-256', hashlib.sha256(out.read_bytes()).hexdigest())
