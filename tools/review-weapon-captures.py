"""Validate native weapon capture evidence, convert BMPs and assemble pose sheets."""
import argparse
import hashlib
import json
import re
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('out', type=Path)
    parser.add_argument('--kind', choices=('all','first-person','world','preview'), default='all',
                        help='Review one view family from a combined native manifest.')
    args = parser.parse_args()
    captures = json.loads(args.manifest.read_text(encoding='utf-8-sig'))
    def unpack(records):
        if isinstance(records,dict):
            if 'Name' in records:return [records]
            if 'value' in records and isinstance(records['value'],list) and records.get('Count')==len(records['value']):
                return unpack(records['value'])
            raise ValueError('Invalid native capture record')
        if not isinstance(records,list):raise ValueError('Invalid native capture list')
        return [entry for record in records for entry in unpack(record)]
    captures=unpack(captures)
    if args.kind!='all':
        def kind(entry):
            name=entry['Name']
            return 'preview' if '-preview-' in name else 'world' if '-world-' in name else 'first-person'
        captures=[entry for entry in captures if kind(entry)==args.kind]
    if not captures: raise ValueError('Empty native capture manifest')
    if len({entry['EngineSHA256'] for entry in captures}) != 1:
        raise ValueError('Mixed native binaries in one capture set; recapture or use a separate label')
    if len({json.dumps(entry.get('Assets'), sort_keys=True) for entry in captures}) != 1:
        raise ValueError('Mixed graphics asset snapshots in one capture set; recapture from one runtime')
    args.out.mkdir(parents=True, exist_ok=True)
    records, groups = [], {}
    for entry in captures:
        name, weapon = entry['Name'], entry['Weapon']
        if not re.fullmatch(r'[a-zA-Z0-9_-]+', name): raise ValueError('Invalid capture name')
        source, log = Path(entry['Screenshot']), Path(entry['Log'])
        log_text = log.read_text(encoding='utf-8', errors='replace')
        if entry['ExitCode'] != 0 or ('Screenshot saved: '+source.name) not in log_text:
            raise ValueError('Native screenshot proof missing: '+name)
        if '-preview-' in name:
            if f'[arsenal-preview] rendered={weapon} variant=' not in log_text or 'checks=pass' not in log_text:
                raise ValueError('Requested native preview proof missing: '+name)
        elif '-world-' in name:
            if f'[arsenal-world] weapon={weapon} actors=3 pose=' not in log_text or f'[arsenal-world] rendered={weapon} actors=3' not in log_text or '[arsenal-world] pose-verified=3 flags=' not in log_text:
                raise ValueError('Requested native world-model proof missing: '+name)
        elif weapon >= 21:
            match = re.search(r'\[weapon-capture\] rendered='+str(weapon)+r' shots=(\d+) ', log_text)
            if not match or (name.endswith('-fire') and int(match[1]) <= 0):
                raise ValueError('Requested native weapon/firing proof missing: '+name)
        image = Image.open(source).convert('RGB')
        expected = tuple(map(int, entry['Resolution'].split('x')))
        if image.size != expected: raise ValueError('Wrong capture resolution: '+name)
        pixels = np.asarray(image)
        if float(pixels.std()) < 3 or float(np.mean(pixels > 8)) < .02:
            raise ValueError('Blank or flat native capture: '+name)
        output = args.out/(source.stem+'.png')
        image.save(output, optimize=True)
        records.append(dict(name=name, weapon=weapon, quality=entry.get('Quality', 1),
                            file=output.name, resolution=list(image.size),
                            source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                            png_sha256=hashlib.sha256(output.read_bytes()).hexdigest(),
                            engine_sha256=entry['EngineSHA256'],
                            assets=entry.get('Assets'),
                            config_sha256=entry['ConfigSHA256'],
                            log_sha256=hashlib.sha256(log.read_bytes()).hexdigest(),
                            arguments=entry['Arguments'], settings=entry['Settings']))
        groups.setdefault(weapon, []).append((name, image))
    columns = max(len(v) for v in groups.values())
    sheet = Image.new('RGB', (columns*384, len(groups)*240), '#121916')
    draw = ImageDraw.Draw(sheet)
    for row, (weapon, views) in enumerate(sorted(groups.items())):
        for col, (name, image) in enumerate(views):
            thumbnail = image.copy(); thumbnail.thumbnail((384, 216))
            sheet.paste(thumbnail, (col*384, row*240+24))
            draw.text((col*384+8, row*240+7), name, fill='white')
    sheet.save(args.out/'pose-sheet.png')
    (args.out/'capture-review.json').write_text(json.dumps(dict(
        native_manifest_sha256=hashlib.sha256(args.manifest.read_bytes()).hexdigest(),
        captures=records), indent=2)+'\n', encoding='utf-8')
    print(f'Validated {len(records)} native images for {len(groups)} weapons; PNGs, sheet and evidence hashes written.')


if __name__ == '__main__': main()
