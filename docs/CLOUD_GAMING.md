# Cloud Gaming development status

Branch: `feature/cloud-gaming`, based on Multimedia app manager. NUPlay's application version remains 0.6.0 until a release is chosen. No third-party NRO is bundled.

## Architecture

Both shelves share the same catalogue scan, NRO icon reader, release parser, asynchronous worker, installation transaction, prompts and progress UI. The visible indices are filtered by shelf; the boot update mask includes all eight providers, and manual checks use the active shelf mask. Cloud clients have explicit asset names and canonical install paths. GitHub's latest non-draft non-prerelease endpoint is preferred; if it has no compatible asset (or returns 404), cloud checks try up to three pages of five releases, skipping drafts and prereleases. Network failures are not treated as missing releases. A selected older compatible version does not automatically downgrade a known newer installation; Green-NX's currently published tag has a preliminary suffix despite the API flag. Its tag is shown verbatim. Unknown versions require confirmation; numeric versions and known pre/rc stages are ordered conservatively.

| Provider | Release checked on 2027-01-01 | Asset |
| --- | --- | --- |
| [Green-NX](https://github.com/davidkalil10/green-nx_switch-2) | v1.0.31pre1-switch2 | green-nx-switch2.nro |
| [Switch2NOW](https://github.com/davidkalil10/Switch2NOW) | v1.3.0 | SwitchNOW-switch2.nro |
| [Akira Ounce](https://github.com/chiaki-ng/akira-ounce) | v1.2.0 | akira.nro |

The source repos are community projects; license and service terms continue to apply. NUPlay does not vend their binaries. Authenticating and streaming are entirely the external client's responsibility. Green-NX and Switch2NOW use explicit platform assets; Akira's Switch 2 release repository is distinct from its Switch 1 repository. Every managed cloud binary is checked for MOD0/OUN0 startup metadata (platform 2, version 1) before installation and again before launch. This also applies to local copies; a valid OUN0 allows a manual Akira copy to launch without a sidecar. Unmarked or incompatible builds are deliberately refused pending verification. Green-NX publishes a verifier for this format; the actual current binaries of the three clients have not been independently inspected in this environment. A platform marker is not a signature. The install record is local version bookkeeping, not a cryptographic signature.

## PlayStation Plus Cloud Gaming: separate workstream

Akira provides Remote Play from an owned console, **not** PlayStation Plus cloud. The PS Plus card is disabled and labelled in development. [Con](https://github.com/houqai/Con-app) is a promising GPL-3.0 research source, not a ready Switch 2 application. Its [porting documentation](https://github.com/houqai/Con-app/blob/main/Porting.md) describes a Rust stream engine with a C ABI, Swift modules for catalog/session/authentication logic, platform networking, and separate playback shells. ARM64 Linux support alone does not establish Horizon/ounce compatibility.

The independent [Con NX2 adapter](../ports/con-nx2/README.md) now implements a bounded encoded-video/PCM handoff and session/input API against Con C ABI 2 (pinned upstream revision `7910b068`). Its host test uses a stub engine; there is no linked Rust engine, decoder, authentication or NRO. Remaining port gates:
1. Continue auditing dependencies and redistribution terms. Compile the adapter against the real generated upstream header with `ports/con-nx2/check-upstream.sh`. The current host lacks Rust/cbindgen and the Switch 2 toolchain.
2. Establish an ounce-devkit build for the Rust library and required dependencies. Identify platform-specific networking, clock, random and threading adapters. Investigate how to reuse Swift logic when the toolchain does not target Horizon.
3. Demonstrate user-authorised PSN sign-in and entitlement/catalog access without storing passwords in NUPlay. Keep sessions isolated and do not bypass subscriptions, region or device restrictions.
4. Only with a legitimate allocated cloud session, connect the engine to native H.264/H.265 decode, OpenGL ES presentation, audio and input; measure session setup, loss, jitter and latency on hardware.
5. Produce a separate NRO, document licences, then register its explicit Switch 2 release asset in NUPlay. Until then no installer, compatibility promise, or cloud login is offered for PS Plus.

## Optional providers

Xbox Remote Play is not documented as a supported mode by the current Green-NX Switch 2 release; no duplicate Xbox client is registered. Moonlight/Sunshine is PC streaming, not cloud service authentication. No confirmed official Switch 2 NRO release from the checked Moonlight upstream has been identified, so no download URL is enabled. Both remain candidates rather than installable entries.

## Checks

```sh
python3 tests/test_multimedia.py
python3 tests/test_multimedia_languages.py
python3 tests/test_ftp.py
python3 tests/test_cloud_catalog.py
python3 tests/test_con_nx2.py
```

All test fixtures use synthetic local NRO headers or HTTP metadata; the FTP test starts a loopback server and the catalog test stubs drawing only. The three live GitHub release JSON objects were independently passed through the C parser, which selected the expected NRO and SHA-256 manifest. This is not a console build, a binary integrity audit of the clients, or a successful authentication/streaming test. Validate downloads, cancel/recovery, actual launch and handheld/docked controller/video/audio on Switch 2 before a public stable release.
