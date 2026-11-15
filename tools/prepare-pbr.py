"""Fetch CC0 material maps, pack ORM, and build gamma-correct mipmapped BC DDS files.

Requires Pillow >= 11.2 (BC encoders) and NumPy. Source downloads stay in assets_src/.
Runtime DDS images are vertically flipped for direct GL upload; JPG/PNG fallbacks are not.
"""
from __future__ import annotations
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
import json
from pathlib import Path
import struct
import time
import urllib.request
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / 'assets_src' / 'graphics'
RUNTIME = ROOT / 'assets' / 'pbr'
AGENT = 'BREACH-AssetPipeline/1.0 (CC0 game material preparation)'
# Runtime folder, Poly Haven asset. Physical dimensions come from the asset metadata.
SETS = {
    'desert_sand': 'dense_sand', 'plaster': 'clay_plaster', 'stucco': 'beige_wall_001',
    'sandstone': 'sandstone_cracks', 'rock': 'rock_boulder_dry', 'gravel': 'sandy_gravel',
    'dry_soil': 'brown_mud_dry', 'mud': 'brown_mud', 'grass_dirt': 'grass_ground',
    'palm_bark': 'palm_tree_bark', 'bark': 'bark_brown_02', 'willow_bark': 'bark_willow',
    'brick': 'brick_wall_001', 'rusted_metal': 'rusty_painted_metal',
    'corrugated_metal': 'corrugated_iron', 'painted_metal': 'blue_metal_plate',
    'roof_tiles': 'clay_roof_tiles_02', 'rubber': 'rubber_tiles',
    'moss_rock': 'mossy_rock', 'stone_blocks': 'red_sandstone_wall',
}

def download(url: str, target: Path, md5: str | None = None) -> bytes:
    if target.exists():
        data = target.read_bytes()
        if not md5 or hashlib.md5(data).hexdigest() == md5:
            return data
    target.parent.mkdir(parents=True, exist_ok=True)
    for attempt in range(4):
        try:
            request = urllib.request.Request(url, headers={'User-Agent': AGENT})
            with urllib.request.urlopen(request, timeout=60) as response:
                data = response.read()
            if md5 and hashlib.md5(data).hexdigest() != md5:
                raise ValueError('Source checksum mismatch: ' + url)
            target.write_bytes(data)
            return data
        except Exception:
            if attempt == 3:
                raise
            time.sleep(1 + attempt)
    raise AssertionError('unreachable')

def api(endpoint: str) -> dict:
    return json.loads(download('https://api.polyhaven.com/' + endpoint,
                               CACHE / (endpoint.replace('/', '-') + '.json')))

def resize_float(values: np.ndarray, size: tuple[int, int]) -> np.ndarray:
    return np.stack([np.asarray(Image.fromarray(values[..., c].astype('float32')).resize(size, Image.Resampling.BOX))
                     for c in range(values.shape[2])], axis=2)

def mips(image: Image.Image, semantic: str):
    image = image.convert('RGB')
    while True:
        yield image
        if image.size == (1, 1):
            return
        size = (max(1, image.width // 2), max(1, image.height // 2))
        values = np.asarray(image).astype('float32') / 255
        if semantic == 'color':
            values = np.where(values <= .04045, values / 12.92, ((values + .055) / 1.055) ** 2.4)
            values = resize_float(values, size)
            values = np.where(values <= .0031308, values * 12.92, 1.055 * np.maximum(values, 0) ** (1 / 2.4) - .055)
        elif semantic == 'normal':
            values = resize_float(values * 2 - 1, size)
            values /= np.maximum(np.linalg.norm(values, axis=2, keepdims=True), 1e-6)
            values = values * .5 + .5
        else:
            values = resize_float(values, size)
        image = Image.fromarray(np.clip(values * 255 + .5, 0, 255).astype('uint8'))

def write_dds(image: Image.Image, path: Path, semantic: str) -> None:
    levels = list(mips(image.transpose(Image.Transpose.FLIP_TOP_BOTTOM), semantic))
    payload = bytearray()
    bc5 = semantic == 'normal'
    for level in levels:
        encoded = io.BytesIO()
        level.save(encoded, format='DDS', pixel_format='BC5' if bc5 else 'DXT1')
        data = encoded.getvalue()
        payload.extend(data[148 if bc5 else 128:])
    top_size = max(1, (image.width + 3) // 4) * max(1, (image.height + 3) // 4) * (16 if bc5 else 8)
    fourcc = int.from_bytes(b'ATI2' if bc5 else b'DXT1', 'little')
    header = [124, 0xA1007, image.height, image.width, top_size, 0, len(levels)] + [0] * 11
    header += [32, 4, fourcc, 0, 0, 0, 0, 0] + [0x401008, 0, 0, 0, 0]
    expected = sum(max(1, (m.width + 3) // 4) * max(1, (m.height + 3) // 4) * (16 if bc5 else 8) for m in levels)
    if len(payload) != expected:
        raise ValueError(f'{path}: encoded {len(payload)} bytes, expected {expected}')
    path.write_bytes(b'DDS ' + struct.pack('<31I', *header) + payload)

def prepare(folder: str, slug: str, metadata: dict, size: int) -> dict:
    files = api('files/' + slug)
    cache = CACHE / slug
    out = RUNTIME / folder
    out.mkdir(parents=True, exist_ok=True)
    downloads = {}
    def channel(key: str, mode='RGB', optional=False):
        if key not in files:
            if optional:
                return None
            raise ValueError(f'{slug}: missing required channel {key}')
        choices = files[key].get('1k', {})
        kind = 'png' if key == 'arm' and 'png' in choices else 'jpg'
        item = choices[kind]
        data = download(item['url'], cache / (key + '.' + kind), item.get('md5'))
        downloads[key] = {'url': item['url'], 'md5': hashlib.md5(data).hexdigest(), 'sha256': hashlib.sha256(data).hexdigest()}
        return Image.open(io.BytesIO(data)).convert(mode).resize((size, size), Image.Resampling.LANCZOS)
    color = channel('Diffuse')
    normal = channel('nor_gl')
    orm = channel('arm', optional=True)
    if orm is None:
        rough = channel('Rough', 'L')
        ao = channel('AO', 'L', optional=True) or Image.new('L', color.size, 255)
        metal = channel('Metal', 'L', optional=True) or Image.new('L', color.size, 0)
        orm = Image.merge('RGB', (ao, rough, metal))
    height = channel('Displacement', 'L', optional=True)
    color.save(out / 'color.jpg', quality=94, subsampling=0)
    normal.save(out / 'normal.jpg', quality=96, subsampling=0)
    orm.save(out / 'orm.png', optimize=True)
    orm.getchannel('R').save(out / 'ao.jpg', quality=94)
    orm.getchannel('G').save(out / 'rough.jpg', quality=94)
    if height:
        height.save(out / 'height.jpg', quality=94)
    for name, image in [('color', color), ('normal', normal), ('orm', orm)]:
        write_dds(image, out / (name + '.dds'), name)
    source = {
        'folder': folder, 'provider': 'Poly Haven', 'asset': slug,
        'url': 'https://polyhaven.com/a/' + slug, 'license': 'CC0-1.0',
        'license_url': 'https://polyhaven.com/license', 'verified_date': '2026-11-15',
        'authors': metadata[slug].get('authors', {}),
        'physical_size_m': [round(v / 1000, 4) for v in metadata[slug]['dimensions']],
        'source_files': downloads, 'runtime_resolution': [size, size],
        'conversion': '1K maps; +Y OpenGL normal; ORM=AO/roughness/metal; BC1 color+ORM / BC5 normal; full mip chain, linear-light color mips; DDS rows flipped; JPG/PNG fallback rows unchanged',
        'runtime_sha256': {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in out.iterdir() if p.is_file() and p.suffix in ('.dds', '.jpg', '.png')},
    }
    (out / 'sources.json').write_text(json.dumps(source, indent=2) + '\n')
    (out / 'LICENSES.txt').write_text(f'{slug} by {", ".join(source["authors"])} / Poly Haven\n{source["url"]}\nCC0 1.0 Universal: https://creativecommons.org/publicdomain/zero/1.0/\nSource licence: https://polyhaven.com/license (verified 2026-11-15).\nPowered by Poly Haven. Converted by tools/prepare-pbr.py; see sources.json.\n')
    print(f'Prepared {folder}: {slug}', flush=True)
    return source

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--only', nargs='*', choices=SETS)
    parser.add_argument('--size', type=int, default=1024, choices=(512, 1024))
    args = parser.parse_args()
    metadata_path = CACHE / 'polyhaven-textures.json'
    if not metadata_path.exists():
        download('https://api.polyhaven.com/assets?t=textures', metadata_path)
    metadata = json.loads(metadata_path.read_text())
    selected = {key: SETS[key] for key in (args.only or SETS)}
    with ThreadPoolExecutor(max_workers=3) as executor:
        sources = list(executor.map(lambda item: prepare(*item, metadata, args.size), selected.items()))
    manifest = RUNTIME / 'sources.json'
    prior = json.loads(manifest.read_text()) if manifest.exists() else {'materials': []}
    by_folder = {s['folder']: s for s in prior['materials']}
    by_folder.update({s['folder']: s for s in sources})
    manifest.write_text(json.dumps({'materials': list(by_folder.values())}, indent=2) + '\n')

if __name__ == '__main__':
    main()
