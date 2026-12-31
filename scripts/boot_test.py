#!/usr/bin/env python3
"""Plays each game from boot into an AC test and back, and checks its overlays were swapped and there was sound.
Also checks that the launcher finds the discs, and that the launcher and the settings panel can be drawn.

    python3 scripts/boot_test.py [acnx acnb aclr]

The button presses are games/<game>/port/runs/ac_test.args. Pictures, sound and logs go to build/boot_test/<game>,
and the screens of the launcher and the settings panel to build/boot_test/launcher.
"""

import array
import os
import re
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

from build_open_sky import BUILD, GAMES, ROOT, config, disc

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


def launcher_problems(games: list[str]) -> list[str]:
    """What's wrong with the launcher, started without a window next to the discs."""
    out = BUILD / "boot_test" / "launcher"
    out.mkdir(parents=True, exist_ok=True)
    keys = {game: f"disc_{config(game)['executable']}" for game in games}
    with tempfile.TemporaryDirectory() as data:
        settings = Path(data) / "open-sky" / "pc_settings.ini"
        settings.parent.mkdir()
        # a disc that has moved since last time has to be found again
        settings.write_text(f"{keys[games[0]]}=/moved/away.iso\n", encoding="utf-8")
        code = subprocess.run([str(BUILD / "open-sky")], cwd=ROOT,
                              env={**os.environ, "XDG_DATA_HOME": data, "OPEN_SKY_DUMP_SCREENS": str(out)}).returncode
        saved = dict(line.split("=", 1) for line in settings.read_text(encoding="utf-8").splitlines() if "=" in line)
    found = [f"{game}'s disc wasn't found" for game, key in keys.items() if not Path(saved.get(key, "")).is_file()]
    return found + ([f"it ended with {code}"] if code else [])


def main() -> int:
    games = sys.argv[1:] or list(GAMES)
    wrong = launcher_problems(games)
    print(f"launcher: {'; '.join(wrong) or 'ok'}")
    failed = int(bool(wrong))
    with tempfile.TemporaryDirectory() as card:
        runs = {game: start(game, card) for game in games}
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
