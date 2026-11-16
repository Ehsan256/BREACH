"""Render actual exported triangles as shared-scale black silhouette/LOD sheets."""
import argparse
import hashlib
import json
import itertools
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw


def read_obj(path):
    vertices=[];faces=[]
    for line in path.read_text(encoding='utf-8').splitlines():
        if line.startswith('v '):vertices.append(tuple(map(float,line.split()[1:4])))
        elif line.startswith('f '):
            face=[int(item.split('/')[0])-1 for item in line.split()[1:]]
            if len(face)!=3:raise ValueError('Expected native triangulated export')
            faces.append(face)
    vertices=np.asarray(vertices,dtype=np.float64);faces=np.asarray(faces,dtype=np.int32)
    if not len(vertices) or not len(faces) or not np.isfinite(vertices).all() or faces.min()<0 or faces.max()>=len(vertices):raise ValueError('Invalid geometry: '+str(path))
    return vertices,faces


def silhouette(vertices,faces,view,scale=320):
    # All weapons and LODs use identical axes, pixel scale and framing.
    if view=='side':x=-vertices[:,2];y=vertices[:,1]
    elif view=='top':x=-vertices[:,2];y=vertices[:,0]
    elif view in ('front','rear'):
        x=vertices[:,0]*(1 if view=='rear' else -1);y=vertices[:,1]
    else:
        yaw,pitch=np.deg2rad([20,17])
        x=-vertices[:,2]*np.cos(yaw)+vertices[:,0]*np.sin(yaw)
        y=vertices[:,1]*np.cos(pitch)-(vertices[:,2]*np.sin(yaw)+vertices[:,0]*np.cos(yaw))*np.sin(pitch)
    top=.40 if scale<=400 else .18
    height=max(300,int((top+.30)*scale*1.125)+20)
    if view in ('front','rear'):
        points=np.column_stack((x*scale*1.875+380,(top-y)*scale*1.125+10)).round().astype(np.int32)
    else:points=np.column_stack(((x+.10)*scale+25,(top-y)*scale+10)).round().astype(np.int32)
    result=Image.new('1',(760,height),0);draw=ImageDraw.Draw(result)
    for face in faces:draw.polygon([tuple(points[i]) for i in face],fill=1)
    return result


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('raw',type=Path);p.add_argument('out',type=Path)
    p.add_argument('--first',type=int,default=1);p.add_argument('--count',type=int,default=5)
    p.add_argument('--pixels-per-metre',type=int,default=320);a=p.parse_args()
    if not 200<=a.pixels_per_metre<=1200:raise ValueError('Use a shared review scale between 200 and 1200 pixels per metre')
    if a.first<1 or a.count<1 or a.first+a.count>51:raise ValueError('Select an authored production batch')
    a.out.mkdir(parents=True,exist_ok=True);stats=[];near_side_masks={}
    catalog=json.loads((Path(__file__).resolve().parents[1]/'docs/weapons/arsenal-catalog.json').read_text(encoding='utf-8'))
    briefs={entry['spec_number']:entry for entry in catalog['weapons']}
    batch=(a.first-1)//5+1
    top=.40 if a.pixels_per_metre<=400 else .18
    row_height=max(300,int((top+.30)*a.pixels_per_metre*1.125)+20)+30
    for view in ['side','top','front','rear','threequarter']:
        sheet=Image.new('RGB',(760*3,row_height*a.count),'white');draw=ImageDraw.Draw(sheet)
        for number in range(a.first,a.first+a.count):
            masks=[]
            for lod in range(3):
                code=briefs[number]['code'];path=a.raw/f"{code.lower().replace('-','_')}_lod{lod}.obj";vertices,faces=read_obj(path);mask=silhouette(vertices,faces,view,a.pixels_per_metre);masks.append(np.asarray(mask,dtype=bool))
                image=Image.new('RGB',mask.size,'white');image.paste((0,0,0),mask=mask)
                sheet.paste(image,(lod*760,(number-a.first)*row_height+25));draw.text((lod*760+15,(number-a.first)*row_height+6),f"{briefs[number]['display_name']} | LOD{lod} | {len(faces):,} triangles",fill='black')
                if view=='side':stats.append(dict(spec_number=number,lod=lod,triangles=len(faces),source_sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
            if view=='side':
                near_side_masks[number]=masks[0]
                iou=[float(np.logical_and(masks[0],mask).sum()/np.logical_or(masks[0],mask).sum()) for mask in masks[1:]]
                for lod,value in enumerate(iou,1):stats[(number-a.first)*3+lod]['side_silhouette_iou_with_lod0']=value
        sheet.save(a.out/f'batch{batch:02}-{view}-silhouettes.png')
    comparisons=[]
    for first,second in itertools.combinations(near_side_masks,2):
        x,y=near_side_masks[first],near_side_masks[second]
        comparisons.append(dict(first=first,second=second,side_silhouette_iou=float(np.logical_and(x,y).sum()/np.logical_or(x,y).sum())))
    (a.out/'geometry-review.json').write_text(json.dumps(dict(projection='Orthographic, identical metre scale; no automatic per-weapon stretching',pixels_per_metre=a.pixels_per_metre,models=stats,pairwise_near_silhouettes=comparisons),indent=2)+'\n',encoding='utf-8')
    print(f'Rendered {3*a.count} native model/LOD silhouettes in five views; source hashes and side IoU recorded.')


if __name__=='__main__':main()
