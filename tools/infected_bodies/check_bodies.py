"""Audit the committed runtime meshes, not just the Blender source (numpy)."""
from pathlib import Path
import hashlib
import json
import struct
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / 'assets/extraction/creatures'
KINDS = ('harpy', 'knightmare', 'teleporter')
CLIPS = {'idle','walk','run','attack','heavy','charge','spit','scream','slam','lunge','death'}

def read(path):
    data = path.read_bytes()
    assert data[:8] == b'BWMESH01', path
    nv, ni, nc = struct.unpack_from('<III', data, 8)
    assert 5000 < nv <= 16384 and 20000 < ni <= 98304 and ni % 3 == 0
    uv = np.frombuffer(data, '<f4', nv*2, 20).reshape(nv, 2)
    indices = np.frombuffer(data, '<u4', ni, 20+nv*8).reshape(-1, 3)
    assert indices.max() < nv and np.isfinite(uv).all()
    at = 20+nv*8+ni*4
    clips = {}
    packed = np.dtype([('p','<u2',3), ('n','<i2',3)])
    for _ in range(nc):
        name, seconds, frames, loop = struct.unpack_from('<16sfII', data, at)
        low = np.array(struct.unpack_from('<3f', data, at+28))
        span = np.array(struct.unpack_from('<3f', data, at+40))
        raw = np.frombuffer(data, packed, nv*frames, at+52).reshape(frames, nv)
        p = low+raw['p']/65535*span
        n = raw['n']/32767.
        assert seconds > 0 and frames >= 2 and np.isfinite(p).all()
        assert np.abs(np.linalg.norm(n, axis=2)-1).max() < .002
        assert p[:,:,1].min() >= -.001, (path, name, 'below floor')
        if loop:
            assert np.max(np.linalg.norm(p[0]-p[-1], axis=1)) < .0002, (path,name,'loop seam')
        clips[name.rstrip(b'\0').decode()] = (p, seconds, bool(loop))
        at += 52+nv*frames*12
    assert at == len(data) and len(data) < 64*1024*1024 and set(clips) == CLIPS | ({'vault'} if path.stem=='knightmare' else set())
    return data, uv, indices, clips

def main():
    total = 0
    for kind in KINDS:
        data, uv, indices, clips = read(ASSETS/(kind+'.bwm'))
        meta = json.loads((ASSETS/(kind+'.json')).read_text())
        assert meta['sha256'] == hashlib.sha256(data).hexdigest()
        body = uv[:,0] < 1.5
        head = (uv[:,0] > 1.5) & (uv[:,0] < 3.5)
        glow = uv[:,0] > 3.5
        tags = np.where(glow, 2, np.where(head, 1, 0))
        assert np.all(tags[indices] == tags[indices[:,0,None]]), 'triangle crosses materials'
        assert body.sum() > 3500 and head.sum() > 1500
        assert (glow.sum() > 0) == (kind == 'knightmare')
        rest = clips['idle'][0][0]
        size = np.ptp(rest[head], axis=0)
        assert .15 < size[0] < .23 and .19 < size[1] < .25 and .18 < size[2] < .27, (kind,size)
        seam = np.flatnonzero(head & (rest[:,1] < rest[head,1].min()+.025))[::8]
        nearby = np.flatnonzero(body & (np.linalg.norm(rest-rest[seam].mean(0),axis=1)<.20))
        assert len(nearby) > 20
        worst = 0
        for name, (p,seconds,loop) in clips.items():
            # Every frame's lower jaw against its actual moving body/neck.
            for frame in p:
                distances = np.linalg.norm(frame[seam,None,:]-frame[None,nearby,:],axis=2).min(1)
                worst = max(worst,float(distances.max()))
            centre = p[:,head,:].mean(1,keepdims=True)
            assert np.linalg.norm(p[:,head,:]-centre,axis=2).max() < .23, (kind,name,'skull tearing')
            total += len(p)
        assert worst < .05, (kind,'neck separation',worst)
        for name in ('walk','run'):
            p = clips[name][0]
            assert (p[:,:,1].min(1) < .12).all()
            assert p[:,:,1].max() < 2.5 and np.abs(p[:,:,0]).max() < 1.5
            assert np.linalg.norm(p[0]-p[len(p)//2],axis=1).max() > .1
        death,_,loop = clips['death']
        assert not loop and death[-1,:,1].max() < .85
        assert np.linalg.norm(death[-1]-death[-2],axis=1).max() < .02
        texture = ASSETS/meta['body_texture']
        assert texture.read_bytes()[:8] == b'\x89PNG\r\n\x1a\n'
        print(f'{kind}: {len(uv):,} vertices, {len(indices):,} triangles; {sum(len(c[0]) for c in clips.values())} frames; '
              f'head {size.round(3).tolist()} m; maximum jaw/neck distance {worst:.4f} m; PASS')
    authored=json.loads((ROOT/'tools/infected_heads/knightmare.head.json').read_text())
    p=np.array(authored['positions']);n=np.array(authored['normals']);uv=np.array(authored['uv'])
    eyes=(uv[:,0]<1.5)&(p[:,1]>1.818)
    front=eyes&(p[:,2]<np.quantile(p[eyes,2],.25))
    assert n[front,2].mean()<-.6, 'inward eye normals'
    print(f'PASS: {total} decoded animation frames, material separation and outward eye normals')

if __name__ == '__main__':
    main()
