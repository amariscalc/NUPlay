#!/usr/bin/env python3
"""Host contract test with a mock Con engine; no service or codec is used."""
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    exe = pathlib.Path(d) / "con_adapter"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread",
        "-I", str(ROOT / "tests/fixtures/con"), "-o", str(exe),
        str(ROOT / "ports/con-nx2/con_nx2.c"), str(ROOT / "tests/test_con_nx2.c")], check=True)
    subprocess.run([str(exe)], check=True)
