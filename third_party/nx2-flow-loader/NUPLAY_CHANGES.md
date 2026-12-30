# nx2-flow's game loader, as NUPlay uses it

From [nx2-flow](https://github.com/Olmectron/nx2-flow) by Olmectron, commit `e4f12c1e2d3b2a3b335f58200845f58c4d4df7c5` (loader
0.3.2). MIT ([loader/LICENSE](loader/LICENSE)); `menu/source/usb`, which the loader is built with, is GPL-2.0-or-later. NUPlay
starts the program built from it (`nuplay-direct.nro`) when a Switch 1 game's mode is "direct".

Only what the loader is built from is here. What NUPlay changed (December 2026):

- its folder is `/switch/GAMES/.nx2`, not `/nx2-flow` (`nx2.h`, `rom.c`, `main.c`, `game.c`);
- the modules for Switch games are read from the console at each start and not saved; the card's, when there, are the second choice
  (`game.c`, `module_console`);
- `/switch/GAMES/.nx2/last-start.txt` says whether the game could be opened: `ok`, `32bit`, `modules` or `game` (`main.c`, `game.c`);
- the version says `0.3.2-nuplay` (`tools/build_loader.py`).

No file of Nintendo's, and no key, is part of it.
