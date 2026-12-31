#!/usr/bin/env python3
"""Plays each game from boot into an AC test and back, and checks its overlays were swapped and there was sound.

    python3 scripts/boot_test.py [acnx acnb aclr]

The button presses are games/<game>/port/runs/ac_test.args. Pictures, sound and logs go to build/boot_test/<game>.
"""

import array
import re
import subprocess
import sys
import tempfile
import wave

from build_open_sky import BUILD, GAMES, ROOT, disc

LOAD_OVERLAY = {"acnx": "0x00194A30", "acnb": "0x001E3470", "aclr": "0x001CC6A0"}
MENU, MISSION = 1, 0


def problems(log: str, function: str) -> list[str]:
    """What went wrong in a run, from its log."""
    found = []
    if not re.search(r"^stopped: frame \d+ reached", log, re.M):
        stopped = re.search(r"^stopped: .*", log, re.M)
        found.append(stopped.group(0) if stopped else "it ended without a report")
    asked = [int(a, 16) for a in re.findall(rf"^\[watch\] {function}\b.*? a0=([0-9A-F]+)", log, re.M)]
    worked = [int(v, 16) for v in re.findall(rf"^\[watch\] {function}\b.*? returned v0=([0-9A-F]+)", log, re.M)]
    if asked[-3:] != [MENU, MISSION, MENU]:
        found.append(f"overlays loaded: {asked}, not menu, mission, menu")
    if len(worked) != len(asked) or not all(worked):
        found.append(f"an overlay didn't load: {worked}")
    return found


def loudest(path) -> int:
    """The loudest sample of a recording, out of 32767."""
    with wave.open(str(path)) as sound:
        samples = array.array("h", sound.readframes(sound.getnframes()))
    return max(max(samples, default=0), -min(samples, default=0))


def start(game: str, card: str):
    out = BUILD / "boot_test" / game
    out.mkdir(parents=True, exist_ok=True)
    presses = (ROOT / "games" / game / "port" / "runs" / "ac_test.args").read_text(encoding="utf-8").split()
    log = open(out / "log.txt", "w+", encoding="utf-8", errors="replace")
    # An empty memory card every time, as a save would change what the title menu offers.
    return log, subprocess.Popen(
        [str(BUILD / "open-sky"), "--disc", str(disc(game)), "--virtual-time", "--gpu", "--memcard", f"{card}/{game}",
         "--watch", LOAD_OVERLAY[game], "--frames", str(out), "--frames-from", "4400", "--timeout", "240",
         "--audio-wav", str(out / "sound.wav"),
         "--discover", str(ROOT / "games" / game / "build" / "discovered.txt"), *presses],
        stdout=log, stderr=subprocess.STDOUT)


def main() -> int:
    failed = 0
    with tempfile.TemporaryDirectory() as card:
        runs = {game: start(game, card) for game in sys.argv[1:] or GAMES}
        for game, (log, process) in runs.items():
            process.wait()
            log.seek(0)
            wrong = problems(log.read(), LOAD_OVERLAY[game])
            if loudest(BUILD / "boot_test" / game / "sound.wav") < 1000:
                wrong.append("no sound")
            print(f"{game}: {'; '.join(wrong) or 'ok'}")
            failed += bool(wrong)
    return failed


if __name__ == "__main__":
    raise SystemExit(main())
