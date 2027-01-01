# Cloud Gaming development status

Branch: `feature/cloud-gaming`, based on Multimedia app manager. NUPlay's application version remains 0.6.0 until a release is chosen. No third-party NRO is bundled.

## Architecture

Both shelves share the same catalogue scan, NRO icon reader, release parser, asynchronous worker, installation transaction, prompts and progress UI. The visible indices are filtered by shelf; the boot update mask includes all ten providers, and manual checks use the active shelf mask. Cloud clients have explicit asset names and canonical install paths. GitHub's latest non-draft non-prerelease endpoint is preferred; if it has no compatible asset (or returns 404), cloud checks try up to three pages of five releases, skipping drafts and prereleases. Network failures are not treated as missing releases. A selected older compatible version does not automatically downgrade a known newer installation; Green-NX's currently published tag has a preliminary suffix despite the API flag. Its tag is shown verbatim. Unknown versions require confirmation; numeric versions and known pre/rc stages are ordered conservatively.

| Provider | Release checked on 2027-01-01 | Asset |
| --- | --- | --- |
| [Green-NX](https://github.com/davidkalil10/green-nx_switch-2) | v1.0.31pre1-switch2 | green-nx-switch2.nro |
| [Switch2NOW](https://github.com/davidkalil10/Switch2NOW) | v1.3.0 | SwitchNOW-switch2.nro |
| [Akira Ounce](https://github.com/chiaki-ng/akira-ounce) | v1.2.0 | akira.nro |
| [Super Moonlight NX2](https://github.com/davidkalil10/super-moonlight-nx2) | v1.0.0 | moonlight-nx2.nro |

The source repos are community projects; license and service terms continue to apply. NUPlay does not vend their binaries. Authenticating and streaming are entirely the external client's responsibility. Green-NX and Switch2NOW use explicit platform assets; Akira's Switch 2 release repository is distinct from its Switch 1 repository. Every managed binary (Multimedia and Cloud Gaming) is checked for MOD0/OUN0 startup metadata (platform 2, version 1) before installation and again before launch. This also applies to local copies; a valid OUN0 allows a manual Akira copy to launch without a sidecar. Unmarked or incompatible builds are deliberately refused pending verification. Green-NX publishes a verifier for this format; the actual current binaries of all four clients were downloaded, compared to GitHub’s published SHA-256 and verified with the production installer. The Switch 1 Green-NX NRO was independently rejected by the OUN0 check. A platform marker is not a signature. The install record is local version bookkeeping, not a cryptographic signature. The verified Moonlight v1.0.0 asset has a CI identifier in its NACP rather than a numeric release version, so manual copies display that identifier and require explicit replacement when versions cannot be ordered. Managed installs record the release tag for future automatic comparisons.

## PlayStation Remote Play

Akira streams from your own PS4 or PS5. Aurora no longer lists or updates Con-NX2. Existing files are preserved on the SD card.

## Optional providers

Xbox Remote Play is not documented as a supported mode by the current Green-NX Switch 2 release. LunarNX v0.3.3 supports Xbox Remote Play but its current NRO lacks OUN0; do not install it as a Switch 2 client. Super Moonlight NX2 is now managed: the verified v1.0.0 release includes `moonlight-nx2.nro`, a second alias `super-moonlight-nx2.nro` and an explicitly platform-labelled ZIP. Aurora prefers the canonical asset, recognises the alias, and installs the NRO to `/switch/moonlight-nx2/moonlight-nx2.nro`. The pairing data and optional Tailscale settings of both recognised Moonlight folders are excluded from NUPlay FTP. Moonlight/Sunshine requires a PC, not an Xbox or Sony cloud login; it is also a possible PC-streaming fallback, not native PS Plus integration.

## Checks

```sh
python3 tests/test_multimedia.py
python3 tests/test_multimedia_languages.py
python3 tests/test_ftp.py
python3 tests/test_cloud_catalog.py
python3 tests/test_con_nx2.py
```

The offline fixtures use synthetic local NRO headers or HTTP metadata; the FTP test starts a loopback server and the catalogue test stubs drawing only.

Opt-in online test (Linux/WSL, C compiler, libcurl, OpenSSL and zlib development headers):

```sh
python3 tests/test_cloud_live.py --install --zip
python3 tests/test_cloud_live.py --group multimedia --install --replace
```

This compiles the production HTTP, asset selection, verification and installation code with the host TLS and SHA-256 libraries and installs into disposable directories only. On 2027-01-01 all four direct NRO installs and both ZIP installs succeeded with SHA-256, OUN0 and temporary-file cleanup checks. For both ZIP replacements the extracted NRO matched the direct asset byte-for-byte, and a synthetic user settings file was retained. All five Multimedia releases were also installed and replaced using the actual worker. See the [Multimedia validation](../README.md#validation-status) for versions and the simulated old-version record test. No external executable is launched or redistributed. These checks are not a full NUPlay NRO build or a real console authentication/streaming test. Validate actual launch and handheld/docked controller/video/audio on Switch 2 before a public stable release.
