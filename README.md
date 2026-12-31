# Open Sky

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: light)" srcset="docs/brand/logo/open-sky-logo-light.svg">
    <img src="docs/brand/logo/open-sky-logo-dark.svg" alt="Open Sky" width="480">
  </picture>
</p>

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

All three games boot to their garage, start an AC test and return to the menu,
with movies, music and sound effects.
This is a base to build on, not something to play yet:

- Story missions haven't been tested.
- *Nexus* can't change discs while it's running. Close it and start the other
  disc from the launcher.
- Only Linux builds have been tested.
- Split screen hasn't been tested in a picture that isn't 4:3.

What's known about the games is in [docs/FINDINGS.md](docs/FINDINGS.md).

## Download

Linux x86-64 builds are on the [releases page](https://github.com/Zexyen/Open-Sky/releases).
They need glibc 2.35 or later (Ubuntu 22.04, Debian 12, SteamOS) and Vulkan 1.1.
Then go to [Run](#run).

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

`python3 scripts/release.py` makes the packages for a release, in
`build/release`. It needs Docker, and the version is `version` in each
`games/*/game.json`.

## Run

```sh
build/open-sky
```

This opens the Affogato launcher. It looks for your disc images in the folder you
start it from, next to `open-sky` and in `~/.local/share/open-sky`, and remembers
where they are. For a disc that's somewhere else, go to **ASSEMBLY** and press
**BROWSE**. Then pick a game, and it starts in the same window. You can use a
keyboard, a mouse or a controller, and [Mouse and keyboard](#mouse-and-keyboard) has the keys.

F9 (or L3 and R3 together) opens the PC settings over the running game: resolution, aspect ratio,
fullscreen, V-sync, HDR, anti-aliasing, motion blur, volume, the keyboard's keys and the mouse. Changes apply
right away and are saved, and an amber dot marks anything that isn't at its default.
The game doesn't pause, but it gets no input while the panel is open.

**Resolution** goes up to 6 times the PS2's. Missions are drawn at 512x224 a field, so
they need a higher setting than the menus do: 4x (2048x896) is a good start on a 1080p
screen. Movies and the games' own 2D art stay as sharp as they are on the disc.

**Aspect ratio** has the usual shapes and one that fills the window. For any other,
from 1:2 to 5:1, put it in `~/.local/share/open-sky/pc_settings.ini` while the game
isn't running:

```ini
aspect=2.35:1
```

A wider picture shows more of the world to the sides, and a narrower one more of it
above and below. Menus keep their shape in the middle, movies are shown at 4:3, and
the mission HUD goes to the sides. F10 moves the HUD's parts if you'd rather have them
somewhere else. In a wide picture the menus' text gets few pixels at 1x, so raise the
resolution too.

To skip the launcher, name the disc, which decides which game runs:

```sh
build/open-sky --disc "Armored Core - Last Raven (USA).iso"
```

Settings and the memory card, which all the games share, are kept in
`~/.local/share/open-sky`.

While developing, use the script instead. It passes on any ps2-port-engine
option, and records code the lifter missed so that the next `build` includes it:

```sh
python3 scripts/build_open_sky.py run aclr -- --window --gpu --memcard build/memcard
```

## Mouse and keyboard

In a mission the mouse turns the AC and its view directly, at any speed, not through a stick. The mouse is captured
while you play, and let go when you pause, open the settings or switch windows.

| Key or button | In a mission | In a menu |
|---|---|---|
| Mouse | Turn and look | |
| Left button | Fire weapon | Confirm |
| Right button | Left arm | Back |
| Middle button, `R` | Center the view | |
| Wheel | Change weapon | Up and down |
| `W` `A` `S` `D` | Move and strafe | Up, left, down, right |
| `Space` | Boost and jump | Confirm |
| `Left Shift` | Overboost | |
| `F` | Extension | |
| `G` | Inside weapon | |
| `Esc` | Pause | Back |

These follow the game's own Key Assign. The controller buttons on the keyboard (arrows, `X`, `Z`, `C`, `V` and so on)
still work, and `V` is the one for purging. The mouse's sensitivity and Invert Y are on the MOUSE tab of the PC
settings. In a split screen the mouse and these keys are player 1's.

The button prompts in the menus follow what you last pressed: keys for the keyboard and mouse, an Xbox controller's
buttons, or the games' own for a PlayStation controller. Any other controller gets the Xbox ones. The Key Assign screen
shows the controller buttons' keys (`C` for Circle, for example), as those are what it changes. The "PUSH START button"
on the title screens and the picture of the controller stay as they are.

## Layout

```text
engine/     ps2-port-engine (submodule)
games/      each game's configuration, and its menu and mission overlays
port/       the entry point, the launcher, the settings panel, widescreen, button prompts and each game's overrides
scripts/    build_open_sky.py, boot_test.py to check all three still run, and release.py
docs/       what's known about the discs and the code, and the logos
```

The launcher's fonts, Orbitron and Rajdhani, are under the SIL Open Font License
(`port/fonts/OFL-*.txt`).

## Brand

<picture>
  <source media="(prefers-color-scheme: light)" srcset="docs/brand/logo/open-sky-mark-light.svg">
  <img src="docs/brand/logo/open-sky-mark.svg" alt="Open Sky logomark" width="96">
</picture>

The O of the logo is a setting sun, and on its own it's the logomark. The logo and
logomark are in [docs/brand/logo](docs/brand/logo/), and the app icon is in
[docs/brand/icon](docs/brand/icon/).
