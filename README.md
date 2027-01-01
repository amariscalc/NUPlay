<p align="center"><img src="docs/images/aurora.svg" width="100%" alt="NUPlay Aurora"></p>

<p align="center">
  <strong>Nintendo Switch 2 homebrew</strong> &nbsp; · &nbsp; <a href="VERSION">v0.6.0</a> &nbsp; · &nbsp; <a href="https://github.com/amariscalc">@amariscalc</a> &nbsp; · &nbsp; <a href="https://github.com/RikyXerez">@Riky_Xerez</a><br>
  <a href="docs/README.es.md">Español</a> &nbsp; · &nbsp; <a href="#quick-start">Quick start</a> &nbsp; · &nbsp; <a href="#emulators">Emulators</a> &nbsp; · &nbsp; <a href="#controls">Controls</a> &nbsp; · &nbsp; <a href="#build">Build</a> &nbsp; · &nbsp; <a href="#transfer">Transfer</a>
</p>

**NUPlay Aurora** puts your collection on a shelf. Flip from Game Boy to Dreamcast with the shoulder buttons, tap a cover to select it, or open a Switch 2 archive to browse its files, preview media and check its integrity.

## Quick start

1. [Build Aurora](#build) or start with a trusted SD package. Back up your card and saves before updating.
2. Extract **`NUPlay-Aurora-0.6.0-SD.zip`** at the root of your microSD. Merge the `switch/` folder and keep hidden directories. You should have `/switch/NUPlay/NUPlay.nro`.
3. Open Aurora from **hbmenu** in a compatible Switch 2 homebrew environment. The first launch creates the system folders.
4. Add your own games and artwork. Open **Emulators**, choose a system with <kbd>L</kbd> / <kbd>R</kbd> and press <kbd>Y</kbd> to refresh.

### Your first cover

```text
switch/GAMES/emulators/GBA/
├── Starlight.gba
└── covers/
    └── Starlight.png
```

Match the cover to the game's name. Aurora checks `covers/` first, then looks beside the game, then for `cover.png` or `cover.jpg` inside a game's own folder. Both Switch collections share `/switch/GAMES/covers/`.

You can also download it on the console: on a game of **Emulators**, <kbd>X</kbd> and **Download cover** (or <kbd>−</kbd> on its file in the file browser). NUPlay looks for it by the name of the game in [libretro-thumbnails](https://github.com/libretro-thumbnails/libretro-thumbnails) and shows it to you before saving it in `covers/`. It needs an Internet connection. A **Switch 2** game has the same option: its icon is looked for at [nlib](https://github.com/ghost-land/nlib-api) by the number of the game, read from its NUP.

For a picture of your own, choose **Add cover from the SD card** in the same menu and find a PNG or JPG. NUPlay keeps a square copy in `/switch/NUPlay/covers/`, which goes before any other, and leaves your picture as it is. **Restore original cover** takes it away; for a Switch game with a cover of its own, one in `covers/` is set aside too (as `.old`).

## Emulators

Each folder below lives under **`/switch/GAMES/emulators/`**. Aurora scans the folder and one level below it. The extensions are examples the browser recognizes. Compatibility varies by title.

| System | Folder | Core | Formats | Runs in |
| --- | --- | --- | --- | --- |
| Game Boy | `GB` | Gambatte | GB, DMG | Aurora |
| Game Boy Color | `GBC` | Gambatte | GBC, GB | Aurora |
| Game Boy Advance | `GBA` | gpSP | GBA | Aurora |
| NES | `NES` | FCEUmm | NES, FDS, UNIF | Aurora |
| Super Nintendo | `SNES` | Snes9x 2010 | SFC, SMC | Aurora |
| Mega Drive / Genesis | `MD` | Genesis Plus GX | MD, GEN, SMD | Aurora |
| Sega Saturn | `SATURN` | Yabause | CUE, CHD, M3U | Aurora |
| PlayStation | `PSX` | PCSX-ReARMed | CUE, CHD, PBP, M3U | PSX NRO |
| PlayStation 2 | `PS2` | OunceSX2 / SW2PS2 | ISO, CHD, CSO | PS2 NRO |
| PSP | `PSP` | PPSSPP | ISO, CSO, PBP | PSP NRO |
| Dreamcast | `DC` | Flycast | GDI, CDI, CHD | RetroArch |
| Nintendo 3DS | `3DS` | Toronja | 3DS, CCI, CXI, 3DSX | 3DS NRO |

**Nintendo 3DS** · Use your own, already decrypted dumps: Aurora marks each game as encrypted or decrypted and does not open the encrypted ones. The top screen is large, with the bottom one beside it. Click the <kbd>right stick</kbd> to swap them and hold it to change the layout. Touch the bottom screen with a finger or, after clicking the <kbd>left stick</kbd>, with a pointer moved by the right stick. <kbd>+</kbd> and <kbd>-</kbd> together open the menu, and leaving the game goes back to Aurora. Saves and settings are in `/switch/toronja/`. USB drives are turned off in this emulator: they left the console on a black screen after closing it with HOME.

> [!TIP]
> Keep disc tracks beside their CUE file. Aurora can group `Orbit (Disc 1).chd` and `Orbit (Disc 2).chd` into a single `Orbit.m3u` playlist on the card. Use `covers/Orbit.png` for the whole set.

<details>
<summary>Artwork tools and extra systems</summary>

With the card mounted on your computer, run the [catalog assistant](AuroraExtras/catalog.py) from the repository root. Replace the mount path below. The assistant skips existing covers and prompts for your personal SteamGridDB API key when needed.

```bash
python3 AuroraExtras/catalog.py /mnt/e/switch/GAMES
```

Aurora accepts up to two additional systems. Copy `/switch/NUPlay/plugins/example.ini.disabled` to a new `.ini` file, set `enabled = true` and edit the [example fields](AuroraExtras/plugins/example.ini). Use a unique tag of 2–6 uppercase letters or digits and a trusted NRO that accepts a game path as its argument. Restart Aurora to reload the list.

</details>

## Controls

Use the D-pad, either stick or touch screen to move through the sidebar, the tabs and every screen. Going left past the first item returns to the sidebar. Aurora starts in Spanish: change it in **Ajustes** (Settings), first row. The bottom bar shows the actions available on each screen. Joy-Con 2 mouse support is experimental.

| Where | Controls |
| --- | --- |
| Home | The last games played and your favourites, from every console · <kbd>A</kbd> Play · <kbd>X</kbd> Options |
| Any game | <kbd>X</kbd> Options: play, add to favourites, or delete it from the card (saves are kept) |
| Library | <kbd>A</kbd> Open or play · <kbd>Y</kbd> Refresh · <kbd>B</kbd> Home · <kbd>+</kbd> Exit Aurora |
| Emulators | <kbd>L</kbd> / <kbd>R</kbd>, or up to the row of systems, Change system · <kbd>A</kbd> Play |
| Integrated cores and PSX | Press both sticks together or tap the screen for save states, picture settings and **Back to NUPlay** |
| Dump game | <kbd>A</kbd> Dump · <kbd>B</kbd> Cancel while it dumps |
| Switch 2 details | <kbd>L</kbd> / <kbd>R</kbd> Browse tabs · <kbd>R3</kbd> Game settings · <kbd>X</kbd> Verify SHA-256 on **Integrity** |
| Settings | Up / down and <kbd>A</kbd> Language (Spanish, English or Japanese; asked the first time NUPlay opens), covers or list, animations (the opening too, which any button skips), renderer and [NUPlay's icon on the HOME menu](home-icon/README.md) · <kbd>X</kbd> Animations · <kbd>Y</kbd> Change renderer on next launch |

## Multimedia

The apps for YouTube, video, music and radio that are on the card, each with its own icon. <kbd>A</kbd> opens one, and leaving it goes back to hbmenu. Aurora does not bundle them: select an uninstalled app and press <kbd>A</kbd> to download its latest compatible stable release from its official GitHub repository, after confirmation.

- It recognises [OunceTube](https://github.com/nyathea/ouncetube) and [KaiTube](https://github.com/Sank-kab/KaiTube) (YouTube), [KaiVideo](https://github.com/mizuiroame/kaivideo), [KaiPlayer](https://github.com/mizuiroame/kaiplayer) and [KaiRadio](https://github.com/mizuiroame/kairadio) in `/switch/` or in a folder of their own inside it.
- Any other Switch 2 NRO appears too if you copy it to `/switch/NUPlay/multimedia/`.
- To change an icon, put a PNG or JPG with the NRO's name in that folder, such as `ouncetube.png`.
- On startup Aurora checks the five official repositories in a background thread. If an installed version is older, the update dialog lists current and new versions and download sizes. <kbd>X</kbd> toggles the individual selection, <kbd>A</kbd> installs the selected updates in sequence, and <kbd>B</kbd> defers them. No download is installed without confirmation.
- In Multimedia, <kbd>X</kbd> checks/manages the selected official app, and <kbd>Y</kbd> refreshes the library and checks all five. Custom NROs remain launchable but are not automatically managed. An unknown installed version is only replaced after explicit confirmation; newer versions are not downgraded.
- Official NRO assets are installed directly; ZIP assets are downloaded temporarily and only the recognised executable and required companion files are extracted. OunceTube requires both `ouncetube.nro` and `libcobalt.img`. The archive and staging files are removed after the operation.
- The confirmation shows current/latest versions, package size, free space and available checksum. The download shows received bytes, percentage, speed, elapsed time, estimated remaining time, and verification/extraction/installation phases. Cancel during download or extraction; the final replacement is intentionally not interruptible.
- HTTPS and official release asset URLs are required. SHA-256 is checked when GitHub supplies the asset digest or a SHA256SUMS manifest is available, otherwise size and NRO validation are used (ZIP entries also have CRC checks). Installations are staged beside their destinations, and interrupted replacements are recovered on the next scan. Existing app settings are not deleted. Stop active FTP/USB transfer before installing. Errors are recorded in `/switch/NUPlay/multimedia.log`.
- Releases that have no uniquely identifiable supported asset are not installed. ZIP extraction is limited to stored/deflate packages and the known required files; unknown companion layouts, encryption, or ZIP64 are not accepted. The app still runs as a separate NRO and exits to hbmenu.

Offline manager tests (Linux/WSL, C compiler and zlib development headers): `python3 tests/test_multimedia.py`.


## Your own game folders and the file browser

<kbd>ZL</kbd> in Switch 2, Switch 1 or an emulator opens a browser at the root of the card, to choose the folder of that system's games. The first row of the root uses the root of the card itself; for an emulator, only the games loose in it are listed, not those in its folders.

- <kbd>A</kbd> opens a folder, <kbd>B</kbd> goes up, <kbd>X</kbd> uses the chosen folder and <kbd>Y</kbd> goes back to the usual one. The folder you choose is read in place of the usual one, and no game is moved. Saves, states and BIOS files stay in `/switch/GAMES/emulators/`.
- <kbd>-</kbd> opens the options: new folder, copy, cut, paste and delete. Deleting and overwriting ask first, and a copy can be cancelled. There is no recycle bin.
- The folders of the system and of kaiHEN, and those Aurora needs, can't be deleted or changed there. Names with accents are not listed by the console.

## Dump game

Shows the Switch 2 cartridge that is in the console and dumps it to a NUP file in your Switch 2 folder, ready to play from Aurora without the cartridge. Only for your own cartridges and your own use.

- The file has the cartridge's version. To include an update installed on the console, open hbmenu over that same game before dumping it. DLC is not included.
- Switch 1 cartridges can't be dumped here. If something fails, the details are in `/switch/NUPlay/dump-log.txt`.

## Copy of the NAND

**Settings, Copy of the NAND** keeps the console's internal memory in `/NAND/<date>/` on the SD card. It only reads it, and it can't put it back. The essential part (startup and calibration) takes less than 100 MB; the whole copy, about as much as the console has ever held. What was never used is skipped, and the rest goes in parts under 4 GB, each checked after it is written.

- It can be stopped and gone on with later. If the card fills up, move the finished parts to a computer and go on.
- To check it on a computer: `shasum -a 256 -c SHA256SUMS`. To join its parts: `zstd -dc USERDATA.*.zst > USERDATA.bin` (238 GiB).
- The main partition is encrypted with keys that stay in the console. Don't share the copy: it is your console's only.

## Memory for Switch 2 games

A Switch 2 game has the graphics and system memory of the title Aurora is open over, and some close as they start for lack of it. Aurora's icon on the HOME menu already asks for enough. From hbmenu, Aurora tells you when a game may lack memory and can prepare the Switch 2 game it is open over; close that game and open it again, once for each. It writes `/kaihen/contents/<title id>/exefs/main.npdm`, which also counts when you play that game normally with kaiHEN: delete that file to undo it.

## Switch 1 games without a donor (experimental)

In a Switch 1 game's options, **Mode: direct (test)** starts its NSP or XCI as it is, without unpacking it or using an installed game in its place. It needs your own `/switch/prod.keys`, and only 64-bit games work. The donor stays the usual mode.

## Transfer

> [!WARNING]
> The FTP server gives access to the whole SD card, accepts any credentials and sends traffic in plain text: anyone on the same network can read, change and delete files. It stays on in the rest of Aurora until you stop it, open a game or exit. Use a trusted network and stop it when finished.

- **USB / MTP** — Connect a USB data cable to the USB-C port on the bottom of the console (not the top port or the dock), press <kbd>X</kbd> to select MTP and <kbd>A</kbd> to start it. The card appears on the computer as "Nintendo Switch 2". USB stays on while you use the rest of Aurora and stops when you exit or start a game in another NRO. While a file is copied, Transfer shows its name, a progress bar, the speed and the time left, and the sidebar shows the percentage on the other screens. <kbd>Y</kbd> cancels the copy, removes the partial file and restarts the connection. Wait for writes to finish before unplugging. A file that does not fit is refused before it is copied, and the screen says how much space to free.
- **Wi-Fi / FTP** — In **Transfer**, press <kbd>A</kbd> to start or stop it. Use passive mode and the address shown on screen. The whole card is there, hidden folders too: copy files both ways, make folders, rename and delete. `.nup` games go in `/switch/GAMES/`. It works on port `21`, the usual one for FTP, or on `1337` or `5000` if 21 is not available. A `.nup` that does not fit is refused as soon as it starts; for any other file, the screen warns when the card is almost full.

## Build

Use **Linux or WSL2** with Bash, Git, Python 3, Docker and `sha256sum`. The build needs network access and a local Docker image tagged `ounce-devkit`. On WSL2, build under your Linux home directory for faster file access.

<details>
<summary>First build? Prepare the Docker image</summary>

Build the [upstream toolchain](https://github.com/ouncebrew/ounce-devkit) once, outside the NUPlay checkout.

```bash
git clone --depth 1 https://github.com/ouncebrew/ounce-devkit.git
docker build -t ounce-devkit ./ounce-devkit
```

The build expects devkitA64, libounce, Switch 2 portlibs and static FFmpeg libraries. The [recorded image ID](docs/build/toolchain.txt) identifies the maintainer's environment. New builds of the upstream image may differ.

</details>

```bash
git clone --depth 1 --branch main https://github.com/amariscalc/NUPlay.git
cd NUPlay
docker image inspect ounce-devkit --format '{{.Id}}'
python3 tests/test_package_sd.py && JOBS=6 bash switch2.sh
```

The eight [offline tests](tests/test_package_sd.py) use synthetic files. [switch2.sh](switch2.sh) then builds the cores, Aurora, PSP, PS2, RetroArch with Flycast and Toronja. It creates both archives and checks their SHA-256 sums. Each run has its own logs under `build/run-*/`.

### Inside dist/

| File | Contents |
| --- | --- |
| **`NUPlay-Aurora-0.6.0-SD.zip`** | Full card layout with ten NROs, RetroArch resources, notices and a plugin example |
| `NUPlay-Aurora-0.6.0-components.zip` | Seven build outputs for developers |
| `SHA256SUMS` | Checksums for both archives |
| `validation.json` | File counts, resource totals and hashes for individual executables |

**Switch 1 and Switch 2 loaders** · The [SD packager](scripts/package-sd.py) copies three prebuilt files from the repository. The build does not recompile them.

| Collection | Source | NRO |
| --- | --- | --- |
| Switch 1 | [sw1](third_party/sw1/) | `nuplay-switch1.nro` |
| Switch 2 | [sw2](third_party/sw2/) | `nx2-game.nro`, `nx2-nup-loader.nro` |

<details>
<summary>Repackage without recompiling</summary>

Keep the components ZIP and `SHA256SUMS` in `dist/`. The packager downloads and caches the [pinned RetroArch archive](docs/build/external-dependencies.json) for its assets, database and core information. Set `RETROARCH_ZIP` to an existing matching archive to reuse it.

```bash
python3 scripts/package-sd.py && (cd dist && sha256sum -c SHA256SUMS)
```

</details>

## Help and credits

**Empty library?** Check the folder name and extension, then refresh with <kbd>Y</kbd>. For **Not Installed**, check that you extracted the full SD archive. If a build fails, [open an issue](https://github.com/amariscalc/NUPlay/issues) with the commit, Docker image ID, failed stage and first relevant error. Remove personal data from logs.

Thanks to the emulator teams above and the contributors to libounce, ounce-devkit, Libretro, RetroArch, ounce-mtp, NX2 Flow and NX2 Relink. Explore the [source revisions](docs/build/emulator-sources.tsv) and [local patches](patches/).

| App | For | By |
| --- | --- | --- |
| [OunceTube](https://github.com/nyathea/ouncetube) | YouTube | nyathea · Cobalt (Google) · TizenTube, reisxd |
| [KaiTube](https://github.com/Sank-kab/KaiTube) | YouTube | Sank-kab · Switch-NewPipe, mirusu400 |
| [KaiVideo](https://github.com/mizuiroame/kaivideo) | Video | Mizuiro |
| [KaiPlayer](https://github.com/mizuiroame/kaiplayer) | Music | Mizuiro |
| [KaiRadio](https://github.com/mizuiroame/kairadio) | Radio | Mizuiro |

These apps are the work of their authors and are not included in Aurora.

**Switch 1 games started directly** · with the game loader of [NX2 Flow](https://github.com/Olmectron/nx2-flow) by Olmectron, [with changes](third_party/nx2-flow-loader/NUPLAY_CHANGES.md).

**Icon on the HOME menu** · made with [SeedSwap](https://github.com/Hinoaaaaaf212/SeedSwap) by Hinoaaaaaf212, SW2 NRO Forwarder by ImDella and nxflow_home by viejunerd (GPL-2.0), and ounce-hbloader (ISC). The changed sources are in [home-icon](home-icon/README.md).

**Nintendo 3DS** · [Toronja](https://github.com/Olmectron/toronja) by Olmectron, built on [Dekopon](https://github.com/PalindromicBreadLoaf/dekopon) by PalindromicBreadLoaf and [Azahar](https://github.com/azahar-emu/azahar).

[The Unlicense](LICENSE) covers original NUPlay contributions. [Third-party terms](THIRD_PARTY_LICENSES.md) still apply. The [binary redistribution review](docs/build/validation-status.md) remains open. Package checks alone cannot confirm hardware compatibility or redistribution rights.

Independent homebrew by [@amariscalc](https://github.com/amariscalc) and [@Riky_Xerez](https://github.com/RikyXerez). Use only content you have permission to use. Games, proprietary firmware, BIOS files and keys are not supplied.
