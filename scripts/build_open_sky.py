#!/usr/bin/env python3
"""Builds Open Sky: Nexus, Nine Breaker and Last Raven in one executable.

    python3 scripts/build_open_sky.py pipeline              # discs to build/open-sky
    python3 scripts/build_open_sky.py build                 # after a change to port/
    python3 scripts/build_open_sky.py run acnx -- --window --gpu

Each game's code is compiled in a namespace of its own, so all three can be
linked together. The menu and mission overlays go through ps2-port-engine's own
overlay support.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / "engine" / "tools"
BUILD = ROOT / "build"
GENERATED = BUILD / "generated"
GAMES = ("acnx", "acnb", "aclr")

sys.path[:0] = [str(TOOLS), str(ROOT / "engine")]


def run(*cmd, log: Path | None = None) -> None:
    print("+", " ".join(map(str, cmd)), flush=True)
    if not log:
        subprocess.run([str(c) for c in cmd], cwd=ROOT, check=True)
        return
    log.parent.mkdir(parents=True, exist_ok=True)
    with open(log, "w", encoding="utf-8") as out:
        code = subprocess.run([str(c) for c in cmd], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT).returncode
    if code:
        raise SystemExit(f"failed, see {log}:\n" + "".join(open(log, encoding="utf-8").readlines()[-15:]))


def side_by_side(commands) -> None:
    """Runs (command, log) pairs three at a time: a game has three parts, and lifting is one process each."""
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        list(pool.map(lambda c: run(*c[0], log=c[1]), commands))


def tool(name: str, part: Path, *args):
    return (sys.executable, TOOLS / name, "--game", part, *args), part / "build" / (Path(name).stem + ".log")


def config(game: str) -> dict:
    return json.loads((ROOT / "games" / game / "game.json").read_text(encoding="utf-8"))


def overlays(game: str) -> list[Path]:
    return [ROOT / "games" / game / o for o in config(game)["overlays"]]


def disc(game: str) -> Path:
    path = (ROOT / "games" / game / config(game)["iso"]).resolve()
    if not path.is_file():
        raise SystemExit(f"{game}: no disc image at {path}")
    return path


def extract(args) -> None:
    for game in args.games:
        run(sys.executable, TOOLS / "isotool.py", "extract", disc(game), config(game)["executable"],
            "OLMENU.BIN", "OLSORTIE.BIN", "-o", ROOT / "games" / game / "extracted")


def analyze(args) -> None:
    mains = [ROOT / "games" / g for g in args.games]
    side_by_side(tool("analyze.py", m) for m in mains)
    side_by_side(tool("signatures.py", m, "name") for m in mains)
    side_by_side(tool("vudiscover.py", m) for m in mains)
    side_by_side(tool("analyze.py", o) for g in args.games for o in overlays(g))


def lift(args) -> None:
    parts = [p for g in args.games for p in (ROOT / "games" / g, *overlays(g))]
    jobs = max(1, (args.jobs or (os.cpu_count() or 4) - 2) // 3)
    side_by_side(tool("lift.py", p, "--emit", *(("--jobs", jobs) if args.verify else ("--no-verify",))) for p in parts)


def generate(args) -> None:
    import port as engine_port
    from ps2decomp import game as game_config, naming, overlay

    manifests = []
    for name in args.games:
        folder, out = ROOT / "games" / name, GENERATED / name
        out.mkdir(parents=True, exist_ok=True)
        game = game_config.load(str(folder))
        space = f"open_sky_{name}"
        lifted = folder / "src" / "lifted"
        if not lifted.is_dir():
            raise SystemExit(f"{name}: nothing lifted yet, run `lift` first")

        # Code a run reached that the analysis missed. A null call gets recorded too, and it isn't code.
        pairs = {p for f in (folder / "config" / "discovered.txt", folder / "build" / "discovered.txt")
                 for p in engine_port.discovered_pairs(str(f)) if p[0]}
        ranges = [r for o in overlays(name) for r in game_config.load(str(o)).code_ranges]
        in_overlay = {p for p in pairs if p[0] == p[1] and overlay.in_code(ranges, p[0])}

        translated = set(engine_port.translated_functions(str(lifted)))
        found = engine_port.discovered_functions(game, "", {p for p in pairs - in_overlay if p[0] not in translated})
        files = {"discovered.cpp": "using namespace generated;\nusing namespace lifted;\n"
                                   + "\n".join(text for _source, text in found.values())}
        files.update({f"wrap_{f.name}": f'#include "{f.as_posix()}"' for f in sorted(lifted.glob("*.cpp"))})
        for stale in out.glob("wrap_*.cpp"):
            if stale.name not in files:
                stale.unlink()
        for file, body in files.items():
            engine_port._write_if_changed(str(out / file), f'#include "ps2rt/lifted.h"\n\nnamespace {space} {{\n{body}\n}}\n')

        names = {}
        for table in (folder / "build" / "names.csv", folder / "config" / "names.csv"):
            if table.is_file():
                names.update({a: v[0] for a, v in naming.load(str(table)).items()})
        functions = game.load_database()["functions"]
        addresses = translated | set(found)
        include = '#include "ps2host/host.h"\n'
        table = engine_port.dispatch_source(sorted(addresses), names,
                                            [f["addr"] for f in functions if f["size"] and f["addr"] not in addresses],
                                            {f["addr"]: f["size"] for f in functions})
        engine_port._write_if_changed(str(out / "dispatch.cpp"),
                                      include + f"\nnamespace {space} {{" + table.removeprefix(include) + "}\n")
        # The engine gives the table one fixed name, and here there are three.
        table = engine_port.overlays_source(game, str(out), in_overlay)
        engine_port._write_if_changed(str(out / "dispatch_overlays.cpp"),
                                      table.replace("kGuestOverlay", f"{space}_Overlay"))
        print(f"{name}: {len(translated)} functions, {len(found)} found at run time")
        manifests += [a for f in ("vu_discovered.txt", "vu_programs.txt") if (folder / "build" / f).is_file()
                      for a in ("--manifest", folder / "build" / f)]
    (GENERATED / "vu").mkdir(parents=True, exist_ok=True)
    run(sys.executable, TOOLS / "vurecomp.py", *manifests, "--out-dir", GENERATED / "vu")


def build(args) -> None:
    import port as engine_port

    generate(args)
    folder = BUILD / "cmake"
    run("cmake", "-S", ROOT, "-B", folder, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
        "-DCMAKE_C_COMPILER=clang", "-DCMAKE_CXX_COMPILER=clang++", "-DOPEN_SKY_GAMES=" + ";".join(args.games))
    run("cmake", "--build", folder, "--target", "open-sky", "-j", args.jobs or engine_port._build_jobs())
    shutil.copy2(folder / "open-sky", BUILD / "open-sky")
    print("ready:", BUILD / "open-sky")


def pipeline(args) -> None:
    for step in (extract, analyze, lift, build):
        step(args)


def play(args) -> None:
    found = ROOT / "games" / args.game / "build" / "discovered.txt"
    raise SystemExit(subprocess.run([str(BUILD / "open-sky"), "--disc", str(disc(args.game)), "--discover", str(found),
                                     *[a for a in args.options if a != "--"]]).returncode)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest="command", required=True)
    for step in (extract, analyze, lift, generate, build, pipeline):
        sub = commands.add_parser(step.__name__)
        sub.add_argument("--games", nargs="+", choices=GAMES, default=list(GAMES))
        sub.add_argument("--jobs", type=int)
        sub.add_argument("--verify", action="store_true", help="check every lifted function against the original (slow)")
        sub.set_defaults(step=step)
    sub = commands.add_parser("run")
    sub.add_argument("game", choices=GAMES)
    sub.add_argument("options", nargs=argparse.REMAINDER)
    sub.set_defaults(step=play)
    args = parser.parse_args()
    args.step(args)


if __name__ == "__main__":
    main()
