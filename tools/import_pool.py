"""Install the original fy_pool_day locally using the shared GoldSource converter.

Requires Python, numpy, Pillow and a local Counter-Strike/Half-Life installation
for its original desert sky. Supply an extracted BSP, or explicitly --download
the verified archive (Windows: WinRAR/UnRAR must be installed).

The map remains third-party material. Its posted redistribution permissions are
inconsistent; this tool does not grant redistribution or commercial rights.
Converted assets are intentionally excluded from Git.
"""
import argparse
import hashlib
import os
import pathlib
import shutil
import subprocess
import urllib.request

from import_dust2 import convert

SOURCE = 'https://gamebanana.com/mods/86562'
DOWNLOAD = 'https://gamebanana.com/dl/616976'
ARCHIVE_MD5 = 'f0103c212c0538d6c5fd4e719ffc8757'
BSP_SHA256 = 'fb22ba78a20d762a7114bdd56d62ec01794695ac48c6777f1bbd676ab769d208'


def install(game, output, bsp=None, download=False):
    if not game.is_dir():
        raise ValueError('Point --game-dir at the local Counter-Strike/Half-Life directory.')
    if download:
        extract = output / 'source'
        extract.mkdir(parents=True, exist_ok=True)
        archive = extract / 'fy_pool_day_60bca.rar'
        request = urllib.request.Request(DOWNLOAD, headers={'User-Agent': 'Breach-map-import'})
        with urllib.request.urlopen(request, timeout=60) as response:
            blob = response.read(2 * 1024 * 1024)
        if hashlib.md5(blob).hexdigest() != ARCHIVE_MD5:
            raise ValueError('Original archive checksum mismatch; no files were extracted.')
        archive.write_bytes(blob)
        unrar = shutil.which('unrar') or next((str(p) for p in (
            pathlib.Path('C:/Program Files/WinRAR/UnRAR.exe'),
            pathlib.Path('C:/Program Files (x86)/WinRAR/UnRAR.exe')) if p.is_file()), None)
        if not unrar:
            raise ValueError('Extract the archive with WinRAR, then pass --bsp path/to/maps/fy_pool_day.bsp.')
        # The pinned archive contains only map data. Extract known data paths,
        # never run downloaded code or derive executable arguments from it.
        members=[str(pathlib.Path(p)) for p in ('maps/fy_pool_day.bsp',
                 'maps/fy_pool_day.txt','maps/fy_pool_day.res','sound/ambience/sprayer.wav')]
        subprocess.run([unrar, 'x', '-o+', '-idq', str(archive.resolve()), *members,
                        str(extract.resolve()) + os.sep], check=True)
        bsp = extract / 'maps/fy_pool_day.bsp'
    if bsp is None or not bsp.is_file():
        raise ValueError('Supply the original --bsp file or use --download.')
    if hashlib.sha256(bsp.read_bytes()).hexdigest() != BSP_SHA256:
        raise ValueError('This is not the verified original fy_pool_day BSP. No conversion performed.')
    convert(game, output, source=bsp, map_name='fy_pool_day', author='Squall',
            extended=True, source_url=SOURCE)
    credits = bsp.with_suffix('.txt')
    if credits.is_file():
        shutil.copyfile(credits, output / 'original-map-readme.txt')
    (output / 'LOCAL-IMPORT.txt').write_text(
        'Original fy_pool_day by Squall. Source: ' + SOURCE + '\n'
        'Original BSP SHA256: ' + BSP_SHA256 + '\n'
        'Original texture/sky rights remain with their owners.\n'
        'Local technical format conversion; geometry and textures are not newly authored.\n'
        'Posted license: CC BY-NC-ND 4.0; permission checklist also requires asking before redistribution.\n'
        'https://creativecommons.org/licenses/by-nc-nd/4.0/\n'
        'Do not treat this local import as permission to publish or sell these assets.\n', encoding='utf-8')
    print('Installed original Pool Day locally. Restart BREACH to refresh the map menu.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir', required=True, type=pathlib.Path)
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument('--bsp', type=pathlib.Path)
    choice.add_argument('--download', action='store_true')
    parser.add_argument('--output', type=pathlib.Path,
                        default=pathlib.Path(__file__).resolve().parents[1] / 'assets/maps/pool_day')
    args = parser.parse_args()
    install(args.game_dir, args.output, args.bsp, args.download)
