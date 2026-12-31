Open Sky {version}
==================

An unofficial, fan-made PC port of three PS2 games in one program:

  Armored Core: Nexus          SLUS-20986 (Evolution), SLUS-21079 (Revolution)
  Armored Core: Nine Breaker   SLUS-21200
  Armored Core: Last Raven     SLUS-21338

The games' PS2 programs were recompiled for PC, so they don't run in an
emulator. There are no assets or disc files in this download: no textures,
models, sounds, music or movies. You need disc images made from your own discs,
and only the USA versions listed above work.

Not affiliated with or endorsed by FromSoftware, Agetec or Sony Interactive
Entertainment. Armored Core is a trademark of FromSoftware, Inc.


What works
----------

This is an early version, and a base to build on more than something to play
yet. All three games boot to their garage, start an AC test and return to the
menu, with movies, music and sound effects.

- Story missions haven't been tested.
- Nexus can't change discs while it's running. Close it and start the other
  disc from the launcher.
- Split screen hasn't been tested in a picture that isn't 4:3.


What you need
-------------

- Linux x86-64 with glibc 2.35 or later (Ubuntu 22.04, Debian 12, SteamOS)
- A processor with AVX2, or at least SSE4.1: open-sky starts open-sky-sse4 by
  itself when there's no AVX2, so keep the two together
- A graphics card with Vulkan 1.1
- Your own disc images, as .iso, .chd or .cue with .bin


Getting started
---------------

1. Put your disc images in ~/.local/share/open-sky, or next to open-sky if you
   have the .tar.gz.
2. Run ./open-sky. For the AppImage, make it executable first:
   chmod +x Open-Sky-*.AppImage
3. Pick a game in the launcher. If it didn't find your disc, go to ASSEMBLY and
   press BROWSE.

To skip the launcher: ./open-sky --disc "your disc image.iso"

  F9, or L3 and R3 together   settings
  F10                         move the parts of the HUD
  F1                          FPS counter
  F11                         fullscreen

In a mission the mouse turns the AC and its view. The left button fires, the
right one uses the left arm and the wheel changes weapon. WASD moves, Space
boosts and jumps, Left Shift is overboost, F the extension, G the inside weapon,
R centres the view and Esc pauses. In the menus the left button and Space
confirm, the right button and Esc go back, and the wheel and WASD move.

The button prompts in the menus follow what you last pressed: the keyboard's keys,
an Xbox controller's buttons, or the games' own for a PlayStation controller.

Your settings and the memory card, which all the games share, are in
~/.local/share/open-sky.


Reporting a problem
-------------------

Open an issue at https://github.com/Zexyen/Open-Sky/issues with the game, what
you were doing and your graphics card. There's no log file yet, so start it from
a terminal and add what it prints:

  ./open-sky 2>&1 | tee open-sky.log


Licences
--------

Open Sky's own code is under the MIT licence (LICENSE.txt), which doesn't cover
the games. The libraries and fonts in it are in THIRD-PARTY-NOTICES.txt.
