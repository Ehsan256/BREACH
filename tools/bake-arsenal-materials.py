"""Bake original seamless arsenal finishes and compressed, semantic mip chains.

These are shared surface-detail multipliers: authored mesh tints supply each
part's base colour. No external images, marks, logos or firearm assets are used.
"""
from __future__ import annotations
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('pbr_pipeline', ROOT/'tools/prepare-pbr.py')
pipeline = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pipeline)
# name, roughness, metalness, grain relief, directional brushing
FINISHES = [
    ('metal_black', .55, .32, .035, False),
    ('metal_blued', .39, .82, .023, True),
    ('aluminum', .42, .96, .027, True),
    ('polymer_black', .80, 0., .085, False),
    ('polymer_tan', .77, 0., .075, False),
    ('rubber', .91, 0., .100, False),
    ('wood', .58, 0., .045, True),
    ('glass', .13, 0., .003, False),
    ('painted_color', .62, .04, .035, False),
    ('worn_edges', .47, .94, .020, True),
]


def field(rng, size, sigma):
    noise = rng.normal(size=(size, size))
    f = np.fft.fftfreq(size)
    kernel = np.exp(-2*np.pi**2*sigma**2*(f[:, None]**2+f[None, :]**2))
    result = np.fft.ifft2(np.fft.fft2(noise)*kernel).real
    return result/max(float(result.std()), 1e-8)


def byte_image(values):
    return Image.fromarray(np.clip(values*255+.5, 0, 255).astype('uint8'))


def bake(out, size):
    records = []
    for number, (name, roughness, metallic, relief, brushed) in enumerate(FINISHES):
        rng = np.random.default_rng(70439+number)
        fine, macro = field(rng, size, .6), field(rng, size, size/32)
        height = fine*.65+macro*.10
        if brushed:
            grain = rng.normal(size=size)
            grain = sum(np.roll(grain, i) for i in range(-2, 3))/5
            height = height*.35+grain[:, None]*.65
        if name == 'wood':
            y, x = np.mgrid[:size, :size]/size
            height = np.sin(2*np.pi*(x*17+np.sin(y*2*np.pi)*.3))*.55+fine*.12
        # Image rows run down while uploaded UV +V runs up. Flip the derivative
        # sign for Y to produce +Y OpenGL normals, including fallback images.
        nx = -(np.roll(height, -1, 1)-np.roll(height, 1, 1))*relief
        ny = (np.roll(height, -1, 0)-np.roll(height, 1, 0))*relief
        normals = np.stack((nx, ny, np.ones_like(nx)), axis=-1)
        normals /= np.linalg.norm(normals, axis=-1, keepdims=True)
        colour = np.clip(.86+fine*.010+macro*.014, .75, .95)
        orm = np.stack((np.clip(.98-np.maximum(-height, 0)*.018, .88, 1),
                        np.clip(roughness+fine*.012+macro*.025, .08, .97),
                        np.full_like(fine, metallic)), axis=-1)
        maps = {'color': byte_image(np.repeat(colour[..., None], 3, axis=-1)),
                'normal': byte_image(normals*.5+.5), 'orm': byte_image(orm)}
        target = out/name
        target.mkdir(parents=True, exist_ok=True)
        for semantic, img in maps.items():
            pipeline.write_dds(img, target/(semantic+'.dds'), semantic)
            if semantic == 'orm': img.save(target/'orm.png', optimize=True)
            else: img.save(target/(semantic+'.jpg'), quality=98, subsampling=0)
        assert np.isfinite(normals).all() and np.max(abs(np.linalg.norm(normals, axis=-1)-1)) < 1e-6
        record = dict(id=name, licence='CC0-1.0', author='BREACH contributors',
                      source='tools/bake-arsenal-materials.py', size=[size, size],
                      role='sRGB colour multiplier times authored vertex tint; linear +Y normal; linear ORM',
                      mean_roughness=float(orm[..., 1].mean()), metallic=metallic,
                      runtime_sha256={p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                                      for p in sorted(target.iterdir()) if p.suffix in ('.dds', '.jpg', '.png')})
        (target/'LICENSES.txt').write_text('Original BREACH arsenal finish; BREACH contributors.\n'
            'CC0 1.0 Universal: https://creativecommons.org/publicdomain/zero/1.0/\n'
            'Authored by tools/bake-arsenal-materials.py; no external source images.\n', encoding='utf-8')
        records.append(record)
    (out/'sources.json').write_text(json.dumps(dict(materials=records,
        conversion='BC1 sRGB colour and linear ORM, BC5 linear normal; complete semantic mip chains; JPEG/PNG fallback'),
        indent=2)+'\n', encoding='utf-8')
    print(f'Baked {len(records)} original {size}-square shared finishes, with mip chains and source hashes.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=ROOT/'assets/weapons/materials')
    parser.add_argument('--size', type=int, choices=(128, 256, 512), default=256)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    bake(args.out, args.size)
