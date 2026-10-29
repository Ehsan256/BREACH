"""Convert verified creature source textures without changing their UV artwork.

Run from the repository root with Blender 3.6 (includes numpy):
  blender --background --factory-startup --python tools/convert_creature_textures.py

Download/extract the archives listed in assets/extraction/creatures/sources.json
under build_assets_research first. Original archives are deliberately not shipped.
This script writes only runtime PNGs and the texture section of sources.json.
"""
import hashlib
import json
from pathlib import Path
import struct
import zlib

import bpy
import numpy as np


ROOT = Path(__file__).resolve().parents[1]
RESEARCH = ROOT / "build_assets_research"
DEST = ROOT / "assets/extraction/creatures"
SIZE = 1024
PREFIX = "test_StingrayPBS1SG_"
SOURCE_ARCHIVES = {
    'Colors.zip': 'f147414a816ec91b08a41cb7fd9dedc9da9e35edde36ffdabefed5d9725da4ef',
    'Poses.zip': '10b7f947b64a6e1cf4f845800f8417d91e830f6df56c24a03922065df2cf0af3',
    'new_thin_zom.zip': 'ba9a8d2a444f36b77f838251103f2c9c3a3d570db3bf1e10fb38b80f4f480b40',
}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_raw(path):
    """Read uncorrected encoded values, including 16-bit source channels."""
    image = bpy.data.images.load(str(path), check_existing=False)
    image.colorspace_settings.name = 'Non-Color'
    width, height = image.size
    pixels = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    bpy.data.images.remove(image)
    # Blender's bottom-first rows become ordinary PNG top-first rows.
    return pixels.reshape(height, width, 4)[::-1].copy()


def reduce_box(pixels):
    height, width, channels = pixels.shape
    if width % SIZE or height % SIZE or width < SIZE or height < SIZE:
        raise ValueError("Source dimensions must be integer multiples of 1024")
    return pixels.reshape(SIZE, height // SIZE, SIZE, width // SIZE, channels).mean(axis=(1, 3))


def srgb_to_linear(value):
    return np.where(value <= .04045, value / 12.92, ((value + .055) / 1.055) ** 2.4)


def linear_to_srgb(value):
    return np.where(value <= .0031308, value * 12.92, 1.055 * value ** (1 / 2.4) - .055)


def grade_wound_colors(color):
    """Restrain saturated red wounds without flattening surrounding skin detail."""
    red = color[:, :, 0:1]
    other = np.maximum(color[:, :, 1:2], color[:, :, 2:3])
    dominance = (red - other) / np.maximum(red, 1e-5)
    # Soft selection avoids visible boundaries and leaves ordinary skin tones
    # intact. Work on encoded color for a predictable artistic saturation grade.
    mask = np.clip((dominance - .45) / (.80 - .45), 0, 1)
    mask = mask * mask * (3 - 2 * mask)
    gray = np.sum(color * np.array([.2126, .7152, .0722], dtype=np.float32), axis=2, keepdims=True)
    result = color + (gray - color) * (.45 * mask)
    return result * (1 - .15 * mask)


def write_png(path, pixels, color):
    """Write deterministic 8-bit RGB/gray PNG without display color management."""
    raw = np.clip(np.floor(pixels * 255 + .5), 0, 255).astype(np.uint8)
    height, width, channels = raw.shape
    if channels not in (1, 3):
        raise ValueError("Only opaque RGB or grayscale images are supported")
    def chunk(name, payload):
        return (struct.pack('>I', len(payload)) + name + payload +
                struct.pack('>I', zlib.crc32(name + payload) & 0xffffffff))
    # Sub filtering keeps file size modest without a dependency on image libraries.
    filtered = raw.copy()
    filtered[:, 1:] -= raw[:, :-1]
    rows = b''.join(b'\x01' + row.tobytes() for row in filtered)
    data = b'\x89PNG\r\n\x1a\n'
    data += chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2 if channels == 3 else 0, 0, 0, 0))
    if color:
        data += chunk(b'sRGB', b'\x00')
    else:
        data += chunk(b'gAMA', struct.pack('>I', 100000))
    data += chunk(b'IDAT', zlib.compress(rows, 9))
    data += chunk(b'IEND', b'')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return raw


def convert():
    for name, expected in SOURCE_ARCHIVES.items():
        if sha256(RESEARCH / name) != expected:
            raise ValueError('Source archive checksum does not match audited download: ' + name)
    records = []
    variants = {
        'horror_red': 'horror_monster/Poses/UnityTexture',
        'horror_pale': 'horror_monster/Colors/Blue',
        'horror_olive': 'horror_monster/Colors/Green',
    }
    for variant, directory in variants.items():
        for kind, suffix in [('albedo', 'AlbedoTransparency'), ('normal', 'Normal'), ('rough', 'MetallicSmoothness')]:
            source = RESEARCH / directory / (PREFIX + suffix + '.png')
            values = load_raw(source)
            if kind == 'albedo':
                converted = grade_wound_colors(linear_to_srgb(reduce_box(srgb_to_linear(values[:, :, :3]))))
                operation = '2048 to 1024 area average in linear light, re-encoded sRGB; smooth red-dominance wound mask reduces saturation 45% and encoded brightness 15% at full selection; original UV artwork/detail retained'
                encoding = 'sRGB'
            elif kind == 'normal':
                converted = reduce_box(values[:, :, :3] * 2 - 1)
                lengths = np.linalg.norm(converted, axis=2, keepdims=True)
                converted /= np.maximum(lengths, 1e-8)
                # Source Unity normal maps are +Y. The mesh converter changes
                # v to 1-v; derivative TBN therefore reverses the source bitangent.
                # Invert Y once here so the runtime world-space normal is unchanged.
                converted[:, :, 1] *= -1
                converted = converted * .5 + .5
                operation = '2048 to 1024 vector area average and renormalize; green inverted once to compensate exported UV.v=1-source.v'
                encoding = 'linear tangent-space RGB; Y compensated for exported UV'
            else:
                if np.max(values[:, :, :3]) > 1e-5:
                    raise ValueError('Unexpected nonzero source metalness; review material conversion')
                converted = reduce_box(1 - values[:, :, 3:4])
                operation = '2048 to 1024 linear area average of 1-alpha; source alpha is Unity smoothness; RGB metalness is zero'
                encoding = 'linear roughness'
            dest = DEST / 'textures' / (variant + '_' + kind + '.png')
            pixels = write_png(dest, converted, kind == 'albedo')
            records.append({
                'file': dest.relative_to(DEST).as_posix(),
                'sha256': sha256(dest), 'bytes': dest.stat().st_size,
                'source': source.relative_to(RESEARCH).as_posix(),
                'source_sha256': sha256(source), 'source_asset': 'horror_game_monster',
                'dimensions': [SIZE, SIZE], 'encoding': encoding, 'changes': operation,
                'channel_min': pixels.min(axis=(0, 1)).tolist(),
                'channel_max': pixels.max(axis=(0, 1)).tolist(),
            })
    # The second model supplies only a diffuse atlas. Keep it byte-for-byte:
    # no invented source normal/roughness maps and no needless recompression.
    source = RESEARCH / 'thin_zombie/new_thin_zombie.png'
    dest = DEST / 'textures/thin_albedo.png'
    if load_raw(source).shape[:2] != (SIZE, SIZE):
        raise ValueError('Unexpected Thin Zombie atlas dimensions')
    dest.write_bytes(source.read_bytes())
    records.append({
        'file': dest.relative_to(DEST).as_posix(), 'sha256': sha256(dest),
        'bytes': dest.stat().st_size,
        'source': source.relative_to(RESEARCH).as_posix(), 'source_sha256': sha256(source),
        'source_asset': 'thin_zombie', 'dimensions': [1024, 1024],
        'encoding': 'sRGB diffuse', 'changes': 'Renamed; original PNG bytes preserved',
    })
    manifest = DEST / 'sources.json'
    data = json.loads(manifest.read_text(encoding='utf-8')) if manifest.exists() else {}
    data['texture_conversion'] = {
        'tool': 'tools/convert_creature_textures.py',
        'blender_version': bpy.app.version_string,
        'source_normal_convention': 'Unity/OpenGL +Y; source explicitly supplied as UnityTexture',
        'runtime_normal_convention': 'Green inverted to preserve source surface normals after mesh UV.v flip',
        'normal_reference': 'https://docs.unity.com/en-us/engine/6000.7/manual/materials-and-shaders/built-in/shader-built-in-configure-properties/standard-shader-texture-maps/material-parameter-normal-map/map',
        'smoothness_reference': 'https://docs.unity3d.com/Manual/StandardShaderMaterialParameterMetallic.html',
        'runtime_upload': 'Albedo uses sRGB sampling; normal/roughness use linear sampling. PNG rows are top-first.',
        'albedo_grade': {
            'scope': 'HorrorGameMaker skins only; Thin Zombie atlas unchanged',
            'mask': 'smoothstep(.45, .80, (R-max(G,B))/max(R,.00001)) in encoded sRGB',
            'saturation_reduction': .45,
            'brightness_reduction': .15,
            'general_skin_grade': 'None; skin outside the soft wound mask remains unchanged',
        },
    }
    data['textures'] = records
    manifest.write_bytes((json.dumps(data, indent=2) + '\n').encode('utf-8'))
    print(json.dumps({'textures': len(records), 'bytes': sum(r['bytes'] for r in records), 'files': [r['file'] for r in records]}))


if __name__ == '__main__':
    convert()
