"""Fetch original CC0 material sources at 2K for the Unity presentation.
Uses only the color, OpenGL normal, roughness, AO, displacement and metalness maps.
Original native assets remain unchanged. Run from any directory; no dependencies.
"""
import concurrent.futures
import hashlib
import io
import json
from pathlib import Path
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / "unity/Assets/Breach/Art/Textures/World"
SETS = {"ground": "Ground079S", "asphalt": "Asphalt026C", "concrete": "Concrete036",
        "metal": "MetalPlates001", "wood": "Planks023A", "sand": "Fabric066"}
CHANNELS = {"Color": "color", "NormalGL": "normal", "Roughness": "rough",
            "AmbientOcclusion": "ao", "Displacement": "height", "Metalness": "metallic"}

def fetch(pair):
    key, asset = pair
    folder = DEST / key
    folder.mkdir(parents=True, exist_ok=True)
    provenance = folder / "source.json"
    if provenance.exists():
        data = json.loads(provenance.read_text())
        if all((folder / f).exists() and hashlib.sha256((folder / f).read_bytes()).hexdigest() == sha
               for f, sha in data["sha256"].items()):
            print(key + ": already fetched", flush=True)
            return
    url = "https://ambientcg.com/get?file=" + asset + "_2K-JPG.zip"
    req = urllib.request.Request(url, headers={"User-Agent": "BREACH-Unity-material-import/1.0"})
    with urllib.request.urlopen(req, timeout=120) as response:
        payload = response.read()
    checksums = {}
    with zipfile.ZipFile(io.BytesIO(payload)) as archive:
        for channel, target in CHANNELS.items():
            matches = [n for n in archive.namelist() if n.endswith("_" + channel + ".jpg")]
            if not matches:
                if target in ("color", "normal", "rough", "height"):
                    raise RuntimeError(asset + ": required map missing: " + channel)
                continue
            data = archive.read(matches[0])
            name = target + ".jpg"
            (folder / name).write_bytes(data)
            checksums[name] = hashlib.sha256(data).hexdigest()
    provenance.write_text(json.dumps({"asset": asset, "resolution": "2K", "license": "CC0-1.0",
        "source": "https://ambientcg.com/a/" + asset, "download": url,
        "sha256": checksums}, indent=2) + "\n")
    print(key + ": fetched " + str(len(checksums)) + " maps", flush=True)

if __name__ == "__main__":
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(fetch, SETS.items()))
