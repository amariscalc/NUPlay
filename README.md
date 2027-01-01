<p align="center"><img src="docs/images/aurora.svg" width="100%" alt="NUPlay Aurora"></p>

<p align="center">
  <strong>Nintendo Switch 2 homebrew</strong> &nbsp; · &nbsp; <a href="VERSION">v0.6.0</a> &nbsp; · &nbsp; <a href="https://github.com/amariscalc">@amariscalc</a> &nbsp; · &nbsp; <a href="https://github.com/RikyXerez">@Riky_Xerez</a><br>
  <a href="docs/README.es.md">Español</a> &nbsp; · &nbsp; <a href="docs/MULTIMEDIA.ja.md">マルチメディア（日本語）</a> &nbsp; · &nbsp; <a href="#quick-start">Quick start</a> &nbsp; · &nbsp; <a href="#emulators">Emulators</a> &nbsp; · &nbsp; <a href="#controls">Controls</a> &nbsp; · &nbsp; <a href="#multimedia">Multimedia</a> &nbsp; · &nbsp; <a href="#build">Build</a> &nbsp; · &nbsp; <a href="#transfer">Transfer</a>
</p>

**NUPlay Aurora** puts your collection on a shelf. Flip from Game Boy to Dreamcast with the shoulder buttons, tap a cover to select it, or open a Switch 2 archive to browse its files, preview media and check its integrity.

## Current branch: Cloud Gaming and Multimedia

> [!IMPORTANT]
> This branch, `feature/cloud-gaming`, retains the complete **NUPlay Aurora 0.6.0** feature set and adds the Multimedia manager plus a separate Cloud Gaming shelf for independent homebrew clients. The application version remains 0.6.0 while the new feature is under development. The source and offline tests are available; a complete Switch 2 build and on-console validation of the new manager are still pending. The existing 0.6.0 SD package does not contain these branch changes unless rebuilt from this branch.

### What is included

- Switch 2 and Switch 1 libraries, cover management, favourites and recent games, file inspection and media previews.
- Twelve emulated systems, including Nintendo 3DS; external and integrated cores, save states and per-game options where supported.
- SD file browser, USB/MTP and Wi-Fi/FTP transfer, backups of owned Switch 2 cartridges and read-only NAND backup, as described below.
- **New:** installation and update management for five multimedia projects and four streaming clients, startup checks, per-app manual checks, selective update queues, live progress, NRO/ZIP handling, integrity checks and recovery.
- Original Aurora interface and existing Spanish, English and Japanese language support retained; the new manager's controls, messages and errors use the same language tables.

## Quick start

1. [Build Aurora from this branch](#build) to try the new manager, or use a trusted SD package for the original 0.6.0. Back up your card and saves before updating.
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
| Cloud Gaming | <kbd>A</kbd> Open / install · <kbd>X</kbd> Manage client · <kbd>Y</kbd> Check all · <kbd>B</kbd> Back |
| Multimedia | <kbd>A</kbd> Open / install · <kbd>X</kbd> Manage selected official app · <kbd>Y</kbd> Check all · <kbd>B</kbd> Back / cancel |
| Dump game | <kbd>A</kbd> Dump · <kbd>B</kbd> Cancel while it dumps |
| Switch 2 details | <kbd>L</kbd> / <kbd>R</kbd> Browse tabs · <kbd>R3</kbd> Game settings · <kbd>X</kbd> Verify SHA-256 on **Integrity** |
| Settings | Up / down and <kbd>A</kbd> Language (Spanish, English or Japanese; asked the first time NUPlay opens), covers or list, animations (the opening too, which any button skips), renderer and [NUPlay's icon on the HOME menu](home-icon/README.md) · <kbd>X</kbd> Animations · <kbd>Y</kbd> Change renderer on next launch |

## Multimedia

The original 0.6.0 multimedia shelf remains in place. It detects apps on the microSD, reads their NRO titles and icons and launches them as separate homebrew applications; closing an app returns to hbmenu. The new manager extends that same interface without changing Aurora's visual design.

### Official applications

All five appear in the catalogue even when they are not installed. Releases are queried from their authors' official GitHub repositories, not from a NUPlay mirror.

| Application | Purpose | Default path for a new installation |
| --- | --- | --- |
| [OunceTube](https://github.com/nyathea/ouncetube) | YouTube | `/switch/ouncetube/ouncetube.nro` + `libcobalt.img` |
| [KaiTube](https://github.com/Sank-kab/KaiTube) | YouTube | `/switch/KaiTube.nro` |
| [KaiVideo](https://github.com/mizuiroame/kaivideo) | Video | `/switch/kaivideo/KaiVideo.nro` |
| [KaiPlayer](https://github.com/mizuiroame/kaiplayer) | Music | `/switch/kaiplayer/KaiPlayer.nro` |
| [KaiRadio](https://github.com/mizuiroame/kairadio) | Radio | `/switch/kairadio/KaiRadio.nro` |

The nine managed clients are required to carry the Switch 2 OUN0 platform marker; incompatible or damaged known copies are shown for repair. Existing recognised installations keep their detected paths. Any other trusted compatible NRO can still be placed in `/switch/NUPlay/multimedia/` and launched; it is not automatically updated. A PNG or JPG with the NRO's name in that folder overrides its displayed icon.

### Install or update

1. Open **Multimedia**, choose an uninstalled official app and press <kbd>A</kbd>, or select an installed app and press <kbd>X</kbd> to check and manage it.
2. Review the current and latest compatible stable version, official repository, download size, free SD space, package type and available integrity check.
3. Press <kbd>A</kbd> to confirm installation/update; <kbd>B</kbd> closes the dialog. <kbd>Y</kbd> rechecks the selected app inside its management dialog.
4. Follow the download progress and wait for verification, extraction (if necessary) and installation. The app is then available in the shelf.

### Update checks and selective queues

- At launch, Aurora queries all nine upstream repositories (five multimedia and four streaming clients) in a background thread. When a recognised installed version is older, the dialog lists its current and new versions and download size. No installation is performed without consent.
- Press <kbd>X</kbd> to select or deselect an update, <kbd>A</kbd> to install the selected apps sequentially, or <kbd>B</kbd> to dismiss the notice. In the Multimedia shelf, <kbd>Y</kbd> refreshes the catalogue and checks all five projects.
- Installed versions are read from NRO metadata or a matching locally recorded release tag. Unknown versions require explicit confirmation before replacement, and a newer installed version is not downgraded.

### Live progress

The dialog displays the application, version change, queue position, received and total bytes, percentage and progress bar, download speed, elapsed time, estimated time remaining, and the download/verification/extraction/installation phase. Download and extraction can be cancelled; the final file replacement cannot be interrupted through the dialog.

### NRO and ZIP packages, integrity and recovery

- Direct NRO release assets are installed directly. Supported ZIP releases are temporarily downloaded and only recognised executables and required companion files are extracted. OunceTube needs both `ouncetube.nro` and `libcobalt.img`; the latter is retained because it is required to run the app.
- HTTPS and official GitHub release URLs are required. The asset's SHA-256 digest (or a published SHA256SUMS manifest) is verified when available; otherwise the manager checks its size and NRO structure. ZIP entries also have CRC checks. Unsupported or ambiguous releases, ZIP64, encrypted archives and unsafe paths are rejected.
- The manager checks free space, stages the new files, and uses backups and a transaction marker to recover interrupted replacements. The downloaded ZIP and temporary files are cleaned up after the operation or during recovery. App settings and unrelated files are not deleted.
- Stop active FTP/USB transfer before installing. Error details are available in `/switch/NUPlay/multimedia.log`. If an official package is unavailable or the network check fails, the existing app remains available.
- The new interface uses Aurora's English, Spanish and Japanese language tables. [Japanese Multimedia guide](docs/MULTIMEDIA.ja.md).

### Validation status

The release metadata parser, version comparison, NRO validation, ZIP extraction (including multiple compressed blocks), CRC, cancellation and transaction recovery have passed offline tests. On 2027-01-01 the real production HTTP/installation worker installed all five upstream releases into disposable SD trees: OunceTube v0.15.2 (ZIP and companion image), KaiTube v1.1.0, KaiVideo v1.18.0, KaiPlayer v1.8.0 and KaiRadio v1.7.0. All five passed published SHA-256, OUN0 and staging cleanup checks. Each was downloaded again after marking its local version record as v0.0.0; the replacement restored the current release tag, preserved the test settings and reproduced the same file hashes (including the OunceTube companion). This tests the real download and replacement, not historical binaries or an on-console launch. Reproduce with `python3 tests/test_cloud_live.py --group multimedia --install --replace`. A full Switch 2 build and hardware tests remain pending.

Offline manager tests (Linux/WSL, C compiler and zlib development headers): `python3 tests/test_multimedia.py`. The language coverage and Japanese glyph test is `python3 tests/test_multimedia_languages.py`.

## Cloud Gaming

A separate sidebar shelf uses Aurora's existing colours, cards, focus, touch and controls. These are independent homebrew clients, **not official Microsoft, NVIDIA or Sony applications**. NUPlay does not bundle their executables or request account passwords; it downloads from their maintainers' release repositories and sign-in is handled by the clients.

| Service | Switch 2 client and releases | New installation |
| --- | --- | --- |
| Xbox Cloud Gaming | [Green-NX](https://github.com/davidkalil10/green-nx_switch-2/releases) | `/switch/green-nx/green-nx-switch2.nro` |
| GeForce NOW | [Switch2NOW](https://github.com/davidkalil10/Switch2NOW/releases) | `/switch/SwitchNOW/SwitchNOW-switch2.nro` |
| PlayStation Remote Play | [Akira](https://github.com/chiaki-ng/akira-ounce/releases) | `/switch/akira/akira.nro` |
| Moonlight / Sunshine | [Super Moonlight NX2](https://github.com/davidkalil10/super-moonlight-nx2/releases) | `/switch/moonlight-nx2/moonlight-nx2.nro` |
| PlayStation Plus Cloud Gaming | [Con-NX2](https://github.com/amariscalc/Con-NX2) — in development; stable releases only | `/switch/con-nx2/con-nx2.nro` |

- **A** opens or starts individual installation, **X** manages the selected client, **Y** checks all five providers in this shelf. Startup checks cover both shelves and show a selective update queue. Nothing is installed without consent.
- Current and latest versions (including Switch 2 tag suffixes), size, free space and progress are displayed. Switch 1 assets are never selected for installation: only explicit Switch 2 NROs or compatible ZIPs containing the recognised NRO are accepted. Published SHA-256 is checked, temporary files are removed and account data is preserved. Before installation and launch, the managed cloud clients must also expose the libounce Switch 2 startup marker (OUN0, platform 2/version 1); invalid local copies are shown for explicit repair. A valid manual Switch 2 copy can be opened even without an installation record. If the latest release has no compatible asset, NUPlay searches up to 15 recent releases, skipping GitHub drafts and prereleases.
- Green-NX and Switch2NOW stream directly from their services subject to account, region, games and plan. Green-NX currently publishes a preliminary build even though GitHub marks it as a regular release; treat it as experimental. Akira requires your own PS4 or PS5; it is not PS Plus cloud streaming. Super Moonlight NX2 requires a PC running Sunshine; its built-in optional Tailscale support belongs to the external client, not Aurora. If AV1 fails, select H.264 in Moonlight.
- A stable connection, valid accounts and entitlements, and a compatible homebrew environment are necessary. Leaving an external NRO returns to hbmenu, not necessarily Aurora. Sign-in, streaming and real hardware performance have not been verified.
- NUPlay's FTP server excludes known Green-NX, SwitchNOW/OpenNOWSwitch, Akira, Moonlight and Con-NX2 account directories, including normalised paths and parent directory renames. This reduces exposure but does not protect copies stored elsewhere, physical SD access or USB/MTP. Do not start FTP on an untrusted network.

**Validation:** bounded compatible-release lookup, OUN0 platform checks, platform-specific asset and ZIP selection, version ordering, isolated catalogues, selective update queues and FTP path protection tested offline; the actual installer was exercised on Linux against four current upstream NROs plus the Akira and Moonlight ZIPs, with published SHA-256, OUN0 and cleanup checks. The experimental Con adapter compiles against the upstream C ABI and links its real Rust engine with Opus on Linux; a local-only UDP worker start/stop test passes. The real Rust engine now cross-compiles with Opus and links against libounce/newlib into a standalone diagnostic NRO (OUN0 verified, 64/64 static ABI comparisons); the user’s Switch 2 log confirms the monotonic clock, Opus round trip and local UDP lifecycle. A separate 0.0.2 media diagnostic now links real FFmpeg H.264/HEVC decoding, framebuffer and audout; the user’s 0.0.2 hardware log confirms all local checks; the 0.0.3 Switch 2 benchmark then completed at 59.43 fps H.264 and 59.29 fps HEVC with framebuffer, 120/120 frames per pass and zero errors. The portable player core now passes real-FFmpeg host tests and a separate real-Rust/FFmpeg local coexistence test. The experimental desktop-authorized 0.0.5 native client source now accepts a one-use encrypted session and drives the player; host crypto tests passed and ARM64 C files compiled. GitHub Actions run 53160401328 linked both experimental ARM64 NROs with the actual Rust engine (64/64 ABI checks, OUN0 verified). The patched Linux desktop authorization bridge compiled in GitHub Actions run 53161456746. Con-NX2 development has migrated to its [own repository](https://github.com/amariscalc/Con-NX2). Client 0.0.6 adds a native OAuth browser experiment (25/25 host URL/callback tests), optional encrypted LAN tests, and periodic diagnostics; actual service playback and standalone on-console authentication remain outstanding. NUPlay recognises the exact stable `con-nx2.nro` asset only with SHA-256 metadata, never a prerelease or a diagnostic NRO. English, Spanish and Japanese UI strings are covered. A full Switch 2 build and on-console tests remain pending. The experimental source snapshot in this branch is historical; active development is in Con-NX2. No stable release is available to install yet. Reproduce the live download tests (temporary directory only) with `python3 tests/test_cloud_live.py --install --zip`. See the [technical status and PS Plus research](docs/CLOUD_GAMING.md) and [Japanese guide](docs/CLOUD_GAMING.ja.md).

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
> The FTP server gives access to the SD card except known cloud-client directories, accepts any credentials and sends traffic in plain text: anyone on the same network can read, change and delete files. It stays on in the rest of Aurora until you stop it, open a game or exit. Use a trusted network and stop it when finished.

- **USB / MTP** — Connect a USB data cable to the USB-C port on the bottom of the console (not the top port or the dock), press <kbd>X</kbd> to select MTP and <kbd>A</kbd> to start it. The card appears on the computer as "Nintendo Switch 2". USB stays on while you use the rest of Aurora and stops when you exit or start a game in another NRO. While a file is copied, Transfer shows its name, a progress bar, the speed and the time left, and the sidebar shows the percentage on the other screens. <kbd>Y</kbd> cancels the copy, removes the partial file and restarts the connection. Wait for writes to finish before unplugging. A file that does not fit is refused before it is copied, and the screen says how much space to free.
- **Wi-Fi / FTP** — In **Transfer**, press <kbd>A</kbd> to start or stop it. Use passive mode and the address shown on screen. The card is there, hidden folders too except protected cloud-client directories: copy files both ways, make folders, rename and delete. `.nup` games go in `/switch/GAMES/`. It works on port `21`, the usual one for FTP, or on `1337` or `5000` if 21 is not available. A `.nup` that does not fit is refused as soon as it starts; for any other file, the screen warns when the card is almost full.

## Build

Use **Linux or WSL2** with Bash, Git, Python 3, Docker and `sha256sum`. The build needs network access and a local Docker image tagged `ounce-devkit`. On WSL2, build under your Linux home directory for faster file access.

<details>
<summary>First build? Prepare the Docker image</summary>

Build the [upstream toolchain](https://github.com/ouncebrew/ounce-devkit) once, outside the NUPlay checkout.

```bash
git clone --depth 1 https://github.com/ouncebrew/ounce-devkit.git
docker build -t ounce-devkit ./ounce-devkit
```

The build expects devkitA64, libounce, Switch 2 portlibs and static FFmpeg, libcurl and zlib libraries. The [recorded image ID](docs/build/toolchain.txt) identifies the maintainer's environment. New builds of the upstream image may differ.

</details>

```bash
git clone --depth 1 --branch feature/cloud-gaming https://github.com/amariscalc/NUPlay.git
cd NUPlay
docker image inspect ounce-devkit --format '{{.Id}}'
python3 tests/test_package_sd.py && JOBS=6 bash switch2.sh
```

The eight [offline tests](tests/test_package_sd.py) use synthetic files. [switch2.sh](switch2.sh) then builds the cores, Aurora, PSP, PS2, RetroArch with Flycast and Toronja. It creates both archives and checks their SHA-256 sums. Each run has its own logs under `build/run-*/`.

For an existing checkout, fetch and switch to `feature/cloud-gaming` before building. Run `python3 tests/test_multimedia.py` separately for the new offline tests (requires a host C compiler and zlib development headers).

### Inside dist/

These are the output names expected when building the branch; no new prebuilt SD release has been published for this feature.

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

**Empty library?** Check the folder name and extension, then refresh with <kbd>Y</kbd>. For missing emulator components, check that you extracted the full SD archive. In **Multimedia**, an uninstalled official application can be installed from its official repository with <kbd>A</kbd>. If a build fails, [open an issue](https://github.com/amariscalc/NUPlay/issues) with the commit, Docker image ID, failed stage and first relevant error. Remove personal data from logs.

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
