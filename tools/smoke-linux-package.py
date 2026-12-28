#!/usr/bin/env python3
"""Validate/extract a local deb without installing it or contacting suppliers."""
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile


def main():
    package = Path(sys.argv[1]).resolve(strict=True)
    root = Path(__file__).resolve().parents[1]
    archive = subprocess.check_output(["dpkg-deb", "--fsys-tarfile", str(package)])
    files = set()
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:") as tar:
        for entry in tar:
            name = entry.name.removeprefix("./")
            if not (entry.isfile() or entry.isdir()) or entry.uid != 0 or entry.gid != 0:
                raise RuntimeError("Unexpected package entry type/ownership")
            if ".." in Path(name).parts or name.startswith("/"):
                raise RuntimeError("Unsafe package path")
            expected = 0o755 if entry.isdir() or name in ("usr/bin/aiomon", "usr/bin/aiomon-cli") else 0o644
            if entry.mode != expected:
                raise RuntimeError("Unexpected package file permissions")
            if entry.isfile():
                files.add(name)
    allowed = {
        "usr/bin/aiomon", "usr/bin/aiomon-cli", "usr/share/applications/aiomon.desktop",
        "usr/share/doc/aiomon/LICENSE", "usr/share/doc/aiomon/QWeather-LICENSE.txt",
        "usr/share/doc/aiomon/THIRD_PARTY_NOTICES.md", "usr/share/doc/aiomon/user-guide.md",
    }
    if files != allowed:
        raise RuntimeError("Package file whitelist mismatch")
    tests = root / ".local/tests"
    tests.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix="deb-smoke-", dir=tests))
    subprocess.run(["dpkg-deb", "--extract", str(package), str(stage)], check=True)
    environment = dict(os.environ, QT_QPA_PLATFORM="invalid-no-gui-plugin")
    environment.pop("DISPLAY", None)
    environment.pop("WAYLAND_DISPLAY", None)
    cli = str(stage / "usr/bin/aiomon-cli")
    result = subprocess.run([cli, "sample", "--count", "3", "--interval-ms", "1000", "--json",
                             "--data-dir", str(stage / "unused-data")],
                            env=environment, capture_output=True, timeout=15, check=True)
    data = json.loads(result.stdout)
    if data.get("partial") is not False or len(data.get("samples", [])) != 3:
        raise RuntimeError("Extracted CLI did not return three valid final samples")
    if (stage / "unused-data").exists():
        raise RuntimeError("Read-only sampling unexpectedly created a data directory")
    print("PASS: deb root ownership, 0755/0644 modes, exact file whitelist and extracted headless CLI sampling (partial=false).")
    print("No package installation or provider access. Not clean-machine or target-desktop acceptance.")


if __name__ == "__main__":
    main()
