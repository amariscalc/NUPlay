# Cloud Gaming development status

Branch: `feature/cloud-gaming`, based on Multimedia app manager. NUPlay's application version remains 0.6.0 until a release is chosen. No third-party NRO is bundled.

## Architecture

Both shelves share the same catalogue scan, NRO icon reader, release parser, asynchronous worker, installation transaction, prompts and progress UI. The visible indices are filtered by shelf; the boot update mask includes all eight providers, and manual checks use the active shelf mask. Cloud clients have explicit asset names and canonical install paths. GitHub's latest non-draft non-prerelease endpoint is used; Green-NX's currently published tag has a preliminary suffix despite the API flag. Its tag is shown verbatim. Unknown versions require confirmation; numeric versions and known pre/rc stages are ordered conservatively.

| Provider | Release checked on 2027-01-01 | Asset |
| --- | --- | --- |
| [Green-NX](https://github.com/davidkalil10/green-nx_switch-2) | v1.0.31pre1-switch2 | green-nx-switch2.nro |
| [Switch2NOW](https://github.com/davidkalil10/Switch2NOW) | v1.3.0 | SwitchNOW-switch2.nro |
| [Akira Ounce](https://github.com/chiaki-ng/akira-ounce) | v1.2.0 | akira.nro |

The source repos are community projects; license and service terms continue to apply. NUPlay does not vend their binaries. Authenticating and streaming are entirely the external client's responsibility. Green-NX and Switch2NOW use explicit platform assets; Akira's Switch 2 release repository is distinct from its Switch 1 repository. A manual Akira binary is not presumed compatible just because its filename matches. Its installation record is a local bookkeeping mechanism, not a cryptographic signature.

## PlayStation Plus Cloud Gaming: separate workstream

Akira provides Remote Play from an owned console, **not** PlayStation Plus cloud. The PS Plus card is disabled and labelled in development. [Con](https://github.com/houqai/Con-app) is a promising GPL-3.0 research source, not a ready Switch 2 application. Its [porting documentation](https://github.com/houqai/Con-app/blob/main/Porting.md) describes a Rust stream engine with a C ABI, Swift modules for catalog/session/authentication logic, platform networking, and separate playback shells. ARM64 Linux support alone does not establish Horizon/ounce compatibility.

Proposed port gates (not implemented or claimed working):
1. Audit Con's dependencies and redistribution terms; isolate the existing Rust C ABI and Swift cloud/authentication modules rather than duplicate the stream protocol.
2. Establish an ounce-devkit build for the Rust library and required dependencies. Identify platform-specific networking, clock, random and threading adapters. Investigate how to reuse Swift logic when the toolchain does not target Horizon.
3. Demonstrate user-authorised PSN sign-in and entitlement/catalog access without storing passwords in NUPlay. Keep sessions isolated and do not bypass subscriptions, region or device restrictions.
4. Only with a legitimate allocated cloud session, connect the engine to native H.264/H.265 decode, OpenGL ES presentation, audio and input; measure session setup, loss, jitter and latency on hardware.
5. Produce a separate NRO, document licences, then register its explicit Switch 2 release asset in NUPlay. Until then no installer, compatibility promise, or cloud login is offered for PS Plus.

## Checks

```sh
python3 tests/test_multimedia.py
python3 tests/test_multimedia_languages.py
python3 tests/test_ftp.py
python3 tests/test_cloud_catalog.py
```

All test fixtures use synthetic local NRO headers or HTTP metadata; the FTP test starts a loopback server and the catalog test stubs drawing only. The three live GitHub release JSON objects were independently passed through the C parser, which selected the expected NRO and SHA-256 manifest. This is not a console build, a binary integrity audit of the clients, or a successful authentication/streaming test. Validate downloads, cancel/recovery, actual launch and handheld/docked controller/video/audio on Switch 2 before a public stable release.
