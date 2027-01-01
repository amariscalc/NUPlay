#!/usr/bin/env python3
"""Exercise the actual shared shelf and manager on synthetic SD fixtures."""
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as work:
    exe = pathlib.Path(work) / "catalog"
    subprocess.run(["cc", "-std=c11", "-o", str(exe), str(ROOT / "tests/test_cloud_catalog.c"), "-lz"], check=True)
    subprocess.run([str(exe)], cwd=work, check=True)
