#!/usr/bin/env python3
"""Restore the existing game's sky, lighting and loading art from the offline bundle."""
import hashlib
from pathlib import Path
import zipfile

base = Path(__file__).resolve().parents[1]
expected = {
    'assets_ibl.ktx': 'd509cb4ae256051976509ced10399584ef211380efc083b57839576f40b888ca',
    'assets_skybox.ktx': '0a478239893d2bb72cea07973b1011eb3b4bd0f8228584a213cc67bb70c6186a',
    'loading_art.jpg': '960b6730cce7abf16cc716812dd02597070ce99b97091779b32c302bfe0928fc',
}
target = base / 'app/src/main/assets'
target.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(base / 'tools/assets/environment.zip') as archive:
    for name, digest in expected.items():
        data = archive.read(name)
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError('Environment asset checksum mismatch: ' + name)
        (target / name).write_bytes(data)
        print('Restored', name)
