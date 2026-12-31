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

Since December 30, 2026 NUPlay starts Switch 2 games with it too (before, with a loader 0.3.1 of its own file). For them, taken
from [N Launcher](https://github.com/davidkalil10/n-launcher)'s `tools/runtime_patches.py` (David Kalil) and written again for this
version:

- Mario Kart World: its SDK's heap is made larger before the one block of 7206 MB it asks for (`loader.c`; first found by
  [S2-Loader](https://github.com/flex36ty/S2-Loader), flex36ty, MIT);
- a NUP file with two programs (a Switch 2 Edition's): the Switch 2's goes over the Switch's, and a higher program number over a
  lower one (`game.c`, `title_rank`);
- Hyrule Warriors: Age of Imprisonment and ELDEN RING, one build of each: less memory for their graphics (`game.c`);
- Kirby and the Forgotten Land's Switch 2 Edition is told of 8960 MB, and Drag x Drive of 8192 (`main.c`);
- the display version a game is told is also read from a `control.nacp` beside a package's folders, and from the game's packages that
  hold no files; the log says so when the NUP has none (`game.c`);
- Red Dead Redemption's questions about paths of its saved data are answered (`gl2.c`).

A NUP file that holds a Switch game's program (its `main.npdm` says 01..., not 04...) is run with the Switch 2's code for Switch games,
as an NSP of one already was (`game.c`, `nup_title.h`); `compat=off` in the game's `game.cfg` leaves it out. Before, it was started as
a Switch 2 game and ended itself.

A Switch game with a table of heaps (`System/HeapSize`) is told of the Switch's 3285 MB, its program in them, and not of all that is
free (`memory_said.h`, `main.c`, `peek.c`); `memory=` in `game.cfg` still says otherwise. The log names the first 40 files it opens.

After a fault, `crash.txt` also has the registers and the callers from the console's report of it, and nothing else of that report
(`fault_said.h`, `erpt.c`).

A Switch 2 Edition's upgrade pack (add-on content with `System/AocUpgradeVersion.txt`) is laid over the game's files when the NUP file
has the Edition's Switch 2 program (`nup_upgrade.h`, `game.c`); `upgrade=off` in `game.cfg` leaves it out. That program goes over the
Switch's whatever title its package was given. Not tried with a whole NUP file yet.

A fault's report with none of the known register names has the names of its fields, without their values, in `crash.txt`.

Cyberpunk 2077's calls to the graphics driver are not watched, as with an empty file `nvnnative` in its folder (`nvnwatch.c`): it ended
at its start with them watched. The overlay is not available in it.

Breath of the Wild's Switch 2 Edition asks for one heap of 8920 MB, more than a console has left beside this loader, and doesn't look at
the refusal. It is given an address range of that size with a hole of what is missing (`heap_short.h`, `svc.c`): so it starts and draws, and ended at its
first scene with the hole 512 MB before the end. The hole is 128 MB before it now, and the log says what the game has written (`[heap]`).
