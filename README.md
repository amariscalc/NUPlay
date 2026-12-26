# NUPlay Aurora

**Nintendo Switch 2 homebrew · 0.5.4 · [@amariscalc](https://github.com/amariscalc)**

Browse games by cover, inspect archive contents, play supported media and transfer files from a computer. Aurora keeps Switch 2, Switch 1 and emulated systems in separate collections. The action bar at the bottom changes with the current screen.

[Install](#install) · [Controls](#controls) · [Game folders](#game-folders) · [Transfers](#transfers) · [Build](#build) · [Troubleshooting](#troubleshooting)

![Switch 2 library with eight example covers, a navigation sidebar and contextual controls](docs/images/aurora-054-library.png)

*Interface previews on this page were rendered from Aurora's drawing code with sample data. They are not console captures.*

## Install

You need a Switch 2 with a working homebrew environment and an SD card. Use games and system files you are authorized to use.

1. Back up your saves, settings and existing Aurora installation.
2. Use the **-SD.zip** from the build below for Aurora and emulation. Switch 1 and Switch 2 game launching require separate loaders. Keep your existing installation if you use these features.
3. Extract the package at the root of the SD card. Merge the included `switch/` folder with the existing one. Keep hidden directories and avoid creating `switch/switch/`.
4. Launch `/switch/NUPlay/NUPlay.nro` from the homebrew menu. Choose a collection in the sidebar and press **Y** to refresh it.

For a first test, put a compatible Game Boy homebrew file in `/switch/GAMES/emulators/GB/`. Open **Emulators**, use **L/R** to select Game Boy, press **Y**, then select the title and press **A**.

## Controls

| Screen | Action |
| --- | --- |
| Library | Move with the D-pad or left stick. Press **A** to enter a section or open a selection. |
| Switch 2 | **A** opens the game page. **−** launches the selected title. |
| Game page | **L/R** changes tabs. Click the **right stick** for per-game settings. |
| Files and media | **A** opens details. Press **A** again to play a supported video when prompted. |
| Verification | **X** checks file hashes. **B** cancels an active check. |
| Switch 1 | **A** launches a title. **Y** refreshes the list. |
| Emulators | **L/R** changes systems. **A** launches the selected game. |
| Navigation | **B** closes details or returns to the library. **+** exits Aurora. |

Touch the sidebar, game cards or action bar directly. Experimental Joy-Con 2 mouse support uses the same touch targets.

## Game folders

All paths below start at `/switch/GAMES/`. Folder names identify the system. The extensions are examples that Aurora recognizes. Individual games may require extra files or specific emulator settings.

| Collection | Folder | Example formats |
| --- | --- | --- |
| Switch 2 | Library root | NUP |
| Switch 1 | `Switch1/` | NSP, NSZ, XCI |
| Game Boy and Game Boy Color | `emulators/GB/`, `emulators/GBC/` | GB, GBC |
| Game Boy Advance | `emulators/GBA/` | GBA |
| NES | `emulators/NES/` | NES, FDS |
| Super Nintendo | `emulators/SNES/` | SFC, SMC |
| Mega Drive | `emulators/MD/` | MD, GEN |
| Saturn | `emulators/SATURN/` | CUE, CHD, M3U |
| PlayStation | `emulators/PSX/` | CUE, CHD, PBP, M3U |
| PlayStation 2 | `emulators/PS2/` | ISO, CHD, CSO |
| PlayStation Portable | `emulators/PSP/` | ISO, CSO, PBP |
| Dreamcast | `emulators/DC/` | GDI, CDI, CHD |

Keep disc descriptors and the tracks they reference together. For a multi-disc playlist, preserve the paths written in the M3U file.

### Cover art

Both Switch collections share `/switch/GAMES/covers/`. For `Demo.nup`, use `covers/Demo.jpg`. Emulated systems use a separate covers folder per system, for example `/switch/GAMES/emulators/GBA/covers/Demo.png`. Restart Aurora after replacing artwork.

To find missing covers from a computer, mount the SD card and run the optional helper with your own SteamGridDB API key. Replace the example mount point with yours.

```bash
python3 AuroraExtras/catalog.py /mnt/e/switch/GAMES
```

## Settings

![Aurora settings showing library layout, transitions and the renderer for the next launch](docs/images/aurora-054-settings.png)

In **Settings**, press **A** to switch between covers and a list, **X** to toggle transitions and **Y** to choose the renderer for the next launch. The active renderer appears below the selection.

On a Switch 2 game page, click the right stick. Use **L/R** to select a profile, **Up/Down** to select an option and **Left/Right** to edit it. Press **A** to save or **B** to cancel. Economy, Balanced and Smooth set caps of 30, 40 and 60 FPS. Actual performance varies. Diagnostics enables the performance overlay.

## Transfers

![Transfer screen with USB MTP selected and the Start MTP touch target](docs/images/aurora-054-usb.png)

**USB / MTP** — Connect a data-capable USB cable. Open **Transfer**, press **X** to select USB / MTP and tap **Start MTP** on the touchscreen. Use the touch target if the physical A button does not respond. Wait for transfers to finish before leaving the screen or unplugging the cable.

**Wi-Fi / FTP** — Connect both devices to a trusted local network. Open **Transfer** and select Wi-Fi / FTP. Enter the displayed address in a passive-mode FTP client. The default port is `5000`. Keep the screen open until the transfer finishes, then return to the library and refresh.

> [!WARNING]
> The built-in FTP server accepts arbitrary login credentials. Use it only on a trusted network, never forward its port and leave Transfer when finished.

## Build

The main application embeds six cores. Game Boy and Game Boy Color share Gambatte. PSX, PSP and PS2 run as separate NROs. Dreamcast uses the Flycast core linked into a dedicated RetroArch NRO.

**Build scope.** The 0.5.4 console test used four newly built NROs together with the loaders, RetroArch and supporting files from the 0.5.3 SD package. The SD build now includes the six locally compiled NROs and RetroArch data. It omits the two external game loaders, games, BIOS files and keys. The new package still needs console testing.

### Requirements

- Linux or WSL with Bash, Python 3, Git and Docker.
- A local Docker image tagged `ounce-devkit` with devkitA64, libounce, Switch 2 portlibs, CMake, Ninja, Make and Python 3. The tested compiler was GCC 16.1.0.
- The complete 0.5.4 source tree, including populated dependencies in `third_party/`. See the [source revisions](docs/build/emulator-sources.tsv) and [submodule inventory](docs/build/emulator-submodules.txt).
- Network access for external emulator dependencies. Run all commands from the project root.

### Compile the application and emulators

```bash
JOBS=8 bash switch2.sh
```

The script compiles PSX and the built-in cores, checks their combined link, builds Aurora, PSP and PS2, then builds RetroArch and links Flycast into its own executable. Each run has its own directory under `build/`. Check the logs there if a step fails.

Outputs under `dist/`:

- `NUPlay-Aurora-0.5.4-components.zip` contains the six locally compiled NROs.
- `NUPlay-Aurora-0.5.4-SD.zip` adds RetroArch assets, database and info, notices, license texts and a disabled example plugin. PPSSPP embeds its assets in RomFS.
- `SHA256SUMS` covers both archives.

To package an existing components ZIP with its matching SHA256SUMS, run
`python3 scripts/package-sd.py` from the checkout. No compiler or previous NUPlay release is required for this step. The script caches the pinned RetroArch release under `build/downloads/` and verifies its size and SHA256 before reading the three data directories. All NROs come from the components ZIP. To use an existing copy, pass `--retroarch-zip /path/to/retroarch-switch2-v0.5.4.zip` or set `RETROARCH_ZIP`. See [the manifest](docs/build/external-dependencies.json) for the archive digest and license sources.

The earlier local comparison tool is available as `python3 scripts/package-reference.py /path/to/reference.zip`. Only this optional comparison requires a previous full installation archive.

Dreamcast follows [retroarch-s2 switch2-v0.5.4](https://github.com/NerdsMcGee/retroarch-s2/tree/424b87a773a5e6122903302d84abe5f22fe03cd2/switch2). Docker fetches that revision and [libretro/flycast](https://github.com/libretro/flycast/tree/6db95c11aba218bc5d0eecb1c7502a5114ae5bc3), applies the matching upstream patch and links the static core with the frontend. The separate vendored flyinghead static-library experiment remains available via `scripts/build-flycast-static.sh` in a fresh AURORA_RUN directory. The new NROs still need console validation.

```bash
(cd dist && sha256sum -c SHA256SUMS)
```

The PSP build caches SDL3 and FFmpeg in Docker. The PS2 build downloads and checks OunceVK 20261117.1 unless you set `OUNCEVK_DIR` to an unpacked copy. The console test used a local copy. The combined command still needs validation with a fresh checkout.

### Local eight-NRO test

Keep a trusted 0.5.4 reference ZIP and its matching SHA256SUMS in the same
directory. After building the six components, run:

```bash
python3 scripts/package-sd.py --local-reference /path/to/NUPlay-Aurora-0.5.4-PRUEBA-LOCAL.zip
(cd dist/local-test && sha256sum -c SHA256SUMS && cat validation.json)
```

This optional mode copies only the two external loader binaries and three
license notices from the reference. The six compiled binaries and pinned
RetroArch data remain the inputs for everything else. The local archive
stays under `dist/local-test/` and does not replace the regular SD ZIP.
It requires the original resource counts. Check the report before testing
on a backed-up card. See [the distribution review](docs/build/validation-status.md)
before sharing any binaries.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Empty collection | Check the folder and extension, then press **Y**. |
| Emulator shows “Not Installed” | Check the matching NRO under `/switch/NUPlay/emulators/` or the RetroArch installation for Dreamcast. |
| Missing PSP headers | Check `ext/aemu_postoffice/ext/enet/enet.h` and `ext/OpenXR-SDK/include/openxr/openxr.h` under `third_party/ppsspp-nx2/`. |
| Playback issues | The reference build linked FFmpeg from the Switch portlibs. Check the FFmpeg prefix in the build log when reporting playback problems. |

When [reporting an issue](https://github.com/amariscalc/NUPlay/issues), include the Aurora version, the selected system, steps to reproduce and the first relevant error. Remove personal information from logs.

## Credits and licensing

NUPlay Aurora is maintained by [@amariscalc](https://github.com/amariscalc). See [LICENSE](LICENSE) for the project's own code. Third-party components retain their own licenses. See [upstream notices](docs/licensing/UPSTREAM_NOTICES.md) and [license texts](docs/licensing/).


See [Third-party licenses](THIRD_PARTY_LICENSES.md) for licensing information.
