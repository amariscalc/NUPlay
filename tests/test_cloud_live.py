#!/usr/bin/env python3
"""Opt-in real release check or install into an automatically removed test SD.
Requires C compiler, libcurl, zlib, OpenSSL development headers and internet.
No NRO is ever executed or distributed by this test.
"""
import argparse
import hashlib
import json
import pathlib
import subprocess
import tempfile
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCES = {
    0: ("nyathea/ouncetube", None),
    1: ("Sank-kab/KaiTube", None),
    2: ("mizuiroame/kaivideo", None),
    3: ("mizuiroame/kaiplayer", None),
    4: ("mizuiroame/kairadio", None),
    5: ("davidkalil10/green-nx_switch-2", None),
    6: ("davidkalil10/Switch2NOW", None),
    7: ("chiaki-ng/akira-ounce", "akira-ounce-"),
    8: ("davidkalil10/super-moonlight-nx2", "super-moonlight-nx2-"),
}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--install", action="store_true", help="Download and install current releases into a temporary directory")
    parser.add_argument("--replace", action="store_true", help="Repeat a live install with simulated old version metadata and check preservation")
    parser.add_argument("--zip", action="store_true", help="Also test ZIP paths for Akira and Moonlight (requires --install)")
    parser.add_argument("--group", choices=("cloud", "multimedia", "all"), default="cloud", help="Which shelf to test (default cloud)")
    parser.add_argument("--provider", type=int, choices=SOURCES, action="append", help="Restrict provider (repeatable); overrides --group")
    args = parser.parse_args()
    if (args.zip or args.replace) and not args.install:
        parser.error("--zip and --replace require --install")
    with tempfile.TemporaryDirectory(prefix="nuplay-cloud-live-") as tmp:
        path = pathlib.Path(tmp)
        exe = path / "cloud-live"
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-Wno-deprecated-declarations", "-Wno-unused-function", "-o", str(exe),
                        str(ROOT / "tests/test_cloud_live.c"), "-lcurl", "-lcrypto", "-lz"], check=True)
        selected = args.provider or [k for k in SOURCES if args.group == "all" or (k < 5) == (args.group == "multimedia")]
        for k in selected:
            sd = path / str(k)
            (sd / "switch/NUPlay").mkdir(parents=True)
            (sd / ".nuplay-test-root").touch()
            cmd = [str(exe), str(k), "install" if args.install else "check"]
            subprocess.run(cmd, cwd=sd, check=True)
            if args.replace:
                nro = next((sd / "switch").rglob("*.nro"))
                files = [nro] + list(nro.parent.glob("libcobalt.img"))
                hashes = {f: hashlib.sha256(f.read_bytes()).hexdigest() for f in files}
                settings = nro.parent / "nuplay-test-user-settings.txt"
                settings.write_text("synthetic user settings")
                subprocess.run([str(exe), str(k), "replace"], cwd=sd, check=True)
                assert all(hashlib.sha256(f.read_bytes()).hexdigest() == h for f, h in hashes.items())
                assert settings.read_text() == "synthetic user settings"
                print("Live update replacement verified, user settings preserved", flush=True)
            repo, prefix = SOURCES[k]
            if args.zip and prefix:
                # Supply the actual release JSON, retaining only the published ZIP asset,
                # to exercise the exact production parser and transaction's ZIP path.
                with urllib.request.urlopen(f"https://api.github.com/repos/{repo}/releases/latest", timeout=30) as f:
                    data = json.load(f)
                data["assets"] = [a for a in data["assets"] if a["name"].startswith(prefix) and
                                  a["name"].endswith(".zip") and not a["name"].endswith("-debug-symbols.zip")]
                if len(data["assets"]) != 1:
                    raise RuntimeError(f"Expected one compatible ZIP for {repo}")
                fixture = path / f"zip-{k}.json"
                fixture.write_text(json.dumps(data))
                nro = next((sd / "switch").rglob("*.nro"))
                direct_hash = hashlib.sha256(nro.read_bytes()).hexdigest()
                settings = nro.parent / "nuplay-test-user-settings.txt"
                settings.write_text("synthetic user settings")
                subprocess.run(cmd + [str(fixture)], cwd=sd, check=True)
                assert hashlib.sha256(nro.read_bytes()).hexdigest() == direct_hash
                assert settings.read_text() == "synthetic user settings"
                print("ZIP replacement matches direct NRO, user settings preserved", flush=True)

if __name__ == "__main__":
    main()
