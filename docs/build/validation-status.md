# Aurora 0.5.4 validation and distribution review

The maintainer built six components in stages with fixes applied between
runs. The final components archive at 03c6130 passed SHA256 and ZIP CRC
checks. This is not a recorded one-command build from a fresh checkout.
Earlier console testing used different binaries.

## Local verification

Run python3 tests/test_package_sd.py for offline synthetic tests. For real
files, follow the README and save the generated validation.json with the
tested commit and Docker image ID. The report records integrity, not origin
authentication, hardware performance or permission to redistribute.
Check the six NRO hashes against the build outputs. Test both launch paths
with authorized content on a backed-up card, then verify return to Aurora,
saves, audio, input and Dreamcast graphics. Record the results against the
exact archive digest. Do not publish a local reference archive.

## Binary release decision: hold

- Makefile.hybrid links Gambatte, gpSP, FCEUmm, Yabause, Genesis Plus GX
  and Snes9x2010 into NUPlay.nro. The first four directories ship GPLv2
  texts. Genesis Plus GX and Snes9x2010 impose non-commercial restrictions.
  Review GPLv2 sections 2, 3 and 6. Free distribution alone does not resolve
  the combined-work issue. Obtain applicable permissions or separate or
  omit incompatible components and review the resulting build before release.
- Check actual per-file license grants, including GPL version choices for
  the RetroArch and parallel-dc combination. Preserve modifications, build
  recipes, dependencies and exact corresponding source for distributed
  binaries. A license text or a link to a moving upstream branch is insufficient.
- Confirm the exact FFmpeg configure flags and matching sources for the static
  libraries used by Aurora, RetroArch and PPSSPP. Review relinking obligations,
  nonfree options and the devkit libraries. See https://ffmpeg.org/legal.html.
- The legacy notes describe the Switch 2 loader as MIT and the Switch 1
  derivative as GPL-2.0-or-later. They do not prove which sources produced
  the local binaries. Recover matching revisions, changes and build scripts
  before redistribution. Neither loader is built by switch2.sh. In particular
  the source/v29/switch1 tree and flow_paths.py are absent from this checkout.
- Review individual font, artwork, database and theme attributions, including
  PGF files, and verify any third-party source and share-alike requirements.
  Resource license snapshots do not establish provenance for every asset.

This technical review does not certify legal compliance.
