# NUPlay Aurora

**Nintendo Switch 2 homebrew · [@amariscalc](https://github.com/amariscalc)**

NUPlay Aurora brings retro gaming, game library browsing, homebrew organization, media playback and file transfer together in a unified graphical interface.

## Features

- Platform-based libraries with cover artwork and contextual controls.
- Integrated emulator cores and standalone emulator frontends.
- Separate Nintendo Switch and Nintendo Switch 2 collections.
- Archive inspection and file hash verification.
- Customizable library layout, transitions and renderer settings.
- Touch navigation and experimental Joy-Con 2 mouse support.
- Wi-Fi FTP and USB MTP file transfer.

## Emulators

| System | Emulator / core |
| --- | --- |
| Game Boy / Game Boy Color | Gambatte |
| Game Boy Advance | gpSP |
| NES | FCEUmm |
| Super Nintendo | Snes9x 2010 |
| Mega Drive / Genesis | Genesis Plus GX |
| Sega Saturn | Yabause |
| PlayStation | PCSX-ReARMed |
| PlayStation 2 | OunceSX2 / SW2PS2 |
| PlayStation Portable | PPSSPP |
| Dreamcast | Flycast / RetroArch |

Game Boy and Game Boy Color share a core. PSX, PSP and PS2 use separate NROs; Dreamcast uses a dedicated RetroArch executable with Flycast. Compatibility and performance vary by title.

## Nintendo Switch components

### Switch 1 loader

A separate external component associated with the Switch 1 collection.

### Switch 2 loaders

Separate external components associated with the Switch 2 collection, distinct from the emulator cores and Aurora itself.

These components have independent upstream dependencies and licensing requirements. Their provenance, runtime compatibility and redistribution permissions remain subject to review.

## Library and controls

Browse collections using the D-pad or left stick. Press **A** to open a selection, **Y** to refresh the library, **B** to return and **+** to exit Aurora. In Emulators, **L/R** changes systems. The contextual action bar displays available actions.

Emulator libraries use platform-specific directories under `/switch/GAMES/emulators/`:

| System | Directory | Example formats |
| --- | --- | --- |
| GB / GBC | GB / GBC | GB, GBC |
| GBA | GBA | GBA |
| NES | NES | NES, FDS |
| SNES | SNES | SFC, SMC |
| Mega Drive | MD | MD, GEN |
| Saturn | SATURN | CUE, CHD, M3U |
| PSX | PSX | CUE, CHD, PBP, M3U |
| PS2 | PS2 | ISO, CHD, CSO |
| PSP | PSP | ISO, CSO, PBP |
| Dreamcast | DC | GDI, CDI, CHD |

Keep disc descriptors and referenced tracks together. Per-system cover artwork can be stored in a `covers/` subdirectory using matching game filenames.

## File transfer

### FTP

Open Transfer and select Wi-Fi / FTP. Connect from a computer on the same trusted local network using the displayed address and port (default: 5000).

**Security warning:** the built-in FTP server accepts arbitrary login credentials and does not encrypt traffic. Never expose it to the internet; leave Transfer when finished.

### USB MTP

Connect a data-capable USB cable and select USB / MTP in Transfer. Use the Start MTP touch target if the physical A button does not respond. Wait for transfers to finish before disconnecting.

## Building from source

### Requirements

- Linux or Windows with WSL2.
- Git, Bash, Python 3 and Docker.
- Local Docker image tagged `ounce-devkit`, with devkitA64, libounce, Switch 2 portlibs and build tools.
- Complete source tree and sufficient disk space.
- Network access for external emulator dependencies.

### Checkout and environment

```bash
git clone https://github.com/amariscalc/NUPlay.git
cd NUPlay
docker image inspect ounce-devkit
python3 --version
```

The build system contains separate compilation stages for integrated cores, Aurora, PSP, PS2 and RetroArch/Flycast. See the [build documentation](docs/build/) and [source revisions](docs/build/emulator-sources.tsv) for dependency information.

### Build outputs

The application and emulator compilation stages generate:

- `NUPlay.nro`
- `nuplay-psx.nro`
- `nuplay-psp.nro`
- `nuplay-ps2.nro`
- `retroarch_switch.nro`
- `flycast_libretro_libnx.nro`

The build entry point is `switch2.sh`; compilation logs are stored under `build/`. Packaging is a separate concern: the current SD packaging changes have not passed the existing integration tests. See [validation status](docs/build/validation-status.md) for historical validation and distribution blockers.

Generated archives and checksum reports are stored under `dist/`. For an authorized package, verify integrity with:

```bash
cd dist
sha256sum -c SHA256SUMS
```

Checksums establish file integrity, not runtime compatibility or redistribution permission.

## Installation

Use an authorized distribution compatible with your homebrew environment. Back up your SD card and saves, preserve the supplied directory structure, and open the Aurora application through your homebrew menu.

Use only legally obtained games and system files. Commercial games, proprietary firmware, BIOS files and encryption keys are not provided.

## Repository structure

| Directory | Purpose |
| --- | --- |
| source/ | Main application source |
| third_party/ | External dependencies and components |
| scripts/ | Build and packaging scripts |
| patches/ | Dependency modifications |
| AuroraExtras/ | Additional interface features and resources |
| docs/ | Technical and licensing documentation |
| tests/ | Automated validation |
| build/ | Generated build files |
| dist/ | Generated archives |

## Troubleshooting

Check the Docker image, available disk space, dependencies and first relevant error in the build logs. For empty collections, check file extensions and platform directories and refresh the library.

When [reporting an issue](https://github.com/amariscalc/NUPlay/issues), include the version, selected system, reproduction steps and relevant logs. Remove personal information before sharing logs.

## License and credits

Maintained by **[@amariscalc](https://github.com/amariscalc)**.

The project's original code is covered by [LICENSE](LICENSE). Third-party components retain their own licenses. See [third-party licenses](THIRD_PARTY_LICENSES.md), [upstream notices](docs/licensing/UPSTREAM_NOTICES.md) and [license texts](docs/licensing/). Redistribution compatibility remains under review.

Thanks to the contributors behind libounce, ounce-devkit, RetroArch, Libretro, Gambatte, gpSP, FCEUmm, Snes9x, Genesis Plus GX, Yabause, PCSX-ReARMed, PPSSPP, OunceSX2, SW2PS2, Flycast, ounce-mtp, NX2 Flow and NX2 Relink.

NUPlay Aurora is an independent homebrew project and is not affiliated with or endorsed by Nintendo, Sony, Sega or other console manufacturers.
