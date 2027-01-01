# Experimental Con desktop authorization → Switch 2
This is an opt-in **interim** flow, not a fully standalone PS Plus client.
The desktop app does official website sign-in, verifies the user's account,
entitlement and allocates its session using the unchanged upstream Con code.
No separate PSN token API or password capture is implemented on Switch.
The allocated stream is played directly by the native Switch 2 player.
Whether the allocated service session can move to another device on the
same LAN has not been validated; the service may reject that connection.
The original Con checkout remains unmodified unless the following patch
is explicitly applied to a dedicated desktop checkout.

1. Build the client using `../build-client-all.sh` (see port README), or use
   the verified native-link artifact from GitHub Actions run 53160401328.
2. On the Switch, launch `con-nx2.nro` and note the private LAN IPv4, port
   and one-use 64-character hexadecimal key. Pairing is cancelled by PLUS
   or expires after ten minutes. Do not share the key or screenshot it.
3. Linux: use `bash build-desktop.sh /absolute/path/to/new-build-dir`
   on a host with upstream Swift/Rust and Linux dependencies, or the desktop
   CI artifact when available. Run `bash desktop/run-on-switch.sh` and enter
   the displayed details locally; select 720p SDR and a supported game.
   The automated Linux build has not yet been validated.
   For manual builds on a Linux/macOS desktop with Python 3 and libsodium, check out Con at
   `7910b0686a4e4bf3e82febc035724fe82453a4b2`, then use
   `python3 /path/to/patch-con-desktop.py /path/to/Con-app`.
   Follow upstream Con's own build/install instructions (Swift/Rust).
4. Launch that patched Con desktop process from a terminal with:
   ```sh
   export CON_NX2_HELPER=/absolute/path/to/bridge/send_ticket.py
   export CON_NX2_TARGET=192.168.1.123  # replace with Switch address
   export CON_NX2_PORT=12345           # replace with displayed port
   read -rs CON_NX2_KEY; export CON_NX2_KEY
   # paste/type the one-use key and press Enter; start the built Con application
   # using its documented executable path. Then unset the variables after exit.
   ```
   Choose 720p SDR and a game the account is entitled to stream.
   Con uses its normal sign-in/catalog/allocator; only the allocated
   CloudStreamSlot (including short-lived handshake material) is encrypted
   and sent to the Switch instead of starting local playback.
5. The native launcher uses the Rust engine and FFmpeg player. Press L+R+PLUS
   to exit. If there is a connection failure, collect
   `/switch/con-nx2/client.log`; it intentionally excludes the actual
   ticket, keys, credentials and endpoint.

The sender uses libsodium secretbox (XSalsa20-Poly1305), an ephemeral random
32-byte pairing key from the Switch OS CSPRNG, 24-byte random nonce,
strict bounded payload and one accepted connection. The key is entered on
the user's desktop, not uploaded to any service. It is not stored on SD.
The host helper receives the ticket on stdin, not via a process argument.
The console forgets the key as soon as the first valid ticket is accepted.
Do not start this mode on untrusted networks. Only a genuinely allocated
session from the user's account is supported. The desktop bridge is not a
license, regional or subscription bypass. It cannot authorize itself.
No service connection has been attempted or verified by the developer.
