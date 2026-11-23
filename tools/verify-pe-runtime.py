"""Verify stripping PE debug symbols preserved mapped runtime sections and ABI flags."""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def read(path):
    data=path.read_bytes()
    if data[:2]!=b'MZ':raise ValueError('Expected a Windows PE image')
    pe=struct.unpack_from('<I',data,0x3c)[0]
    if data[pe:pe+4]!=b'PE\0\0':raise ValueError('Invalid PE signature')
    machine,count,_,symbols,num_symbols,optional_size,flags=struct.unpack_from('<HHIIIHH',data,pe+4)
    optional=pe+24
    if struct.unpack_from('<H',data,optional)[0]!=0x20b:raise ValueError('Expected PE32+ x64')
    string_table=symbols+num_symbols*18
    sections={}
    for index in range(count):
        at=optional+optional_size+index*40
        name=data[at:at+8].split(b'\0',1)[0].decode('ascii')
        if name.startswith('/'):
            offset=string_table+int(name[1:]);end=data.index(0,offset)
            name=data[offset:end].decode('ascii')
        size,va,raw_size,raw_at=struct.unpack_from('<IIII',data,at+8)
        characteristics=struct.unpack_from('<I',data,at+36)[0]
        if name.startswith('.debug') or not characteristics&0xe0000000:continue
        if raw_at+raw_size>len(data):raise ValueError('Truncated PE section')
        payload=data[raw_at:raw_at+min(raw_size,size)]
        # BSS has virtual zero bytes without a file payload.
        payload+=bytes(max(0,size-len(payload)))
        sections[name]={'virtual_address':va,'virtual_bytes':size,'flags':characteristics,
            'sha256':hashlib.sha256(payload).hexdigest()}
    # IMAGE_FILE_DEBUG_STRIPPED (0x0200) is the expected strip operation;
    # every execution/ABI flag and mapped byte must otherwise remain identical.
    header={'machine':machine,'flags':flags&~0x0200,'entrypoint':struct.unpack_from('<I',data,optional+16)[0],
        'image_base':struct.unpack_from('<Q',data,optional+24)[0],
        'dll_characteristics':struct.unpack_from('<H',data,optional+70)[0]}
    return {'file':str(path),'sha256':hashlib.sha256(data).hexdigest(),'debug_stripped':bool(flags&0x0200),'header':header,'sections':sections}


if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('original',type=Path);parser.add_argument('copy',type=Path);parser.add_argument('--out',type=Path,required=True)
    args=parser.parse_args();original=read(args.original);copy=read(args.copy)
    equal=original['header']==copy['header'] and original['sections']==copy['sections']
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps({'runtime_equal':equal,'original':original,'copy':copy},indent=2)+'\n',encoding='utf-8')
    print(f'Runtime PE sections/header match: {equal}; {len(original["sections"])} mapped sections')
    raise SystemExit(0 if equal else 1)
