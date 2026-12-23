"""Extract the 50 authored briefs and reserve append-only IDs; does not register guns."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/'tools/data/WEAPON_ARSENAL_SPEC.md'
OUTPUT=ROOT/'tools/data/arsenal-catalog.json'
LEGACY_COUNT=27
HEAD=re.compile(r'^### (\d{2}) --- ([A-Z]+-\d{2}) "([^"]+)"\s*$',re.M)
LABEL=re.compile(r'\*\*(Role / silhouette|3D shape brief|Surface details|Materials|Customization zones):\*\*')
FIELDS={'Role / silhouette':'silhouette','3D shape brief':'shape_brief','Surface details':'surface_details',
        'Materials':'materials','Customization zones':'customization_zones'}
SOCKETS={'optic':'Socket_Optic','muzzle':'Socket_Muzzle','underbarrel':'Socket_Underbarrel',
         'side':'Socket_Side','stock':'Socket_Stock','magazine':'Socket_Magazine'}


def catalog():
    raw=SOURCE.read_bytes();text=raw.decode('utf-8-sig')
    matches=list(HEAD.finditer(text))
    if len(matches)!=50 or [int(m[1]) for m in matches]!=list(range(1,51)):
        raise ValueError('The source must contain exactly the ordered 50 weapon briefs')
    roster=(ROOT/'src/game.h').read_text(encoding='utf-8-sig')
    names=re.search(r'WEAPON_SHORT\[(?:WEAPON_COUNT)?\]\s*=\s*\{([^}]+)\}',roster)
    if not names:raise ValueError('Cannot find the legacy name/ID table')
    legacy=re.findall(r'"([^"]+)"',names[1])[:LEGACY_COUNT]
    if len(legacy)!=LEGACY_COUNT or legacy[-1]!='MARSHAL':raise ValueError('Review the append-only ID boundary before regenerating')
    entries=[]
    registry=(ROOT/'src/weapon_roster.h').read_text(encoding='utf-8-sig')
    registered=LEGACY_COUNT+int(re.search(r'ARSENAL_WEAPON_COUNT\s*=\s*(\d+)',registry)[1])
    for index,match in enumerate(matches):
        number,code,name=int(match[1]),match[2],match[3]
        categories=list(re.finditer(r'^## (.+)$',text[:match.start()],re.M))
        category=categories[-1][1]
        body=text[match.end():matches[index+1].start() if index+1<len(matches) else len(text)]
        boundary=re.search(r'^#{1,2} ',body,re.M)
        if boundary:body=body[:boundary.start()]
        labels=list(LABEL.finditer(body));sections={}
        for i,label in enumerate(labels):
            value=body[label.end():labels[i+1].start() if i+1<len(labels) else len(body)]
            sections[FIELDS[label[1]]]=' '.join(value.replace('\\','').split()).strip()
        if set(sections)!=set(FIELDS.values()) or not all(sections.values()):raise ValueError('Incomplete brief: '+code)
        zones=sections['customization_zones'].casefold()
        slug=re.sub(r'[^a-z0-9]+','_',code.lower()+'_'+name.lower()).strip('_')
        entries.append(dict(spec_number=number,code=code,name=name,display_name=code+' '+name,
            category=category,planned_weapon_id=LEGACY_COUNT+index,batch=index//5+1,
            symbol='W_ARSENAL_'+code.replace('-','_'),asset_slug=slug,
            legacy_name_collision=name.casefold() in {n.casefold() for n in legacy},
            status='planned_not_registered',brief=sections,
            required_sockets=[socket for word,socket in SOCKETS.items() if word in zones],
            required_lods=['LOD0','LOD1','LOD2'],authored_models=[],authored_socket_transforms={}))
        metadata_path=ROOT/'assets/weapons/models'/(code.lower().replace('-','_')+'.json')
        if metadata_path.is_file():
            metadata=json.loads(metadata_path.read_text(encoding='utf-8'))
            if metadata['spec_number']!=number or metadata['weapon_id']!=LEGACY_COUNT+index:raise ValueError('Model identity mismatch: '+code)
            entry=entries[-1]
            entry['status']='implemented_pending_acceptance' if LEGACY_COUNT+index<registered else 'authored_not_registered'
            entry['model_metadata']=dict(path=metadata_path.relative_to(ROOT).as_posix(),sha256=hashlib.sha256(metadata_path.read_bytes()).hexdigest())
            for lod in metadata['lods']:
                path=metadata_path.parent/lod['file']
                if hashlib.sha256(path.read_bytes()).hexdigest()!=lod['sha256']:raise ValueError('Model checksum mismatch: '+str(path))
                entry['authored_models'].append(dict(path=path.relative_to(ROOT).as_posix(),sha256=lod['sha256'],triangles=lod['triangles']))
            entry['authored_socket_transforms']={k:dict(position=v,axes='authoring') for k,v in metadata['anchors'].items() if k.startswith('Socket_')}
    if len({e['code'] for e in entries})!=50 or len({e['asset_slug'] for e in entries})!=50:raise ValueError('Duplicate stable asset identity')
    return dict(schema_version=1,source=dict(path='tools/data/WEAPON_ARSENAL_SPEC.md',sha256=hashlib.sha256(raw).hexdigest()),
        scope='Production catalog only: no gameplay weapon/model is registered by this file.',
        legacy_weapon_count=LEGACY_COUNT,target_weapon_count=77,registered_weapon_count=registered,
        legacy_ids=[dict(id=i,name=name) for i,name in enumerate(legacy)],
        units='metres',authoring_axes=dict(muzzle='+X',up='+Z',character_facing_side='+Y'),
        engine_axes=dict(muzzle='-Z',up='+Y'),
        authoring_to_engine_rotation_rows=[[0,-1,0],[0,0,1],[-1,0,0]],
        rotation_note='Right-handed rotation: engine = (-authorY, authorZ, -authorX); determinant +1 preserves winding.',
        shared_material_names=list(dict.fromkeys(re.findall(r'`(M_[A-Za-z0-9_]+)`',text))),
        batches=[dict(batch=i+1,first_weapon_id=LEGACY_COUNT+i*5,last_weapon_id=LEGACY_COUNT+i*5+4) for i in range(10)],
        weapons=entries)


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--check',action='store_true')
    args=parser.parse_args();data=catalog();expected=json.dumps(data,indent=2,ensure_ascii=False)+'\n'
    if args.check:
        if not OUTPUT.is_file() or OUTPUT.read_text(encoding='utf-8')!=expected:raise SystemExit('Arsenal catalog is stale; run tools/prepare-arsenal-catalog.py')
    else:
        OUTPUT.parent.mkdir(parents=True,exist_ok=True);OUTPUT.write_text(expected,encoding='utf-8')
    collisions=', '.join(e['code']+' '+e['name'] for e in data['weapons'] if e['legacy_name_collision'])
    print(f'Validated 50 briefs / 10 batches / planned IDs 27..76; name qualifiers: {collisions}')
    print(f"Gameplay additions in native registry: {data['registered_weapon_count']-LEGACY_COUNT}; catalog itself registers none")


if __name__=='__main__':main()
