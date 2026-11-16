"""Install the original fy_pool_day locally using the shared GoldSource converter.

Requires Python, numpy and Pillow. Supply an extracted BSP, a verified archive,
or --download. Without --game-dir the existing BREACH Dust II sky atlas is used
as an explicitly documented background fallback. Windows tar or UnRAR extracts
the archive; a Counter-Strike installation and WinRAR are not required.

The map remains third-party material. Its posted redistribution permissions are
inconsistent; this tool does not grant redistribution or commercial rights.
Converted assets are intentionally excluded from Git.
"""
import argparse
import contextlib
import hashlib
import io
import json
import os
import pathlib
import shutil
import stat
import subprocess
import tempfile
import urllib.request

from PIL import Image
from import_dust2 import convert

SOURCE = 'https://gamebanana.com/mods/86562'
DOWNLOAD = 'https://gamebanana.com/dl/616976'
ARCHIVE_MD5 = 'f0103c212c0538d6c5fd4e719ffc8757'
BSP_SHA256 = 'fb22ba78a20d762a7114bdd56d62ec01794695ac48c6777f1bbd676ab769d208'
ROOT = pathlib.Path(__file__).resolve().parents[1]
MAX_ARCHIVE_BYTES = 2 * 1024 * 1024
MEMBERS = ('maps/fy_pool_day.bsp', 'maps/fy_pool_day.txt',
           'maps/fy_pool_day.res', 'sound/ambience/sprayer.wav')
RUNTIME_FILES = ('world.bin', 'surfaces.bin', 'atlas0.png', 'atlas1.png', 'sky.png')
MAP_FILES = set(RUNTIME_FILES) | {'provenance.json', 'vertex-audit.json',
                                'LOCAL-IMPORT.txt', 'original-map-readme.txt'}
SOURCE_FILES = set(MEMBERS) | {'fy_pool_day_60bca.rar'}
SOURCE_DIRS = {'maps', 'sound', 'sound/ambience'}


def reject_links(path):
    """Do not resolve a junction/symlink into another directory before checking it."""
    for component in (path, *path.parents):
        try:
            info = component.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(info.st_mode) or getattr(info, 'st_file_attributes', 0) & getattr(stat, 'FILE_ATTRIBUTE_REPARSE_POINT', 1024):
            raise ValueError('Map installation paths cannot contain symbolic links or junctions: ' + str(component))


def validate_destination(output):
    reject_links(output)
    if not output.exists():
        return
    if not output.is_dir():
        raise ValueError('Output must be a regular map directory.')
    for entry in output.iterdir():
        reject_links(entry)
        if entry.name in MAP_FILES and entry.is_file():
            continue
        if entry.name == 'source' and entry.is_dir():
            for source_entry in entry.rglob('*'):
                reject_links(source_entry)
                name = source_entry.relative_to(entry).as_posix()
                if (source_entry.is_file() and name in SOURCE_FILES) or (source_entry.is_dir() and name in SOURCE_DIRS):
                    continue
                raise ValueError('Output contains unrelated source content; nothing was replaced: ' + str(source_entry))
            continue
        raise ValueError('Output contains unrelated content; nothing was replaced: ' + str(entry))


def archive_tools():
    """Prefer Windows' RAR-capable bsdtar over a GNU tar on a developer PATH."""
    candidates = [('tar', str(pathlib.Path(os.environ.get('SystemRoot', 'C:/Windows')) / 'System32/tar.exe')),
                  ('tar', shutil.which('tar')), ('unrar', shutil.which('unrar')),
                  ('unrar', 'C:/Program Files/WinRAR/UnRAR.exe'),
                  ('unrar', 'C:/Program Files (x86)/WinRAR/UnRAR.exe')]
    seen = set()
    for kind, exe in candidates:
        if exe and pathlib.Path(exe).is_file() and os.path.normcase(exe) not in seen:
            seen.add(os.path.normcase(exe))
            yield kind, exe


def checked_members(listing):
    names = {line.strip().replace('\\', '/').rstrip('/') for line in listing.splitlines() if line.strip()}
    allowed = set(MEMBERS) | {'maps', 'sound', 'sound/ambience'}
    if not set(MEMBERS).issubset(names) or not names.issubset(allowed):
        raise ValueError('Archive contains unexpected or missing members; nothing was extracted.')


def extract_archive(archive, directory):
    errors = []
    for kind, exe in archive_tools():
        try:
            listing = subprocess.run([exe, '-tf' if kind == 'tar' else 'lb', str(archive)],
                                     capture_output=True, text=True, errors='replace', timeout=30, check=True)
            checked_members(listing.stdout)
            if kind == 'tar':
                command = [exe, '-xf', str(archive), '-C', str(directory), *MEMBERS]
            else:
                command = [exe, 'x', '-o+', '-idq', str(archive),
                           *(str(pathlib.Path(p)) for p in MEMBERS), str(directory) + os.sep]
            subprocess.run(command, capture_output=True, text=True, errors='replace', timeout=30, check=True)
            if all((directory / name).is_file() and not (directory / name).is_symlink() for name in MEMBERS):
                return directory / MEMBERS[0]
            errors.append(pathlib.Path(exe).name + ': incomplete extraction')
        except (OSError, subprocess.SubprocessError) as exc:
            errors.append(pathlib.Path(exe).name + ': ' + str(exc))
    raise RuntimeError('No working RAR extractor. Use Windows tar or install WinRAR/UnRAR, '
                       'or supply an extracted --bsp file. ' + '; '.join(errors))


def validate_runtime(directory):
    for name, magic in (('world.bin', b'D2WORLD1'), ('surfaces.bin', b'BSPFX001')):
        path = directory / name
        if path.stat().st_size < 16 or path.read_bytes()[:8] != magic:
            raise ValueError('Invalid converted Pool file: ' + name)
    for name, expected in (('atlas0.png', (4096, 4096)), ('atlas1.png', (4096, 4096)),
                           ('sky.png', (1560, 260))):
        with Image.open(directory / name) as picture:
            if picture.format != 'PNG' or picture.size != expected:
                raise ValueError('Invalid converted Pool image: ' + name)
            picture.verify()
    return {name: hashlib.sha256((directory / name).read_bytes()).hexdigest() for name in RUNTIME_FILES}


def install(game, output, bsp=None, download=False, *, sky_atlas=None, archive=None, quiet=False):
    game = pathlib.Path(game).resolve() if game is not None else None
    output = pathlib.Path(output).absolute()
    validate_destination(output)
    output = output.resolve()
    if game is not None and not game.is_dir():
        raise ValueError('Point --game-dir at the local Counter-Strike/Half-Life directory.')
    if sum((bsp is not None, download, archive is not None)) != 1:
        raise ValueError('Choose exactly one source: --bsp, --archive or --download.')
    if sky_atlas is not None or game is None:
        sky_atlas = pathlib.Path(sky_atlas or ROOT / 'assets/maps/dust2/sky.png').resolve()
        if not sky_atlas.is_file():
            raise ValueError('Missing compatible sky atlas: ' + str(sky_atlas))
        # Check before expensive conversion, and before touching an existing map.
        with Image.open(sky_atlas) as picture:
            if picture.format != 'PNG' or picture.size != (1560, 260):
                raise ValueError('Sky atlas must be a 1560 x 260 PNG.')
            picture.verify()
    output.parent.mkdir(parents=True, exist_ok=True)
    # Conversion and archive extraction never write into a working installation.
    # The two final renames are on the same volume; publication failures restore
    # the previous complete directory rather than leaving a half-installed map.
    with tempfile.TemporaryDirectory(prefix='.' + output.name + '-install-', dir=output.parent) as temp:
        scratch = pathlib.Path(temp)
        reject_links(scratch)
        if scratch.resolve().parent != output.parent:
            raise ValueError('Staging directory must remain beside the map output.')
        staged = scratch / 'ready'
        staged.mkdir()
        if download or archive is not None:
            extract = staged / 'source'
            extract.mkdir()
            archive_path = extract / 'fy_pool_day_60bca.rar'
            if download:
                request = urllib.request.Request(DOWNLOAD, headers={'User-Agent': 'Breach-map-import'})
                with urllib.request.urlopen(request, timeout=60) as response:
                    blob = response.read(MAX_ARCHIVE_BYTES + 1)
            else:
                with pathlib.Path(archive).open('rb') as source_archive:
                    blob = source_archive.read(MAX_ARCHIVE_BYTES + 1)
            if len(blob) > MAX_ARCHIVE_BYTES or hashlib.md5(blob).hexdigest() != ARCHIVE_MD5:
                raise ValueError('Original archive checksum mismatch; no files were extracted.')
            archive_path.write_bytes(blob)
            bsp = extract_archive(archive_path, extract)
        else:
            bsp = pathlib.Path(bsp).resolve()
        if not bsp.is_file() or hashlib.sha256(bsp.read_bytes()).hexdigest() != BSP_SHA256:
            raise ValueError('This is not the verified original fy_pool_day BSP. No conversion performed.')
        with contextlib.redirect_stdout(io.StringIO()) if quiet else contextlib.nullcontext():
            convert(game, staged, source=bsp, map_name='fy_pool_day', author='Squall',
                    extended=True, source_url=SOURCE, sky_atlas=sky_atlas)
        hashes = validate_runtime(staged)
        provenance = staged / 'provenance.json'
        metadata = json.loads(provenance.read_text())
        metadata['runtime_sha256'] = hashes
        provenance.write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8')
        credits = bsp.with_suffix('.txt')
        if credits.is_file():
            shutil.copyfile(credits, staged / 'original-map-readme.txt')
        (staged / 'LOCAL-IMPORT.txt').write_text(
            'Original fy_pool_day by Squall. Source: ' + SOURCE + '\n'
            'Original BSP SHA256: ' + BSP_SHA256 + '\n'
            'Original texture/sky rights remain with their owners.\n'
            'Local technical format conversion; geometry and textures are not newly authored.\n' +
            ('Background: existing BREACH Dust II sky atlas fallback, not the original Pool sky.\n' if sky_atlas else
             'Background: original Pool Day desert sky from the supplied game installation.\n') +
            'Posted license: CC BY-NC-ND 4.0; permission checklist also requires asking before redistribution.\n'
            'https://creativecommons.org/licenses/by-nc-nd/4.0/\n'
            'Do not treat this local import as permission to publish or sell these assets.\n', encoding='utf-8')
        # Keep the rollback copy outside TemporaryDirectory's automatic cleanup:
        # even a locked destination plus failed rollback must not delete it.
        backup = output.parent / (scratch.name + '-previous')
        reject_links(backup)
        if backup.resolve().parent != output.parent or backup.exists():
            raise ValueError('Rollback directory must be a new path beside the map output.')
        validate_destination(output)
        had_previous = output.exists()
        if had_previous:
            output.rename(backup)
        try:
            staged.rename(output)
        except BaseException:
            if had_previous:
                try:
                    backup.rename(output)
                except OSError as exc:
                    raise RuntimeError('Could not restore the destination; the previous map is preserved at ' + str(backup)) from exc
            raise
        if had_previous:
            try:
                shutil.rmtree(backup)
            except OSError:
                print('Installed successfully; an old backup could not be removed: ' + str(backup))
    print('Installed Pool Day locally. Restart BREACH to refresh the map menu.')
    if sky_atlas:
        print('Background uses the existing compatible Dust II sky; Pool geometry and textures are unchanged.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir', type=pathlib.Path, help='Optional Counter-Strike folder for the original Pool sky.')
    parser.add_argument('--sky-atlas', type=pathlib.Path, help='Compatible 1560x260 sky; defaults to the bundled Dust II atlas without --game-dir.')
    parser.add_argument('--quiet', action='store_true', help='Hide detailed conversion JSON; retain final status and errors.')
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument('--bsp', type=pathlib.Path)
    choice.add_argument('--download', action='store_true')
    choice.add_argument('--archive', type=pathlib.Path, help='Verified original RAR already downloaded locally.')
    parser.add_argument('--output', type=pathlib.Path,
                        default=ROOT / 'assets/maps/pool_day')
    args = parser.parse_args()
    try:
        install(args.game_dir, args.output, args.bsp, args.download, sky_atlas=args.sky_atlas, archive=args.archive, quiet=args.quiet)
    except Exception as exc:
        parser.exit(1, 'Pool Day installation failed: ' + str(exc) + '\n')
