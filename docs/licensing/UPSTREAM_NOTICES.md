# Upstream attribution and historical build notes

**Aurora 0.5.4 correction.** The material below preserves earlier credits and
license terms. Its build commands, file layout, loader revisions and claims
about separate executables describe older versions. For the current binary
layout and unresolved distribution issues see docs/build/validation-status.md
and THIRD_PARTY_LICENSES.md in the source repository. In particular, six cores
are now linked into Aurora and RetroArch and Flycast are built from source.
The two external loaders are optional local inputs with unverified provenance.

## Historical notices

## nx2-flow's game loader (Olmectron, MIT)
https://github.com/Olmectron/nx2-flow, pinned commit 189e85fd9cc8c291eff2ad361f9a30c3c6bb7ca6 (release 0.2.6, loader 0.1.7).
- The build script fetches that commit (git, verified by hash and by the Olmectron MIT license in loader/LICENSE) and builds `loader/` with its own tools/build_loader.py in the ounce-devkit Docker image, producing `nx2-game.nro`.
- Before building, flow_paths.py makes small exact-text changes so the loader uses NUPlay's folders:
  - The game folder is `/switch/GAMES/.nx2/<title id>` instead of `/nx2-flow/<title id>`, and `next.txt` lives in `/switch/GAMES/.nx2/`.
  - The in-game menu's title reads NUPlay, and its version is marked `0.1.7-nuplay`.
  - With `debug` in a game's folder, every request to the game's saved data is written to its log.
  - The changed loader remains under Olmectron's MIT license; its text ships as NX2_FLOW_LICENSE_MIT_Olmectron.txt.
- Only the loader is used in NUPlay and in the game loader. nx2-flow's menu (GPL-2.0-or-later) is not part of NUPlay: some of its code
  is part of NUPlay Switch 1, a program of its own (below).
- NUPlay itself does not link the loader. It starts it through hbmenu's next-load API, with the arguments the loader's docs/layout.md describes.

## Switch 1 games started directly (nuplay-direct.nro, inside NUPlay.nro): nx2-flow's game loader (Olmectron, MIT)
https://github.com/Olmectron/nx2-flow, pinned commit e4f12c1e2d3b2a3b335f58200845f58c4d4df7c5 (loader 0.3.2), in its own folder
(third_party/nx2-flow-loader, with what NUPlay changed in NUPLAY_CHANGES.md). It is built with nx2-flow's menu/source/usb
(GPL-2.0-or-later), so the program as a whole is shared under GPL-2.0-or-later. NUPlay writes it to the card and starts it as a
separate program; it is not linked with NUPlay. It starts the Switch 2 games as well.
What it does for some of those games comes from N Launcher's tools/runtime_patches.py (https://github.com/davidkalil10/n-launcher,
MIT, Copyright (c) 2026 David Kalil Braga) and S2-Loader (https://github.com/flex36ty/S2-Loader, MIT): the list is in
NUPLAY_CHANGES.md. Their license is the MIT text below.

## Dumping a cartridge (source/v29/dump.h, dump_console.h)
NUPlay's own code. The NUP file is written from the format's specification (https://github.com/a55uka/nup, SPEC.md, MIT). How the
console gives a game's files to homebrew was learnt from kaiHEN's documentation, and from YADT (https://github.com/porwao/YADT,
GPL-3.0) and KaiDump: no code of either is in NUPlay. It uses libkaihen's header (ISC). No key and no game file is part of it.

## Copy of the NAND (source/v29/nand.h)
NUPlay's own code. Which partitions a Switch 2 lets be read was learnt from cheeky-nands (https://github.com/s8n/cheeky-nands, MIT);
no code of it is in NUPlay.

## NUPlay Switch 1 (switch1/nuplay-switch1.nro): nx2-flow's menu code (Olmectron, GPL-2.0-or-later)
https://github.com/Olmectron/nx2-flow, pinned commit 31751b73660212e32d2559f2358077d3b5b545f7 (release 0.3.2), in its own folder
(third_party/nx2-flow-s1: the game loader's pin above is unchanged).
- The program that unpacks and starts Switch 1 games (NSP, NSZ, XCI, XCZ) through kaiHEN's LayeredFS is built from nx2-flow's
  `menu/source/extract.cpp` (its unpacker), `menu/source/lfs/` (its start in place of an installed title, shared with nx2-layered;
  `lfs_core.h` and `lfs_donor.h` are under Olmectron's MIT license, the rest GPL-2.0-or-later) and `menu/source/nup.cpp`, with the
  loader's `nupparts.h`, `nup_title.h` and zstd decompressor (BSD).
- `s1_extract.py` makes exact-text changes to extract.cpp: NSZ and XCZ files (their NCZs read as NCAs by NUPlay's `ncz.h`) and files in
  parts (`.001`, `.002`...). `s1_main.cpp` is NUPlay's front end. Both, and the program, are GPL-2.0-or-later.
- It is a separate program, which NUPlay only starts through hbmenu's next-load API (as it starts its emulators); NUPlay is not
  linked with it. Its license ships as `switch1/NUPLAY_SWITCH1_LICENSE_GPL-2.0.txt` and its complete source as
  `switch1/nuplay-switch1-source.tar.gz`, beside it.
- The NCZ format (nsz's, https://github.com/nicoboss/nsz) is read by code written for NUPlay; no code of nsz is used.
- No key, game or file of Nintendo's is included: a game is opened with the user's own prod.keys, on the console.

## NX2 Relink (Olmectron, MIT)
https://github.com/Olmectron/nx2-relink, pinned commit ba1df2b30d662d2d6b991476e287aa4c7374e1e8.
- NUPlay's source/v29/zbic.h is a bounded C adaptation of tools/zbic.py, and source/v29/relink_plan.h is a C port of the analysis functions of tools/relink.py.
- The script's older one-port-per-game options (--port, --nup-loader) fetch that commit and build ports with its tools at build time.
- Its license text ships as NX2_RELINK_LICENSE_MIT_Olmectron.txt.

Both projects carry the same license:

MIT License

Copyright (c) 2026 Olmectron

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## The emulators' cores (libretro's): the Emulators section only
NUPlay's emulators (`emulators/nuplay-<core>.nro`) are each NUPlay's own front end (retro.c, amariscalc) linked with one libretro core. The build script fetches each core at its pinned commit (git, verified by hash and by its license file) and builds it with its own Makefile for libnx, in the ounce-devkit Docker image.

| Program | Core | Pinned commit | License |
|---|---|---|---|
| `nuplay-psx.nro` | PCSX-ReARMed, https://github.com/libretro/pcsx_rearmed | 830e0d7cc37e0437efca0298a1de2664ce007586 | GPL-2.0 |
| `nuplay-gb.nro` | Gambatte, https://github.com/libretro/gambatte-libretro | b14881d382d251c75dcf465ccc9e0f1e1bb39ca9 | GPL-2.0 |
| `nuplay-gba.nro` | gpSP, https://github.com/libretro/gpsp | 5819380c2ffb0900219d700a382ee68c464ebb99 | GPL-2.0 |
| `nuplay-nes.nro` | FCEUmm, https://github.com/libretro/libretro-fceumm | fb919fb6fa881aaa6279b765d480220579e5c606 | GPL-2.0 |
| `nuplay-md.nro` | Genesis Plus GX, https://github.com/libretro/Genesis-Plus-GX | 51348f65738b0c75f4b8b4488fbc67645e3769af | its own: non-commercial (copies may be given, never sold) |
| `nuplay-snes.nro` | Snes9x 2010, https://github.com/libretro/snes9x2010 | 82904a95e9bab2c3e63395e4b9ece8fdca8b785d | Snes9x's own: non-commercial (copies may be given, never sold) |
| `nuplay-saturn.nro` | Yabause, https://github.com/libretro/yabause | 8926b0c6c347f8c5c755911ddb0ac695420ffbf8 | GPL-2.0 |

The PlayStation 2 and PSP emulators are whole programs of their authors, built by the script from their source at pinned commits (fetched the same way), with the small exact-text changes of `ext_front.py` (NUPlay starts them with the game and they go back to it; their name in hbmenu; the PSP one doesn't update itself):

| Program | Built from | Pinned commit | License |
|---|---|---|---|
| `nuplay-ps2.nro` | SW2PS2 by Rodpad, https://github.com/Rodpad/SW2PS2, with its core OunceSX2 (ARMSX2 / PCSX2 lineage), https://github.com/nyathea/OunceSX2, at the commit SW2PS2 names (its `patches/upstreams.txt`), changed by SW2PS2's `patches/ouncesx2.patch` | da39153a1dafba0e03bf75a365233e3c687ce9ff | GPL-3.0 (the libraries it links keep theirs: its `romfs/licenses/`, inside the program) |
| `nuplay-psp.nro` | PPSSPP-nx2 by David Kalil Braga (PPSSPP, NaGaa95's Switch port), https://github.com/davidkalil10/ppsspp-nx2, with its submodules at the commits it names | 40a70550387d2d37b0eaa3834f7b2d48b843db68 | GPL-2.0 or later (its parts keep theirs) |

The Dreamcast is played with a program NUPlay neither builds nor ships: RetroArch for Switch 2's Flycast core (https://github.com/NerdsMcGee/retroarch-s2, GPL-3.0), installed by the player. NUPlay only starts it with the game chosen.

- psx_core.py makes small exact-text changes to PCSX-ReARMed before the build:
  - The recompiler publishes only the code it wrote through kaiHEN's JIT (libkaihen's kaihenJitPublishRanges).
  - The interpreter is used from the start when the console gives no JIT.
- **Each emulator program is under its core's license.** The license texts ship beside them (`emulators/<CORE>_LICENSE*.txt`).
  - A `--pack` zip carries their complete source in `emulators/source/`: each core at its commit, retro.c, font.h, psx_core.py, Makefile.emu, build.sh, CORES.txt and BUILD.txt.
- NUPlay itself links none of them. NUPlay starts each as a separate program through hbmenu's next-load API.
- The cores include libretro-common (MIT) and, in places, libchdr (BSD), LZMA SDK (public domain), Zstandard (BSD), zlib, miniz (MIT) and Tremor (BSD). Their notices are in their source.
- NUPlay's own screens are written in Figtree (The Figtree Project Authors, https://github.com/erikdkennedy/figtree) and their AURORA wordmark in Julius Sans One (LatinoType, https://fonts.google.com/specimen/Julius+Sans+One), both under the SIL Open Font License 1.1 (`docs/licensing/fonts/`); DejaVu Sans draws the few characters Figtree lacks. scripts/make_ui_font.py turns them into source/v29/font_ui.h.
- The Emulators section's icons are NUPlay's own (make_emu_icons.py: shapes and DejaVu Sans Bold text, no console maker's logo or artwork).
- `--covers` fetches box fronts from libretro's thumbnails (https://github.com/libretro-thumbnails) to the player's own card. They are not part of NUPlay and are never packed.

## Other libraries in the built programs

The programs the script builds (NUPlay and the game loader) are linked with libraries whose own licenses apply when the programs are shared:

- **Zstandard** (Meta Platforms, Inc. and contributors), BSD license: https://github.com/facebook/zstd
- **FFmpeg** (NUPlay only, WebM playback), LGPL 2.1 or later, or GPL, depending on how the devkit's build was configured: https://ffmpeg.org/legal.html
- **stb_image** (NUPlay only, when the devkit has no libjpeg/libpng), public domain / MIT: https://github.com/nothings/stb
- **libnx / libounce** (devkitPro toolchain), ISC-style license.
- **libkaihen** (NUPlay PSX, kaiHEN's JIT provider, https://github.com/ouncebrew/kaihen), ISC license.
- **Mesa** (the game loader's EGL/OpenGL ES, from the ounce-devkit image), MIT license: https://docs.mesa3d.org/license.html
