"""Launch the real Blender authoring pipeline; ordinary builds use baked assets."""
from pathlib import Path
import os
import shutil
import subprocess

def main():
    blender = os.environ.get('BREACH_BLENDER') or shutil.which('blender')
    if not blender or not Path(blender).is_file():
        raise SystemExit('Set BREACH_BLENDER to Blender 4.5 blender.exe, or put Blender on PATH. '
                         'The committed game assets do not require an authoring rebuild.')
    script = Path(__file__).with_name('build_bodies.py')
    subprocess.run([blender,'--background','--factory-startup','--python',str(script)],check=True)

if __name__ == '__main__':
    main()
