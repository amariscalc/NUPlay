# NUPlay's icon on the HOME menu

`nuplay-home.nro` puts an icon of NUPlay on the console's HOME menu, or takes it off. NUPlay carries it inside and starts it from **Settings → NUPlay in the HOME menu**; it is a program of its own, and starts NUPlay again when it ends. Tested on a console with firmware 23.0.1 and kaiHEN 20261201.1.

The icon is a small title installed in the console's memory (about 0.3 MB). Opening it needs kaiHEN 20261201.1 or newer, loaded, with its LayeredFS on and the `seedswap-sig` plugin, which is put on the card the first time. kaiHEN 1.0.0 or newer starts it at once; with older ones it starts with kaiHEN after a restart. Installing titles can damage the console or get it banned: keep it offline and back it up.

It needs what only the user has: `/switch/prod.keys` from their own console, and an installed Switch 2 game or demo whose permissions are read from the console. That game isn't changed. Nothing of Nintendo's is included here.

| File in `/switch/NUPlay/home` | |
| --- | --- |
| `icon.ini` | there while the icon is added: its title and the game it was made with |
| `waiting.txt` | the plugin was put on the card and the console has to be restarted |
| `log.txt` | what was done, for when something fails |

## Sources

| Folder | From | License |
| --- | --- | --- |
| `source`, `tests` | NUPlay | GPL-2.0-only |
| `seedswap`, `plugin`, `standin` | SeedSwap 1.13.0 (`de918a3`) by Hinoaaaaaf212: its installer, without its screens, library, mods or MTP | GPL-2.0-only |
| `forwarder` | SW2 NRO Forwarder by ImDella, by way of viejunerd's nxflow_home | GPL-2.0-only |
| `loader` | ounce-hbloader (`36b31e8`), changed to open the NRO named in it | [ISC](loader/LICENSE.md) |

`make` builds it with devkitA64 and libounce; `tests/build.sh NUPlay.nro` runs it on a PC against a made-up console.
