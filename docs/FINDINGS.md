# Findings

## Discs and code

| | Nexus | Nine Breaker | Last Raven |
|---|---|---|---|
| Executable | `SLUS_209.86`, `SLUS_210.79` | `SLUS_212.00` | `SLUS_213.38` |
| Overlays load at | `0x01D47500` | `0x01DF5F00` | `0x01C36380` |
| `__LoadOverlay` | `0x00194A30` | `0x001E3470` | `0x001CC6A0` |

- The executable and both overlays are the same bytes on both Nexus discs. Only
  `SYSTEM.CNF` and data files differ, so one lift covers both.
- Nexus and Nine Breaker share about 60% of their code. Last Raven shares about
  15% with the two of them, and most of it is new C++.
- Nine Breaker's executable still has its debug information (DWARF 1), with 6,582
  named functions. About half of Nexus's code can be named from it, and 8% of
  Last Raven's.

## Overlays

Each game keeps its menus in `OLMENU.BIN` and its missions in `OLSORTIE.BIN`,
which load at the same address in turn. `__LoadOverlay(1)` loads the menus and
`__LoadOverlay(0)` the missions: it reads the file, calls `FlushCache(2)`, clears
the BSS and, in Last Raven, runs the C++ constructors listed at the end of the
file. Those constructors sit after the text section, so Last Raven's overlays
have two code ranges.

`0x01C46E10` in Last Raven is a different function in each overlay, and both
start with the same 16 bytes. It's the only one in the three games.

## Sound

The three use the same RPC servers: `0x101A` for sound (`FSSDIVAG.IRX`) and
`0x4010` for streaming (`FSMFSTRM.IRX`). Nexus and Nine Breaker have identical
drivers. Last Raven's are a newer version, where a request answers non-zero when
it worked.

The drivers run as they are in the engine's IOP interpreter (`RunSoundModules`
in `port/common.cpp`), together with Sony's sequencer and synth modules. They
call back into the EE, which the engine couldn't do before. Some have no name, so
they're picked by size: `unnamed-6207` is `fssd`, `unnamed-18895` the ADS plugin,
`unnamed-21647` the synth plugin and `unnamed-14607` the EVAG one.

- Nexus and Nine Breaker don't ask for music on their title screens, so those are
  silent apart from the menu sounds.
- Last Raven plays its streamed music in mono. The tracks are stereo, but the game
  asks for both channels at pan `0x100`, which is the centre (`0x0013F5D0`, called
  from `0x002372F0`). That hasn't been compared with a console.
- The title music in Last Raven is at LBA 269321, in `BMSS.DAT`: an `SShd` header,
  then 48 kHz stereo ADPCM with 0x400 bytes a channel.

## Picture

Missions are drawn at 512x224, one field at a time, and menus at 640x448. How a
mission's picture gets to the screen matters for resolution scaling, as every step
that goes through GS memory brings it back to 1x:

- Nexus and Nine Breaker draw the scene at FBP `0x38` in 24 bits (`PSMCT24`), then
  the motion blur and HUD over it in 32. Sprites copy that to FBP `0` in 24 bits,
  which is shown as 32.
- Last Raven draws everything at FBP `0x38` in 32 bits, and a GS local copy moves
  it to FBP `0`.

The engine keeps the scaled picture through all of these. `boot_test.py` plays at 4x and
checks that the scene, not just the HUD, was shown at 4x.

Nexus's bloom adds the scene to itself in a strip of 16 triangles, with its texels at their corners. Above 1x that read
from the triangle before, and left bright lines on the left of the picture until the engine made those pixels read
themselves.

The orange light on Nexus's ACs while they boost is the game's own. PCSX2 lights the same parts.

## Performance

- All three wait for the vertical blank in `sceGsSyncV`'s two loops, which poll `INTC_STAT`. `SleepInBlankWaits`
  lets the game's thread sleep there, as it kept a whole core busy otherwise.
- Last Raven sends the same 256x256 font to `0x3A60` before nearly every line of text, about 260 times a picture in
  the menus, and draws each letter with a `REGION_CLAMP` of its own. The buffer is 320 wide, which is two and a half
  pages of a 4-bit texture. Its 3D preview is drawn in the same memory every picture.
- It also clears GS memory a 64x32 page at a time when it starts, so the engine has over 500 images to keep track of.
- `FSSDIVAG.IRX` waits 43 microseconds by reading the clock in a loop. Under `--virtual-time` the clock stands still
  there, so it runs until its slice is used up.

## Movies

The players read their `.PSS` files with `sceCdStRead` (N-command 9), not
`sceCdRead`. The audio is 48 kHz PCM on core 1, started partway into its buffer
(`sceSdBlockTrans` mode `0x13`). Nexus's movies carry a second, surround track.
Cross skips a movie in Nexus and Nine Breaker, and Start in Last Raven.

They're decoded on the CPU, as graphics cards have mostly dropped MPEG-2 (Vulkan never had it). The parts a graphics card
could still do, the IDCT and the colours, are about 1% of a core. The player's threads hand over to each other with
`mpg_SwitchThread` while they wait, and `SleepInMovies` lets them sleep once none of them has anything to do.

## Picture shape

`port/widescreen.cpp` does it for all three, from the engine's `aspect` setting,
with each game's addresses in `port/<game>.cpp`. At 4:3 the frames are the same
bytes as without it.

- Menus are drawn at 640x448 and missions at 512x224, and both are centred on the
  GS's (2048, 2048). So are the views of a split screen, which have their own
  `XYOFFSET`. Offscreen targets have others.
- `sceVu0ViewScreenMatrix` makes every camera but one: Nexus and Nine Breaker's
  mission camera (`CAM_UpdateViewScreenMatrix`) writes its matrices itself. In
  those two, an x scale above the y scale means it's for the screen. Reflections
  and shadows use equal ones.
- Those two leave out models from the angle of a 4:3 view, `320 / distance` and
  `224 / distance`, kept as ten floats from `s_sin_fovx`. Last Raven leaves out
  what's outside 2047 pixels either side, which is already wide enough.
- Their 2D goes out on PATH3 as it's drawn, some of it from code that writes the
  GIF's registers itself. PATH2 only has shadows, which are projected already.
- Last Raven's 2D goes in a display list (`*0x002B815C`, its end at `+8`) that's
  sent on PATH2 later, so what drew a packet is known from its address. There are
  two lists that take turns, each a start, a size and an end (`+0`, `+4`, `+8`).
- The lock-on box is made of lines projected from the 3D, so it narrows with the
  view and still shows where the lock works. It mustn't be narrowed again as 2D.
- Some of the menus' panels wait just outside the 4:3 picture to slide in, and
  the loading screen's light passes behind a mask that ends at its edge. Both are
  cut off there.
- Last Raven's menus have windows with a view of their own, each with its
  `XYOFFSET` and `SCISSOR`, and a shade over the picture made of 12 sprites.

## Mouse and keyboard

`port/controls.cpp` does it for all three, with each game's addresses in `port/<game>.cpp`. Nine Breaker's debug
information names everything here, and Nexus and Last Raven have the same code at other offsets.

| | Nexus | Nine Breaker | Last Raven |
|---|---|---|---|
| `AcUidev_Update` | `0x001190D0` | `0x00164F00` | `0x00168030` |
| `__ExecViewAng` | `0x0010E2B0` | `0x0015A020` | `0x01C3F720`, mission overlay |
| AC's heading | `+0x84` | `+0x84` | `+0x24` |
| AC's view angle | `+0x50` | `+0x50` | `+0x1FF0` |

- `AcUidev_Update` leaves each AC's held and pressed buttons and its sticks, before anything reads them. Its key
  config table says which button is which action, and whether the layout moves with a stick (Type A, the default).
- The mouse is added to the heading and the view angle after `__ExecViewAng`, so it isn't held to the AC's turn speed.
- Circle goes back in the menus of all three.

## Not lifted

Five functions in each executable are refused, for the same reasons in all three:
two use `cfc2` on a VU0 flag register, and there's one each for `vsqi`, `vlqi`
and `tlbwi`.
