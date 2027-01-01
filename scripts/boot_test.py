#!/usr/bin/env python3
"""Plays each game from boot into an AC test and back at 4x, and checks its overlays were swapped, there was sound and
the mission was shown at that resolution.
Also checks that the launcher finds the discs, and that the launcher and the settings panel can be drawn.

It does it at 4:3 and at 16:9, where the middle of the picture has to be the 4:3 one, and once more with a left click in
place of every press of Cross, which also has to change the menus' button prompts to the keyboard's. In its mission it looks up and presses R, twice, which has to end
in the same view as without.

    python3 scripts/boot_test.py [acnx acnb aclr]

The button presses are games/<game>/port/runs/ac_test.args. Pictures, sound and logs go to build/boot_test/<game>,
and to <game>-wide, and the screens of the launcher and the settings panel to build/boot_test/launcher.
"""

import array
import os
import re
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

from build_open_sky import BUILD, GAMES, ROOT, config, disc

LOAD_OVERLAY = {"acnx": "0x00194A30", "acnb": "0x001E3470", "aclr": "0x001CC6A0"}
MENU, MISSION = 1, 0
IN_MISSION = {"acnx": 6350, "acnb": 5750, "aclr": 6000}     # a frame with the floor in view
IN_MENU = {"acnx": 5520, "acnb": 4740, "aclr": 5250}      # a frame with START at the top right
SCALE = 4
CENTERED = 3    # how far two frames of the same view can be apart, out of 255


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


def scaled(run: Path) -> bool:
    """Whether the mission in a capture was drawn at SCALE all the way to the screen.

    A picture blown up from 1x only changes every SCALE rows, and one drawn at 4x changes as much on each of them. This
    looks at a strip of floor on the left, as the HUD can be sharp over a scene that isn't.
    """
    capture = next(run.rglob("screen.bmp"), None)
    if not capture:
        return False
    bmp = capture.read_bytes()
    width = int.from_bytes(bmp[18:22], "little")
    left, right = int(width * 0.07), int(width * 0.24)
    rows = [bmp[54 + (y * width + left) * 4:54 + (y * width + right) * 4]
            for y in range(112 * SCALE, 156 * SCALE + 1)]      # of the 224 lines in a field
    steps = [sum(abs(a - b) for a, b in zip(*pair)) for pair in zip(rows, rows[1:])]
    change = [sum(steps[i::SCALE]) for i in range(SCALE)]
    return min(change) > max(change) / 2


def folder(game: str, aspect: str) -> Path:
    return BUILD / "boot_test" / (game if aspect == "4:3" else f"{game}-wide")


def picture(path) -> tuple[int, int, bytes]:
    """A frame's width, height and pixels, four bytes each."""
    data = path.read_bytes()
    width, height = struct.unpack_from("<ii", data, 18)
    return width, abs(height), data[54:]


def difference(narrow, wide, squeeze: float) -> float:
    """How far a wide frame's middle, `squeeze` of its width, is from the 4:3 frame, out of 255."""
    width, height, a = narrow
    b = wide[2]
    total = count = 0
    for y in range(4, height, 8):
        for x in range(4, width, 8):
            i, j = (y * width + x) * 4, (y * width + int(width / 2 + (x - width / 2) * squeeze)) * 4
            total += sum(abs(a[i + c] - b[j + c]) for c in range(3))
            count += 3
    return total / count


def keeps_its_shape(game: str) -> bool:
    """Whether the 16:9 frames have the 4:3 ones in their middle. Films are the same in both, as the window does those."""
    squeezed = stretched = 0.0
    for path in sorted(folder(game, "4:3").glob("frame_*.bmp")):
        other = folder(game, "16:9") / path.name
        if not other.is_file() or other.read_bytes() == path.read_bytes():
            continue
        narrow, wide = picture(path), picture(other)
        squeezed += difference(narrow, wide, 0.75)
        stretched += difference(narrow, wide, 1.0)
    return 0 < squeezed < stretched / 2


def prompts_changed(game: str) -> bool:
    """Whether the mouse run has another prompt than the plain one where START is, and the same title on the left."""
    name = f"frame_{IN_MENU[game]:06d}.bmp"
    paths = [folder(game, "4:3") / name, BUILD / "boot_test" / f"{game}-mouse" / name]
    if not all(path.is_file() for path in paths):
        return False
    (width, height, a), (_, _, b) = map(picture, paths)

    def change(x0, x1):     # of the top of the picture, out of 255
        at = [(y * width + x) * 4 + c for y in range(int(height * 0.03), int(height * 0.07))
              for x in range(int(width * x0), int(width * x1)) for c in range(3)]
        return sum(abs(a[i] - b[i]) for i in at) / len(at)
    return change(0.78, 0.83) > 5 and change(0.02, 0.3) < 1


def look_and_center(game: str) -> list[str]:
    """The mouse looking up and R centering the view, twice, before the frame centered() looks at."""
    at = IN_MISSION[game]
    return ["--mouse", f"{at - 120}:0.5,0.3", "--key", f"R@{at - 100}-{at - 94}",
            "--mouse", f"{at - 80}:0.5,0.1", "--key", f"R@{at - 60}-{at - 54}"]


def centered(game: str) -> bool:
    """Whether R centered the view both times: the mouse run's mission looks as it does when the view never moved."""
    name = f"frame_{-(-IN_MISSION[game] // 30) * 30:06d}.bmp"     # a frame is saved every 30
    paths = [folder(game, "4:3") / name, BUILD / "boot_test" / f"{game}-mouse" / name]
    if not all(path.is_file() for path in paths):
        return False
    return difference(*map(picture, paths), 1.0) < CENTERED


def start(game: str, card: str, aspect: str, mouse: bool = False):
    out = BUILD / "boot_test" / f"{game}-mouse" if mouse else folder(game, aspect)
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("frame_*.bmp"):
        old.unlink()
    presses = (ROOT / "games" / game / "port" / "runs" / "ac_test.args").read_text(encoding="utf-8").split()
    if mouse:
        presses = clicked(presses) + look_and_center(game)
    log = open(out / "log.txt", "w+", encoding="utf-8", errors="replace")
    # An empty memory card every time, as a save would change what the title menu offers. The capture goes beside it.
    return log, subprocess.Popen(
        [str(BUILD / "open-sky"), "--disc", str(disc(game)), "--virtual-time", "--gpu", "--memcard", f"{card}/{out.name}/memcard",
         "--setting", f"aspect={aspect}",
         "--watch", LOAD_OVERLAY[game], "--frames", str(out), "--frames-from", "4400", "--timeout", "240",
         "--audio-wav", str(out / "sound.wav"), "--setting", f"resolution={SCALE}x",
         "--discover", str(ROOT / "games" / game / "build" / "discovered.txt"), *presses],
        stdout=log, stderr=subprocess.STDOUT,
        env={**os.environ, "PS2HOST_CAPTURE_FRAME": str(IN_MISSION[game])})


def clicked(presses: list[str]) -> list[str]:
    """The same presses, with left clicks for Cross."""
    out = []
    for option, value in zip(presses[::2], presses[1::2]):
        if option == "--press" and value.startswith("cross@"):
            first, last = map(int, value.split("@")[1].split("-"))
            for frame in range(first, last):
                out += ["--mouse", f"{frame}:0.5,0.5,L"]
            out += ["--mouse", f"{last}:0.5,0.5"]
        else:
            out += [option, value]
    return out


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
        runs = {(game, aspect): start(game, card, aspect) for game in games for aspect in ("4:3", "16:9")}
        for (game, aspect), (log, process) in runs.items():
            process.wait()
            log.seek(0)
            wrong = problems(log.read(), LOAD_OVERLAY[game])
            if aspect == "4:3" and loudest(BUILD / "boot_test" / game / "sound.wav") < 1000:
                wrong.append("no sound")
            if not scaled(Path(card) / folder(game, aspect).name):
                wrong.append(f"the mission wasn't shown at {SCALE}x")
            if aspect != "4:3" and not keeps_its_shape(game):
                wrong.append("the middle isn't the 4:3 picture")
            print(f"{game} {aspect}: {'; '.join(wrong) or 'ok'}")
            failed += bool(wrong)
        runs = {game: start(game, card, "4:3", mouse=True) for game in games}
        for game, (log, process) in runs.items():
            process.wait()
            log.seek(0)
            wrong = problems(log.read(), LOAD_OVERLAY[game])
            if not prompts_changed(game):
                wrong.append("the prompts aren't the keyboard's")
            if not centered(game):
                wrong.append("R didn't center the view")
            print(f"{game} mouse: {'; '.join(wrong) or 'ok'}")
            failed += bool(wrong)
    return failed


if __name__ == "__main__":
    raise SystemExit(main())
