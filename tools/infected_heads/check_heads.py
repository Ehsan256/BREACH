"""Check actual baked replacement anatomy and every animation frame (numpy)."""
from pathlib import Path
import json,struct
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
ASSETS=ROOT/'assets/extraction/creatures'

def read(path):
    data=path.read_bytes();assert data[:8]==b'BWMESH01'
    nv,ni,nc=struct.unpack_from('<III',data,8)
    uv=np.frombuffer(data,'<f4',nv*2,20).reshape(nv,2)
    indices=np.frombuffer(data,'<u4',ni,20+nv*8)
    at=20+nv*8+ni*4;clips={}
    packed=np.dtype([('p','<u2',3),('n','<i2',3)])
    for _ in range(nc):
        name,seconds,frames,loop=struct.unpack_from('<16sfII',data,at)
        low=np.array(struct.unpack_from('<3f',data,at+28));span=np.array(struct.unpack_from('<3f',data,at+40))
        raw=np.frombuffer(data,packed,nv*frames,at+52).reshape(frames,nv)
        clips[name.rstrip(b'\0').decode()]=low+raw['p']/65535*span
        at+=52+nv*frames*12
    assert at==len(data) and len(data)<64*1024*1024
    return uv,indices,clips

def main():
    _,_,source=read(ASSETS/'thin.bwm');original=next(iter(source.values()))[0]
    old_head=np.flatnonzero((original[:,1]>1.65)&(abs(original[:,0])<.20))
    for kind in ('harpy','knightmare','teleporter'):
        uv,indices,clips=read(ASSETS/(kind+'.bwm'));face=np.flatnonzero(uv[:,0]>1.5)
        assert len(face)>2000,kind+' replacement geometry missing'
        assert not np.isin(indices,old_head).any(),kind+' original head triangles remain'
        assert set(clips)==set(source),kind+' animation clips lost'
        # UV V >= .90 belongs to the curved, flared neck, not the skull.
        # Check cranial proportions separately from this shoulder attachment.
        skull=face[uv[face,1]<.90]
        rest=next(iter(clips.values()))[0,skull];size=np.ptp(rest,axis=0)
        assert .15<size[0]<.22 and .26<size[1]<.36 and .18<size[2]<.27,(kind,size)
        assert np.isfinite(rest).all()
        frames=0
        for name,poses in clips.items():
            assert np.isfinite(poses[:,face,:]).all(),(kind,name)
            head=poses[:,skull,:];centre=head.mean(1,keepdims=True)
            assert np.linalg.norm(head-centre,axis=2).max()<.27,(kind,name,'skull tearing')
            assert np.linalg.norm(poses[:,face,:]-centre,axis=2).max()<.48,(kind,name,'neck tearing')
            frames+=len(poses)
        print(kind,': original head removed; proportional 3D replacement;',len(clips),'clips /',frames,'finite, bounded frames; size',size.round(4).tolist())
    # Inward normals hide the tiny eyes and collapse their distance expansion.
    authored=json.loads((ROOT/'tools/infected_heads/knightmare.head.json').read_text())
    p=np.array(authored['positions']);n=np.array(authored['normals']);uv=np.array(authored['uv'])
    eyes=(uv[:,0]<1.5)&(p[:,1]>1.818)
    front=eyes&(p[:,2]<np.quantile(p[eyes,2],.25))
    assert n[front,2].mean()<-.6,'inward eye normals'
    smile=(uv[:,0]<1.5)&~eyes
    # The grin curves in depth: compare each ring with its own centre.
    for x in np.unique(np.round(p[smile,0],6)):
        ring=smile&(abs(p[:,0]-x)<1e-6)
        radial=p[ring]-p[ring].mean(0)
        radial/=np.linalg.norm(radial,axis=1)[:,None]
        assert (n[ring]*radial).sum(1).min()>.65,'inward grin normals'
    print('Knightmare: eye and grin normals face outward for culling and distance visibility')

if __name__=='__main__':main()
