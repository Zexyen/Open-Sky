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

The drivers don't run in the engine's IOP interpreter yet. They need more of
`cdvdman` and `sifcmd` than it has, and the `fssd` library from `IRX.BIN`.

## Not lifted

Five functions in each executable are refused, for the same reasons in all three:
two use `cfc2` on a VU0 flag register, and there's one each for `vsqi`, `vlqi`
and `tlbwi`.
