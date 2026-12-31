# Third-Party Licenses

## Project licensing

NUPlay Aurora is an independent homebrew project maintained
by @amariscalc and @Riky_Xerez and distributed free of charge.

The Unlicense applies exclusively to original NUPlay Aurora
contributions for which the project has the necessary rights.
It does not replace or override third-party licenses.

## Third-party components

NUPlay Aurora incorporates or interfaces with software
developed by independent open-source projects.

| Component | Purpose |
| --- | --- |
| Gambatte | Game Boy and Game Boy Color |
| gpSP | Game Boy Advance |
| FCEUmm | Nintendo Entertainment System |
| Genesis Plus GX | Mega Drive / Genesis |
| Snes9x2010 | Super Nintendo |
| Yabause | Sega Saturn |
| PCSX-ReARMed | PlayStation |
| PPSSPP | PlayStation Portable |
| SW2PS2 / OunceSX2 | PlayStation 2 |
| Flycast | Dreamcast |
| Toronja (Dekopon, Azahar) | Nintendo 3DS, GPL-2.0-or-later |
| SeedSwap 1.13.0 (Hinoaaaaaf212), changed | NUPlay's icon on the HOME menu, GPL-2.0-only |
| SW2 NRO Forwarder (ImDella) and nxflow_home (viejunerd) | NUPlay's icon on the HOME menu, GPL-2.0-only |
| ounce-hbloader, changed | The program inside that icon, ISC |
| nx2-flow's game loader 0.3.2 (Olmectron), changed | Starts Switch 1 games directly (experimental), MIT, with GPL-2.0-or-later USB code |
| RetroArch | External emulation frontend |
| libounce | Nintendo Switch 2 homebrew development |
| ounce-mtp | USB MTP file transfers |
| stb | Image processing |
| Zstandard | Data compression |
| FFmpeg | Multimedia processing |
| curl | Downloading game covers |
| Noto Sans JP | Japanese glyphs of the UI font (SIL OFL 1.1, docs/licensing/fonts/NotoSansJP-OFL.txt) |

Each component remains subject to its respective upstream
license and applicable copyright notices.

## Non-commercial components

Genesis Plus GX and Snes9x2010 contain code subject to
non-commercial licensing restrictions.

NUPlay Aurora is intended as a free, non-commercial
community project.

Nothing in the NUPlay Aurora license grants permission
to commercially exploit third-party components contrary
to their original licensing terms.

The compatibility of the current combined executable
with all applicable licenses remains under review.
This notice does not constitute a linking exception
or additional permission from upstream copyright holders.

## Source code and modifications

Third-party source revisions, available license texts,
build documentation and local modifications are documented
in the following directories:

- docs/licensing/
- docs/build/
- patches/

Distribution of third-party binaries must comply with
their respective source-code, notice and other licensing
requirements.

## Copyright and attribution

All third-party copyrights remain with their respective
authors and contributors.

NUPlay Aurora is not an official release of, affiliated
with, or endorsed by the upstream projects listed above.

## Maintainers

@amariscalc
https://github.com/amariscalc

@Riky_Xerez
https://github.com/RikyXerez


## Aurora SD resources

RetroArch for Switch 2, NerdsMcGee/retroarch-s2 switch2-v0.5.4
https://github.com/NerdsMcGee/retroarch-s2/releases/tag/switch2-v0.5.4
Flycast core, libretro/parallel-dc, with the RetroArch Switch 2 patch
https://github.com/libretro/parallel-dc/tree/6db95c11aba218bc5d0eecb1c7502a5114ae5bc3

The SD build selects files from these upstream resource collections as
packaged in the above release. Selected files are copied without editing.
Individual credits and terms in the collections continue to apply.

- RetroArch assets, Libretro contributors, CC BY 4.0
  https://github.com/libretro/retroarch-assets
- Libretro database, Libretro contributors, CC BY-SA 4.0
  https://github.com/libretro/libretro-database
- Libretro core info, The RetroArch team, MIT
  https://github.com/libretro/libretro-core-info

See licenses/sd/ and licenses/sources.json inside the NUPlay folder.
The license source links identify the texts used, not the revision of
every file in the release. The archive SHA256 pins the resource bundle.

## 0.5.4 binary distribution review

Aurora links Gambatte, gpSP, FCEUmm, Genesis Plus GX, Snes9x2010 and Yabause
into NUPlay.nro. The GPL and non-commercial terms in this combination remain
unresolved. PSX, PSP, PS2, 3DS and the RetroArch executables are separate.
The two optional local loaders are external inputs, not products of the
source build. Their exact corresponding sources have not been verified.
Do not treat the local package as cleared for public redistribution.
See docs/build/validation-status.md in the repository for the review.
