# Con on Switch 2 — experimental adapter, not an NRO

This separate component starts the actual [Con](https://github.com/houqai/Con-app)
cloud engine through its published C ABI 2 and is not included in NUPlay's
build or distribution. Upstream is GPL-3.0; the reference is pinned to
`7910b0686a4e4bf3e82febc035724fe82453a4b2`.
A compatible Con engine, built with its Opus support, is required.

- The application must supply a legitimately allocated `ConCloudConfig`.
  Login, account, subscription entitlement, catalogue and cloud allocation
  are not implemented here. No keys, tokens, replay data or credential
  collection are included.
- The adapter owns the engine session, callback lifetime and two bounded
  media queues. It copies encoded video (including zeroed decoder padding)
  and decoded PCM before their borrowed pointers expire, preserves frame
  metadata and decode-only flags, rejects over-capacity video with
  `accepted=0`, and requests a keyframe on the client thread. It discards
  oldest queued audio under pressure. Video slots: 4 × 2 MiB; audio slots:
  16 × 32 KiB. These are experimental host defaults, not hardware measurements.
- The application consumes encoded H.264/H.265 via the video queue and PCM
  via the audio queue, and forwards `ConControllerState` to the engine.
  No decoder, GPU presentation, audio output, haptics, keyboard, timing or
  UI backend is implemented yet. Decoder policy must respect parameter sets,
  decode-only frames, codec/profile changes and resynchronisation.
- The owner calls start/pump/input/read/stop from a single application thread,
  never from callbacks. A reset requires stopping the upstream engine first.
  The runtime ABI guard rejects other ABI versions.

## Verification

`python3 tests/test_con_nx2.py` compiles the adapter on a host C compiler
using an explicitly mock engine. It exercises lifecycle, bounded queues,
borrowed memory, input and recovery; it does not verify the binary ABI or
run Rust, codecs, Sony authentication or streaming.

With a clean checkout of the pinned Con revision and cbindgen installed:

```sh
sh ports/con-nx2/check-upstream.sh /path/to/Con-app --host-test
```

On 2027-01-01 the pinned checkout and verified cbindgen 0.29.4 generated the real upstream header; the adapter compiled and its host test passed with that header. The first test links a stub engine, not the Rust engine.

The separate Linux host test builds and links the actual pinned Rust static engine (including Opus by default), using Rust/Cargo, cbindgen, CMake and a C compiler:

```sh
sh ports/con-nx2/check-engine-host.sh /path/to/Con-app
```

On 2027-01-01 the real engine built with Rust 1.101.0, linked with the adapter, rejected incomplete session input, started a worker aimed exclusively at a local UDP socket, and stopped/reset cleanly. The library was also compiled without Opus. The local sink sends no reply; no credentials, PSN handshake, allocated cloud session, audio/video decoding, actual streaming or Switch 2 build were tested.
## ARM64/Horizon build experiment

The external [horizon-switch](https://github.com/MakrSas/horizon-switch/tree/main/switch)
newlib target and standard library patches are pinned to
`ff30ca80c01dcaed260f4284a8157c63352dae9f`. They were originally written for
Switch 1: the target is not a guarantee of ABI compatibility with libounce.
The script uses a disposable Engine copy, aligns the direct and std libc
dependencies on patched 0.2.191, applies the upstream getrandom 0.2.17
patch, and selects Cortex-A78C, the CPU named by the Switch 2 SDK.

```sh
rustup toolchain install nightly-2026-10-25 --profile minimal --component rust-src
sh ports/con-nx2/check-engine-horizon.sh /path/to/Con-app /path/to/horizon-switch /path/to/new-build --check
# Use a different new build directory for an unoptimised static archive:
sh ports/con-nx2/check-engine-horizon.sh /path/to/Con-app /path/to/horizon-switch /path/to/new-dev-build --dev
```

On 2027-01-01 the real pinned Con engine and Rust std passed the target
`cargo check` without Opus and the unoptimised target build succeeded. The
archive `libcon_engine.a` was 31,776,048 bytes (SHA-256
`13982dd42cd13f0f53e03ebb8e110249b62427012ae979e67a10fd7f842a2883`) with
410 AArch64 ELF objects verified using readelf. The expected public
`con_engine_abi_version`, `con_session_start_cloud`,
`con_session_stop` and input functions are present. This is a static archive,
not a linked NRO; the exact size/hash may vary between build paths. The release build in this environment was killed
while compiling core (SIGKILL), so it is not a validated release configuration.
The initial attempt with the unpatched direct libc 0.2.190 failed; both libc
consumers now use the same patched 0.2.191.

The official homebrew SDK archive ounce-devkit 20261117 (libounce
`39406be1f25a`, SHA-256
`33cc5478324f8243dc801c3d4b8fe781885a306975f63937bd246ffdfd73cf79`)
was inspected. Its actual archive exports `socketInitialize`, `socket`,
`poll`, `randomGet`, and the clock/thread/TLS syscall hooks.
`con_horizon_shim.c` supplies the two expected missing platform symbols
`getrandom` and `nxshim_cpu_count`, using libounce's OS-seeded RNG and actual
process core mask. The contract test `python3 tests/test_con_horizon_shim.py`
passes with a mock SDK. The shim has **not** been compiled or linked against
the real SDK and its randomness has not been tested on hardware.

The archive has 122 external symbols; 28 are defined by the inspected
libounce archive, leaving 94 for newlib, compiler runtime, shims and link
inspection. These counts are an archive-symbol comparison, not a linker
result or a list of genuinely missing functions.

Next: validate newlib/libounce ABI, native linker, additional POSIX functions
and Opus, then connect a separate NRO to native decode, audio and input.
Con's Swift/Foundation cloud and authentication modules are a separate
porting gate. Keep that logic and official user authorisation intact.
