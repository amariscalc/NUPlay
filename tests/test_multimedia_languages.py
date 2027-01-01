#!/usr/bin/env python3
"""Offline coverage for the Multimedia manager's English/Spanish/Japanese interface."""
import json
import pathlib
import re
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
V = ROOT / "source/v29"
PAIR = re.compile(r'\{"((?:[^"\\]|\\.)*)","((?:[^"\\]|\\.)*)"\}')

# Dynamic labels (ternaries, phase status, error messages and main-screen controls)
# are listed explicitly because they do not appear as a direct T("...") call.
DYNAMIC = {
    "Cloud Gaming", "Cloud streaming", "Own PS4 or PS5 required", "PC with Sunshine required", "In development",
    "PS Plus cloud streaming is not available yet", "Checking cloud updates...",
    "Checking app updates...", "Cloud updates available", "App updates available",
    "Unofficial client; own account required", "Verify Switch 2 build",

    "A Open", "A Install", "A Update", "X Manage", "Y Check all", "B Home",
    "Videos", "Music", "Radio", "Not Installed", "Installed",
    "Repair", "Update available", "Up to date", "Newer version",
    "Version unknown", "No compatible release", "Check failed",
    "Some update checks failed", "No updates available",
    "Checking multimedia updates...", "Current version", "Latest version",
    "Download size", "Free space", "Integrity", "Size and NRO validation",
    "Installed version unknown; confirm replacement", "No newer version",
    "Multimedia updates available", "%u selected / %s", "%d / %d installed",
    "Preparing download", "Downloading...", "Verifying SHA-256...",
    "Verifying package...", "Extracting ZIP...", "Installing...", "Stopping...",
    "Speed", "Elapsed", "Time remaining",
    "Installation completed", "Stop FTP and USB transfer before installing",
    "Application changed; check again", "Installed; check multimedia.log for cleanup",
    "Installation failed", "Cannot prepare installation", "Installation recovery failed",
    "Not enough space on the SD card", "Cannot verify release checksum",
    "Cannot write to the SD card", "Download failed or incomplete", "SHA-256 mismatch",
    "Cancelled", "Unsupported or unsafe ZIP package", "ZIP extraction failed",
    "Invalid NRO executable", "Installation failed; check multimedia.log",
    "Network unavailable", "Cannot start background task",
    "The program is no longer there: press Y",
    "Current loader does not support next-load (start from hbmenu)",
}

def table(path):
    return dict(PAIR.findall(path.read_text(encoding="utf-8")))

def main():
    es, ja = table(V / "lang.h"), table(V / "lang_ja.h")
    keys = set(DYNAMIC)
    for name in ("media.h", "media_manager_ui.h", "media_manager_net.h"):
        source = (V / name).read_text(encoding="utf-8")
        keys.update(re.findall(r'\bT\("([^"]+)"\)', source))
        keys.update(re.findall(r'\bmedia_result_set\("([^"]+)"\)', source))
        keys.update(re.findall(r'\bmedia_pair\(\d+,\s*"([^"]+)"', source))
        keys.update(re.findall(r'\bstrcpy\((?:j->error|mm_job.error),\s*"([^"]+)"\)', source))
    assert keys <= es.keys(), sorted(keys - es.keys())
    assert keys <= ja.keys(), sorted(keys - ja.keys())
    # Formatting placeholders must preserve the type and order for snprintf.
    def formats(s):
        return re.findall(r"%[-0-9.]*([a-zA-Z%])", s)
    for key in keys:
        assert formats(key) == formats(es[key]), key
        assert formats(key) == formats(ja[key]), key
    glyph_table = re.search(r'ja_codes\[\]\s*=\s*\{([^}]+)\}', (V / "font_ja.h").read_text(encoding="utf-8"), re.S)
    assert glyph_table
    glyphs = set(map(int, re.findall(r"\d+", glyph_table[1])))
    for key in keys:
        missing = {c for c in ja[key] if ord(c) >= 0x2e80 and ord(c) != 0x3000
                   and not 0xff01 <= ord(c) <= 0xff5e and ord(c) not in glyphs}
        assert not missing, (key, missing)
    # Exercise the actual T() lookup in all three language modes, not a second implementation.
    def lit(s):
        return json.dumps(s, ensure_ascii=False)
    rows = ",\n".join("{" + ",".join(map(lit, (key, es[key], ja[key]))) + "}" for key in sorted(keys))
    program = '#include <assert.h>\n#include "lang.h"\nstatic const char *cases[][3]={\n' + rows + '\n};\n' + """
int main(void){
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);i++){
        ui_lang=LANG_EN; assert(!strcmp(T(cases[i][0]),cases[i][0]));
        ui_lang=LANG_ES; assert(!strcmp(T(cases[i][0]),cases[i][1]));
        ui_lang=LANG_JA; assert(!strcmp(T(cases[i][0]),cases[i][2]));
    }
    return 0;
}
"""
    with tempfile.TemporaryDirectory() as work:
        source = pathlib.Path(work) / "languages.c"
        exe = pathlib.Path(work) / "languages"
        source.write_text(program, encoding="utf-8")
        subprocess.run(["cc", "-std=c11", "-I", str(V), str(source), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print(f"Multimedia: {len(keys)} interface strings in EN/ES/JA; Japanese glyph and lookup checks PASS")

if __name__ == "__main__":
    main()
