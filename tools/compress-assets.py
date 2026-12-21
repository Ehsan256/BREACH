#!/usr/bin/env python3
"""BREACH asset compression tooling (Phase 7, docs/PHASE7.md).

Audit first, convert only on request, never rewrite assets in place:

  python tools/compress-assets.py audit [roots...]
      Report texture/audio files by type and size, largest first, with
      the estimated saving of the recommended conversion. Read-only.

  python tools/compress-assets.py textures [--apply] [--out DIR] [roots...]
      PNG -> optimized PNG (oxipng or pngquant if installed), TGA/BMP ->
      PNG (Pillow if installed). Dry-run by default: prints what would
      happen. --apply writes converted files under DIR (default
      build/compressed-assets), mirroring the source path. Originals are
      never touched; review the output, then copy what you accept.

  python tools/compress-assets.py audio [--apply] [--out DIR] [roots...]
      WAV -> OGG Vorbis q5 (ffmpeg if installed). Same dry-run/--apply
      contract as textures.

Exit code is non-zero only on usage errors or a failed conversion with
--apply. Missing external tools are reported, not fatal in dry-run.
"""
import os
import shutil
import subprocess
import sys

TEXTURE_EXTS = {".png", ".tga", ".bmp", ".jpg", ".jpeg", ".dds"}
AUDIO_EXTS = {".wav", ".ogg", ".mp3", ".flac"}
DEFAULT_ROOTS = ["assets"]


def human(n):
    for unit in ("B", "KiB", "MiB", "GiB"):
        if n < 1024 or unit == "GiB":
            return f"{n:.1f} {unit}" if unit != "B" else f"{n} B"
        n /= 1024.0


def collect(roots, exts):
    found = []
    for root in roots:
        if os.path.isfile(root):
            if os.path.splitext(root)[1].lower() in exts:
                found.append(root)
            continue
        for dirpath, _dirs, files in os.walk(root):
            for name in files:
                if os.path.splitext(name)[1].lower() in exts:
                    found.append(os.path.join(dirpath, name))
    return sorted(found)


def audit(roots):
    total = 0
    for label, exts, advice in (
        ("textures", TEXTURE_EXTS,
         "PNG: oxipng/pngquant typically saves 10-40%; TGA/BMP -> PNG 50-90%"),
        ("audio", AUDIO_EXTS,
         "WAV -> OGG Vorbis q5 typically saves 80-90%"),
    ):
        files = collect(roots, exts)
        by_ext = {}
        for path in files:
            ext = os.path.splitext(path)[1].lower()
            count, size = by_ext.get(ext, (0, 0))
            by_ext[ext] = (count + 1, size + os.path.getsize(path))
        print(f"{label}: {len(files)} files")
        for ext, (count, size) in sorted(by_ext.items()):
            print(f"  {ext:6} {count:5} files  {human(size)}")
            total += size
        for path in sorted(files, key=os.path.getsize, reverse=True)[:10]:
            print(f"    largest: {human(os.path.getsize(path)):>10}  {path}")
        if files:
            print(f"  advice: {advice}")
    print(f"total audited: {human(total)}")
    print("tools: " + ", ".join(
        f"{tool}={'yes' if shutil.which(tool) else 'missing'}"
        for tool in ("oxipng", "pngquant", "ffmpeg")))
    try:
        import PIL  # noqa: F401
        print("tools: Pillow=yes")
    except ImportError:
        print("tools: Pillow=missing")
    return 0


def convert_textures(roots, apply, out_dir):
    files = [p for p in collect(roots, TEXTURE_EXTS)
             if os.path.splitext(p)[1].lower() in (".png", ".tga", ".bmp")]
    failures = 0
    for src in files:
        rel = os.path.relpath(src)
        if rel.startswith(".."):
            rel = os.path.basename(src)
        dst = os.path.join(out_dir, os.path.splitext(rel)[0] + ".png")
        ext = os.path.splitext(src)[1].lower()
        if ext == ".png" and shutil.which("oxipng"):
            cmd = ["oxipng", "-o", "2", "--out", dst, src]
        elif ext == ".png" and shutil.which("pngquant"):
            cmd = ["pngquant", "--quality=80-95", "--output", dst, src]
        elif ext in (".tga", ".bmp"):
            cmd = [sys.executable, "-c",
                   "from PIL import Image; import sys; "
                   "Image.open(sys.argv[1]).save(sys.argv[2], optimize=True)",
                   src, dst]
        else:
            print(f"skip (no converter installed): {src}")
            continue
        print(f"{'convert' if apply else 'would convert'}: {src} -> {dst}")
        if apply:
            os.makedirs(os.path.dirname(dst) or ".", exist_ok=True)
            if subprocess.run(cmd).returncode != 0:
                print(f"FAILED: {src}")
                failures += 1
            else:
                before, after = os.path.getsize(src), os.path.getsize(dst)
                print(f"  {human(before)} -> {human(after)}")
    if not files:
        print("no convertible textures found")
    return 1 if failures else 0


def convert_audio(roots, apply, out_dir):
    files = [p for p in collect(roots, AUDIO_EXTS)
             if os.path.splitext(p)[1].lower() == ".wav"]
    failures = 0
    for src in files:
        rel = os.path.relpath(src)
        if rel.startswith(".."):
            rel = os.path.basename(src)
        dst = os.path.join(out_dir, os.path.splitext(rel)[0] + ".ogg")
        if not shutil.which("ffmpeg"):
            print(f"skip (ffmpeg missing): {src}")
            continue
        cmd = ["ffmpeg", "-y", "-i", src, "-c:a", "libvorbis", "-q:a", "5", dst]
        print(f"{'convert' if apply else 'would convert'}: {src} -> {dst}")
        if apply:
            os.makedirs(os.path.dirname(dst) or ".", exist_ok=True)
            if subprocess.run(cmd, capture_output=True).returncode != 0:
                print(f"FAILED: {src}")
                failures += 1
            else:
                before, after = os.path.getsize(src), os.path.getsize(dst)
                print(f"  {human(before)} -> {human(after)}")
    if not files:
        print("no WAV files found")
    return 1 if failures else 0


def main(argv):
    if len(argv) < 2 or argv[1] not in ("audit", "textures", "audio"):
        print(__doc__)
        return 2
    command, args = argv[1], argv[2:]
    apply = "--apply" in args
    args = [a for a in args if a != "--apply"]
    out_dir = "build/compressed-assets"
    if "--out" in args:
        i = args.index("--out")
        if i + 1 >= len(args):
            print("--out needs a directory")
            return 2
        out_dir = args[i + 1]
        del args[i:i + 2]
    roots = args or DEFAULT_ROOTS
    if command == "audit":
        return audit(roots)
    if command == "textures":
        return convert_textures(roots, apply, out_dir)
    return convert_audio(roots, apply, out_dir)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
