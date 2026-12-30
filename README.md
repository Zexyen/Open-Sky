# Open Sky

An early native PC port of three PS2 *Armored Core* games, statically recompiled
into one executable on [ps2-port-engine](https://github.com/Zexyen/ps2-port-engine):

| Game | Folder | Disc |
|---|---|---|
| *Armored Core: Nexus* | `games/acnx` | `SLUS-20986` (Evolution) and `SLUS-21079` (Revolution) |
| *Armored Core: Nine Breaker* | `games/acnb` | `SLUS-21200` |
| *Armored Core: Last Raven* | `games/aclr` | `SLUS-21338` |

> **No game material here.** This repository holds no game code, assets, disc
> images or BIOS files. You need your own disc images of the USA versions, and
> everything taken from them stays on your machine.

## Status

All three games boot to their garage, start an AC test and return to the menu.
This is a base to build on, not something to play yet:

- There's no sound. The games' own sound driver is replaced by one that stays silent.
- Movies are skipped, as they wait for their sound.
- Story missions haven't been tested.
- *Nexus* can't change discs while it's running.
- There's no launcher.
- Only Linux builds have been tested.

What's known about the games is in [docs/FINDINGS.md](docs/FINDINGS.md).

## Build

You need Linux x86-64, Python 3, clang, CMake, Ninja, and about 32 GB of memory
to build at full speed.

1. Get the source and the engine:

   ```sh
   git clone --recursive https://github.com/Zexyen/Open-Sky
   cd Open-Sky
   ```

2. Put your disc images in this folder, named as in each `games/*/game.json`
   (`iso`). Links work too. *Nexus* only needs the Evolution disc for the build,
   as both discs run the same code.

3. Build everything, from the discs to `build/open-sky`:

   ```sh
   python3 scripts/build_open_sky.py pipeline
   ```

After a change in `port/`, `build` on its own is enough. Add `--games acnx` to
work on one game.

`lift --verify` also checks every function against the original code in an
emulator. It takes over an hour, and remembers what it has already checked.

## Run

```sh
build/open-sky --disc "Armored Core - Last Raven (USA).iso"
```

The disc decides which game runs. Settings and the memory card are kept in
`~/.local/share/open-sky`.

While developing, use the script instead. It passes on any ps2-port-engine
option, and records code the lifter missed so that the next `build` includes it:

```sh
python3 scripts/build_open_sky.py run aclr -- --window --gpu --memcard build/memcard
```

## Layout

```text
engine/     ps2-port-engine (submodule)
games/      each game's configuration, and its menu and mission overlays
port/       the entry point and each game's overrides
scripts/    build_open_sky.py, and boot_test.py to check all three still run
docs/       what's known about the discs and the code
```
