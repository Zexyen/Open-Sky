#!/usr/bin/env python3
"""Builds the Linux release: a .tar.gz and an .AppImage in build/release, with SHA256SUMS.txt.

    python3 scripts/build_open_sky.py pipeline   # first, for the games' code
    python3 scripts/release.py

It's built in ps2-port-engine's Ubuntu 22.04 container (Docker), so it runs on glibc 2.35 and later. There are two
executables, as open-sky starts open-sky-sse4 by itself on a processor without AVX2. The engine's packager refuses one
that names a folder of this PC or needs a C++ runtime installed. Tagging and publishing are done by hand.
"""

import argparse
import hashlib
import os
import shlex

from build_open_sky import BUILD, GAMES, GENERATED, ROOT, config, generate, run

# the engine's tools, which build_open_sky puts on the path
import deps_cache
import linux
import package
import port as engine_port

TARGET = "open-sky"
OUT = BUILD / "linux"
RELEASE = {"name": "Open-Sky", "app_name": "Open Sky", "icon": "docs/brand/icon/open-sky-icon-256.png",
           "extras": {"LICENSE.txt": "LICENSE"}}


def build() -> None:
    linux.image()
    cache = deps_cache.default_cache_dir()
    deps = deps_cache.ensure_deps(cache) if cache else {}
    mounts, options = [], []
    if deps:
        mounts = ["-v", f"{cache}:/deps:ro"]
        options = [*deps_cache.cmake_args(deps, root_override="/deps"),
                   *(f"-DCMAKE_{language}_FLAGS=-ffile-prefix-map=/deps/=_deps/" for language in ("C", "CXX"))]
    steps = ["export CCACHE_DIR=/build/ccache"]
    for name, avx2 in ((TARGET, "ON"), (f"{TARGET}-sse4", "OFF")):
        steps += [shlex.join(["cmake", "-S", str(ROOT), "-B", f"/build/{name}", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                              "-DCMAKE_C_COMPILER=clang-19", "-DCMAKE_CXX_COMPILER=clang++-19",
                              "-DCMAKE_C_COMPILER_LAUNCHER=ccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache",
                              "-DPS2_HOST_GLSLANG=/opt/glslang/bin/glslang", f"-DPS2HOST_AVX2={avx2}",
                              "-DOPEN_SKY_GAMES=" + ";".join(GAMES),
                              f"-DOPEN_SKY_GENERATED_DIR={GENERATED}",
                              "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc", *options]),
                  f"cmake --build /build/{name} --target {TARGET} -j {engine_port._build_jobs()}",
                  shlex.join(["cp", f"/build/{name}/{TARGET}", str(OUT / name)])]
    steps += [linux._export_licences_script(f"/build/{TARGET}", str(OUT / "cmake"), dep_dirs=deps),
              f"chown -R {os.getuid()}:{os.getgid()} {shlex.quote(str(OUT))}"]
    OUT.mkdir(parents=True, exist_ok=True)
    # the generated files include the lifted ones by their full path, so the folder has the same one in the container
    run("docker", "run", "--rm", "-v", f"{ROOT}:{ROOT}", "-v", "open_sky_linux:/build", *mounts, "-w", ROOT,
        linux.IMAGE, "bash", "-c", " && ".join(steps))


def main() -> None:
    generate(argparse.Namespace(games=GAMES))
    build()
    package.FILE_LICENCES += [(f"{font} (font, in the launcher)", str(ROOT / "port" / "fonts" / f"OFL-{font}.txt"))
                              for font in ("Orbitron", "Rajdhani")]
    files = package.package_linux(str(ROOT), TARGET, "Open Sky", config("acnx")["version"], RELEASE, str(BUILD),
                                  str(OUT / "cmake"), str(ROOT), fmt="all")
    sums = "".join(f"{hashlib.sha256(open(f, 'rb').read()).hexdigest()}  {os.path.basename(f)}\n" for f in files)
    (BUILD / "release" / "SHA256SUMS.txt").write_text(sums, encoding="utf-8")
    print(sums, end="")


if __name__ == "__main__":
    main()
