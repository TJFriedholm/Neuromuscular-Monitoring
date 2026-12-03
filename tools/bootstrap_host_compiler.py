"""Extract a pinned portable host compiler into this workspace's ignored cache."""
import hashlib
import json
from pathlib import Path
import subprocess
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
URL = "https://github.com/skeeto/w64devkit/releases/download/v2.11.0/w64devkit-x64-2.11.0.7z.exe"
SHA256 = "54c2bb9962e8a30c8270e34c5efc3d5fee579f53087fa7d435b95fbba2af7b2b"
cache = ROOT / ".cache/toolchains"
cache.mkdir(parents=True, exist_ok=True)
archive = cache / "w64devkit-x64-2.11.0.7z.exe"
if not archive.exists():
    print("Downloading pinned w64devkit host compiler", flush=True)
    with urllib.request.urlopen(URL, timeout=120) as source, archive.open("wb") as target:
        while chunk := source.read(1024 * 1024):
            target.write(chunk)
actual = hashlib.sha256(archive.read_bytes()).hexdigest()
if actual != SHA256:
    raise SystemExit(f"Host compiler archive SHA-256 mismatch: {actual}; nothing executed")
print("Archive checksum verified", flush=True)
# Treat the self-extracting release as an archive; never execute its installer.
subprocess.run([r"C:\Program Files\7-Zip\7z.exe", "x", str(archive), f"-o{cache}", "-y", "-bso0"],
               stdin=subprocess.DEVNULL, check=True)
version = subprocess.run([str(cache / "w64devkit/bin/g++.exe"), "--version"],
                         stdin=subprocess.DEVNULL, capture_output=True, text=True, check=True).stdout
report = {"url": URL, "sha256": actual,
          "published_checksum": "https://github.com/skeeto/w64devkit/releases/expanded_assets/v2.11.0",
          "version": version, "installation": ".cache/toolchains/w64devkit"}
(ROOT / "validation/host-compiler.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
print(version, flush=True)
