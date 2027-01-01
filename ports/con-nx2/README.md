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
The next gate is to establish Rust standard library, sockets, threading,
clock and random support on Horizon/ounce and cross-build Con's static engine. The public [horizon-switch](https://github.com/MakrSas/horizon-switch/tree/main/switch) newlib target/standard library patches are a Switch 1 candidate to audit and adapt to libounce, not a proven Switch 2 target. Then
connect the independent NRO to native decode, audio and input.
Con's Swift/Foundation cloud and authentication modules are a separate
porting gate. Keep that logic and official user authorisation intact.
