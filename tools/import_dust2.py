"""Convert a locally supplied GoldSource Dust II BSP/WAD set into BREACH data.

Usage: python tools/import_dust2.py --game-dir "path/to/Counter-Strike"
Requires Pillow and numpy. Geometry is not remodelled: face vertices, UVs,
lightmaps, all four collision hulls and solid brush entities are preserved.
Format reference: ValveSoftware/halflife/utils/common/bsplib.h (BSP v30).
"""
import argparse
import hashlib
import json
import math
import pathlib
import re
import shutil
import struct

import numpy as np
from PIL import Image

SCALE = .025
ATLAS = 4096
PAD = 4


def point(p):
    return (p[0]*SCALE, (p[2]+320)*SCALE, -p[1]*SCALE)


def convert(game, output, *, source=None, map_name='de_dust2', author='Dave Johnston (DaveJ)',
            extended=False, source_url=None, sky_atlas=None):
    if source is None and game is None:
        raise ValueError('Supply a BSP source or Counter-Strike game directory.')
    source = source or game/'cstrike/maps/de_dust2.bsp'
    raw = source.read_bytes()
    assert struct.unpack_from('<i', raw)[0] == 30, 'Expected GoldSource BSP v30'
    lumps = [struct.unpack_from('<ii', raw, 4+i*8) for i in range(15)]
    def lump(i):
        off, size = lumps[i]
        assert 0 <= off <= len(raw) and 0 <= size <= len(raw)-off
        return raw[off:off+size]
    def records(i, fmt):
        return list(struct.iter_unpack('<'+fmt, lump(i)))
    entities = [dict(re.findall(r'"([^"\n]*)"\s*"([^"\n]*)"', s))
                for s in re.findall(r'\{([^}]*)\}', lump(0).decode('latin1'))]
    planes = records(1, '4fi'); vertices = records(3, '3f')
    nodes = records(5, 'ihh6hHH'); texinfo = records(6, '8fii')
    faces = records(7, 'hhiHH4Bi'); clips = records(9, 'ihh')
    leaves = records(10, 'ii6hHH4B'); edges = records(12, 'HH')
    surfedges = [r[0] for r in records(13, 'i')]; models = records(14, '9f7i')
    lighting = lump(8)
    # WAD3 palettes are local to each mip texture; embedded BSP textures win.
    wadtextures = {}; wads_used = {}
    for directory in ([game/'valve', game/'cstrike'] if game is not None else []):
        for wad in sorted(directory.glob('*.wad')):
            if wad.name.lower() not in ('halflife.wad','decals.wad','cs_dust.wad'):
                continue
            data = wad.read_bytes()
            if data[:4] != b'WAD3':
                continue
            count, off = struct.unpack_from('<ii', data, 4)
            for i in range(count):
                pos, size, _, typ, compression, _, name = struct.unpack_from('<iiiBBH16s', data, off+32*i)
                if typ == 67 and compression == 0:
                    wadtextures[name.split(b'\0')[0].decode('latin1').lower()] = (data[pos:pos+size], wad)
    def mip(data, off):
        name, w, h, *m = struct.unpack_from('<16s6I', data, off)
        name = name.split(b'\0')[0].decode('latin1')
        if not m[0]:
            blob, wad = wadtextures[name.lower()]
            wads_used[wad.name] = hashlib.sha256(wad.read_bytes()).hexdigest()
            return mip(blob, 0)
        paloff = off+m[3]+(w//8)*(h//8)+2
        pal = np.frombuffer(data[paloff:paloff+768], dtype=np.uint8).reshape(256, 3)
        pix = np.frombuffer(data[off+m[0]:off+m[0]+w*h], dtype=np.uint8).reshape(h, w)
        return name, pal[pix]
    textures = []; td = lump(2)
    for i in range(struct.unpack_from('<i', td)[0]):
        off = struct.unpack_from('<i', td, 4+i*4)[0]
        textures.append(None if off == -1 else mip(td, off))
    visible = {0}; solids = {0}
    model_entities = {}; translations = {}; translucent = {}
    for e in entities:
        if not e.get('model', '').startswith('*'):
            continue
        model = int(e['model'][1:]); cls = e['classname']
        model_entities[model] = e
        if cls in ('func_breakable', 'func_wall', 'func_illusionary'):
            visible.add(model)
        if cls in ('func_breakable', 'func_wall'):
            solids.add(model)
        if extended:
            if cls in ('func_water', 'func_door_rotating', 'func_door', 'func_button'):
                visible.add(model)
            if cls in ('func_door_rotating', 'func_door'):
                solids.add(model)
            if e.get('origin'):
                translations[model] = np.array([float(v) for v in e['origin'].split()])
            if e.get('rendermode', '0') != '0':
                amount = float(e.get('renderamt', '0')) / 255
                if amount <= 0:
                    visible.discard(model)
                elif amount < 1:
                    translucent[model] = (amount, cls == 'func_water')
    face_ids = [(m, f) for m in sorted(visible) for f in range(models[m][14], models[m][14]+models[m][15])]
    patches = []
    missing_faces=[]
    for model, fi in face_ids:
        plane, side, first, count, ti, *rest = faces[fi]
        tx = texinfo[ti]
        if textures[tx[8]] is None:
            assert extended, f'Face {fi} references missing texture {tx[8]}'
            # Four narrow bench-trim faces in the original Pool BSP reference
            # an absent miptex. Retain their geometry and report the fallback;
            # there are no source pixels to recover from a WAD (wad key empty).
            name,tex='missing',np.full((16,16,3),48,dtype=np.uint8)
            missing_faces.append(dict(face=fi,texture_slot=tx[8],fallback='neutral dark trim'))
        else:
            name, tex = textures[tx[8]]
        if name.lower() in ('sky', 'clip', 'aaatrigger', 'origin'):
            continue
        polygon = np.array([vertices[edges[abs(se)][1 if se < 0 else 0]] for se in surfedges[first:first+count]])
        uv = polygon @ np.array([tx[:3], tx[4:7]]).T + np.array([tx[3], tx[7]])
        lo = np.floor(uv.min(axis=0)).astype(int); hi = np.ceil(uv.max(axis=0)).astype(int)
        size = np.maximum(hi-lo, 1)
        # Original texture resolution, one pixel gutter on each side plus bleed padding.
        w, h = int(size[0]+2*PAD), int(size[1]+2*PAD)
        assert w <= ATLAS and h <= ATLAS
        patches.append(dict(fi=fi, model=model, polygon=polygon+translations.get(model, 0), uv=uv,
                            lo=lo, w=w, h=h, tex=tex, normal=planes[plane][:3], side=side, light=rest[-1]))
    # Deterministic shelf packing. Material slots are atlas pages, not a replacement
    # for other maps' global materials. Do not stretch or rescale source textures.
    pages=[]
    for patch in sorted(patches, key=lambda p: (-p['h'], -p['w'], p['fi'])):
        target=None
        for pi, page in enumerate(pages):
            for shelf in page['shelves']:
                if patch['h']<=shelf[2] and shelf[0]+patch['w']<=ATLAS:
                    target=(pi, shelf);break
            if target: break
            used=sum(s[2] for s in page['shelves'])
            if used+patch['h']<=ATLAS:
                shelf=[0,used,patch['h']];page['shelves'].append(shelf);target=(pi,shelf);break
        if target is None:
            shelf=[0,0,patch['h']];pages.append(dict(shelves=[shelf], pixels=np.zeros((ATLAS,ATLAS,3),np.uint8)))
            target=(len(pages)-1,shelf)
        pi,shelf=target;patch.update(page=pi,x=shelf[0],y=shelf[1]);shelf[0]+=patch['w']
    assert len(pages)<=7, 'Too many atlas pages for native material slots'
    output.mkdir(parents=True, exist_ok=True)
    batches=[([],[]) for p in pages]
    overlays={}
    geometry_check=[]
    for p in patches:
        u=np.arange(p['w'])+p['lo'][0]-PAD+.5
        v=np.arange(p['h'])+p['lo'][1]-PAD+.5
        tex=p['tex']; rgb=tex[np.floor(v).astype(int)[:,None]%tex.shape[0],np.floor(u).astype(int)[None,:]%tex.shape[1]].astype(float)
        if p['light'] >= 0:
            lmlo=np.floor(p['uv'].min(axis=0)/16).astype(int)
            lmhi=np.ceil(p['uv'].max(axis=0)/16).astype(int)
            lw,lh=(lmhi-lmlo+1).tolist()
            off=p['light']; lm=np.frombuffer(lighting[off:off+lw*lh*3],np.uint8).reshape(lh,lw,3).astype(float)
            lu=np.clip(u/16-lmlo[0],0,lw-1);lv=np.clip(v/16-lmlo[1],0,lh-1)
            x=np.floor(lu).astype(int);y=np.floor(lv).astype(int)
            fx=(lu-x)[None,:,None];fy=(lv-y)[:,None,None]
            a=lm[y[:,None],x[None,:]]*(1-fx)+lm[y[:,None],np.minimum(x+1,lw-1)[None,:]]*fx
            b=lm[np.minimum(y+1,lh-1)[:,None],x[None,:]]*(1-fx)+lm[np.minimum(y+1,lh-1)[:,None],np.minimum(x+1,lw-1)[None,:]]*fx
            # GoldSource overbright lightmap range; gamma applies to illumination,
            # preserving the original palette rather than engine PBR tinting.
            rgb *= np.minimum(1.0, ((a*(1-fy)+b*fy)/128.0)**.65)
        page=pages[p['page']]['pixels'];page[p['y']:p['y']+p['h'],p['x']:p['x']+p['w']]=np.clip(rgb,0,255).astype(np.uint8)
        if p['model'] in translucent:
            # Keep each source face as a separate transparent draw group so
            # both pool water and shower glass can be sorted from either side.
            key=(p['model'],p['page'],p['fi'])
            verts,indices=overlays.setdefault(key,([],[]))
        else:
            verts,indices=batches[p['page']]
        base=len(verts)
        n=np.array(p['normal'])*(-1 if p['side'] else 1);normal=(n[0],n[2],-n[1])
        for pos,uv in zip(p['polygon'],p['uv']):
            atlasuv=((uv[0]-p['lo'][0]+PAD+p['x'])/ATLAS,(uv[1]-p['lo'][1]+PAD+p['y'])/ATLAS)
            verts.append((*point(pos),*normal,*atlasuv,1.,1.,1.))
            if extended:
                geometry_check.append((p['fi'],*pos.tolist(),*np.array(point(pos),dtype='<f4').tolist()))
        for j in range(1,len(p['polygon'])-1):
            a=np.array(verts[base][:3]);b=np.array(verts[base+j][:3]);c=np.array(verts[base+j+1][:3])
            indices.extend((base,base+j,base+j+1) if np.dot(np.cross(b-a,c-a),normal)>0 else (base,base+j+1,base+j))
    for pi,p in enumerate(pages):
        Image.fromarray(p['pixels']).save(output/f'atlas{pi}.png',optimize=True)
    sky_hashes={}
    sky_name=entities[0].get('skyname','desert') if extended else 'des'
    if sky_atlas is not None:
        with Image.open(sky_atlas) as supplied_sky:
            if supplied_sky.size != (6*260,260) or supplied_sky.format != 'PNG':
                raise ValueError('Sky atlas must be a 1560 x 260 PNG in the existing six-face layout.')
            supplied_sky.verify()
        shutil.copyfile(sky_atlas, output/'sky.png')
        sky_hashes[sky_atlas.name]=hashlib.sha256(sky_atlas.read_bytes()).hexdigest()
    else:
        if game is None:
            raise ValueError('Original sky requires a Counter-Strike folder; otherwise supply a sky atlas.')
        sky=Image.new('RGB',(6*260,260))
        for i,suffix in enumerate(('rt','lf','bk','ft','up','dn')):
            candidates=[game/f'{mod}/gfx/env/{sky_name}{suffix}.tga' for mod in ('cstrike','valve')]
            path=next((p for p in candidates if p.is_file()),candidates[0])
            face=np.array(Image.open(path).convert('RGB'))
            assert face.shape==(256,256,3)
            sky.paste(Image.fromarray(np.pad(face,((2,2),(2,2),(0,0)),mode='edge')),(i*260,0))
            sky_hashes[path.name]=hashlib.sha256(path.read_bytes()).hexdigest()
        sky.save(output/'sky.png',optimize=True)
    # Unified nodes: hull zero's leaf references become negative contents;
    # hulls 1/2/3 retain their compiled Minkowski-expanded planes.
    unified=[(n[0],*(c if c>=0 else leaves[-c-1][0] for c in n[1:3])) for n in nodes]
    unified += [(n[0],*(c+len(nodes) if c>=0 else c for c in n[1:3])) for n in clips]
    output_planes=list(planes)
    model_roots=[]
    for m in sorted(solids):
        roots=models[m][9:13]
        roots=(roots[0],*(r+len(nodes) if r>=0 else r for r in roots[1:]))
        if m in translations and np.any(translations[m]):
            # GoldSource rotating brush vertices and hulls are local to origin.
            # Clone reachable nodes/planes with the same translation as the mesh.
            node_map={};plane_map={};offset=translations[m]
            def clone(root):
                if root < 0:return root
                if root in node_map:return node_map[root]
                plane,c0,c1=unified[root]
                if plane not in plane_map:
                    x,y,z,d,typ=planes[plane]
                    plane_map[plane]=len(output_planes)
                    output_planes.append((x,y,z,d+float(np.dot((x,y,z),offset)),typ))
                new=len(unified);node_map[root]=new;unified.append(None)
                unified[new]=(plane_map[plane],clone(c0),clone(c1))
                return new
            roots=tuple(clone(r) for r in roots)
        model_roots.append(roots)
    with (output/'world.bin').open('wb') as f:
        def write(fmt,*values): f.write(struct.pack('<'+fmt,*values))
        f.write(b'D2WORLD1');write('I',len(output_planes))
        for x,y,z,d,_ in output_planes:write('4f',x,z,-y,d*SCALE+z*8)
        write('I',len(unified))
        for n in unified:write('3i',*n)
        write('I',len(solids))
        for roots in model_roots:write('4i',*roots)
        write('I',len(batches))
        for verts,indices in batches:
            write('II',len(verts),len(indices))
            f.write(np.array(verts,dtype='<f4').tobytes());f.write(np.array(indices,dtype='<u4').tobytes())
    if extended:
        with (output/'surfaces.bin').open('wb') as f:
            f.write(b'BSPFX001');f.write(struct.pack('<I',len(overlays)))
            for (model,page,face),(verts,indices) in overlays.items():
                alpha,water=translucent[model]
                f.write(struct.pack('<IfIII',page,alpha,int(water),len(verts),len(indices)))
                f.write(np.array(verts,dtype='<f4').tobytes());f.write(np.array(indices,dtype='<u4').tobytes())
    all_batches=batches+list(overlays.values())
    metadata={'source':f'Counter-Strike 1.6 / classic {map_name}', 'map_author':author,
              'textures_credit':'Embedded original map textures; original Half-Life sky' if extended else 'MacMan; original Counter-Strike/Half-Life assets',
              'bsp_sha256':hashlib.sha256(raw).hexdigest(),'wad_sha256':wads_used,'sky_sha256':sky_hashes,
              'scale_m_per_unit':SCALE,'transform':'(x, y, z) -> (x*0.025, (z+320)*0.025, -y*0.025)',
              'source_faces':len(faces),'rendered_faces':len(patches),'atlas_pages':len(pages),
              'vertices':sum(len(v) for v,i in all_batches),'triangles':sum(len(i)//3 for v,i in all_batches),
              'solid_models':len(solids),'collision_nodes':len(unified),
              'spawns':{cls:[point([float(v) for v in e['origin'].split()]) for e in entities if e['classname']==cls]
                        for cls in ('info_player_start','info_player_deathmatch')}}
    if extended:
        metadata.update(source_url=source_url,sky_name=sky_name,transparent_faces=len(overlays),
                        missing_texture_faces=missing_faces,
                        original_brush_entities=model_entities,
                        brush_bounds={m:[point(models[m][:3]),point(models[m][3:6])] for m in model_entities},
                        presentation='Source geometry, palette, UVs, lightmaps and initial brush poses; BREACH gameplay rules.',
                        asset_distribution='Local import only; source redistribution terms require clarification.')
        # A compact independently checkable source-to-output record; no invented vertices.
        (output/'vertex-audit.json').write_text(json.dumps(geometry_check,separators=(',',':'))+'\n')
    if sky_atlas is not None:
        metadata['textures_credit']='Embedded original map textures; existing BREACH Dust II sky atlas fallback'
        metadata['sky_mode']='compatible_atlas_fallback'
        metadata['sky_atlas_sha256']=hashlib.sha256(sky_atlas.read_bytes()).hexdigest()
        metadata['sky_note']='The background uses the supplied compatible atlas, not the original map sky. Geometry, collision, UVs and embedded textures are unchanged.'
    (output/'provenance.json').write_text(json.dumps(metadata,indent=2)+'\n')
    print(json.dumps({k:v for k,v in metadata.items() if k!='spawns'},indent=2))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir',required=True,type=pathlib.Path)
    parser.add_argument('--output',type=pathlib.Path,default=pathlib.Path(__file__).resolve().parents[1]/'assets/maps/dust2')
    args=parser.parse_args();convert(args.game_dir,args.output)
