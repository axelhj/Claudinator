"""Build the three portable targets on Apple silicon. See docs/RELEASES.md."""
import argparse
import concurrent.futures
import hashlib
import os
from pathlib import Path
import subprocess as sp
import tempfile

here = Path(__file__).resolve().parent
repo = here.parents[1]
root = repo / ".tmp/distribution"
deps = root / "deps"
llvm = Path("/opt/homebrew/opt/llvm/bin")
lua = deps / "lua-5.1.5/src"
sqlite = deps / "sqlite-amalgamation-3550000"
mingw = deps / "mingw"
targets = ("mac", "win", "linux")


def run(*args, **kwargs):
    sp.run(args, check=True, **kwargs)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def fetch(url, path, expected):
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and digest(path) == expected:
        return path
    tmp = path.with_suffix(".part")
    run("curl", "-fsSL", "--retry", "2", "--max-time", "300", url, "-o", tmp)
    if digest(tmp) != expected:
        raise ValueError(f"Unexpected SHA-256 for {url}")
    tmp.replace(path)
    return path


def debian():
    def deb(line):
        sha, url = line.split()
        name = Path(url).name.split("_")[0] + ".deb"
        return fetch("https://deb.debian.org/debian/" + url, deps / "debs" / name, sha)

    lock = here / "debian.txt"
    sysroot = deps / "sysroot"
    stamp = sysroot / ".packages"
    if stamp.exists() and stamp.read_text() == digest(lock):
        return
    if sysroot.exists():
        raise SystemExit(f"Move the outdated sysroot aside first at {sysroot}")
    with tempfile.TemporaryDirectory(dir=deps) as tmp:
        with concurrent.futures.ThreadPoolExecutor(5) as pool:
            for package in pool.map(deb, lock.read_text().splitlines()):
                data = sp.check_output(["tar", "-xOf", package, "data.tar.xz"])
                run("tar", "-xf", "-", "-C", tmp, input=data)
        for link in ("lib", "lib64"):
            (Path(tmp) / link).symlink_to("usr/" + link)
        (Path(tmp) / ".packages").write_text(digest(lock))
        Path(tmp).rename(sysroot)


def prepare(platform):
    archive = fetch("https://www.lua.org/ftp/lua-5.1.5.tar.gz", deps / "lua.tar.gz",
                    "2640fc56a795f29d28ef15e13c34a47e223960b0240e8cb0a82d9b0738695333")
    if not (lua / "lua.h").exists():
        run("tar", "-xf", archive, "-C", deps)
    if platform != "mac":
        archive = fetch("https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip", deps / "sqlite.zip",
                        "c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782")
        if not (sqlite / "sqlite3.c").exists():
            run("unzip", "-oq", archive, "-d", deps)
    if platform == "win":
        archive = fetch("https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/"
                        "llvm-mingw-20261215-ucrt-macos-universal.tar.xz", deps / "mingw.tar.xz",
                        "b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c")
        if not (mingw / "bin/x86_64-w64-mingw32-clang").exists():
            mingw.mkdir(exist_ok=True)
            run("tar", "-xf", archive, "--strip-components=1", "-C", mingw)
    if platform == "linux":
        debian()


def build(platform, jobs):
    prepare(platform)
    lib = root / (platform + "-lib")
    lib.mkdir(exist_ok=True)
    env = os.environ.copy()
    cc = {
        "mac": ["/usr/bin/clang", "-mmacosx-version-min=14.0", "-DLUA_USE_POSIX"],
        "linux": [llvm / "clang", "--target=x86_64-linux-gnu", f"--sysroot={deps}/sysroot", "-fPIC", "-DLUA_USE_POSIX"],
        "win": ["x86_64-w64-mingw32-clang"],
    }[platform]
    if platform == "win":
        env["PATH"] = str(mingw / "bin") + ":" + env["PATH"]

    def archive(name, sources):
        if (lib / name).exists():
            return
        for source in sources:
            run(*cc, "-O2", "-Wno-empty-body", "-c", source, cwd=lib, env=env)
        run(llvm / "llvm-ar", "rcs", name, *(s.stem + ".o" for s in sources), cwd=lib)

    archive("liblua.a", sorted(s for s in lua.glob("*.c") if s.stem not in ("lua", "luac", "print")))
    flags = ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_PROJECT_town_INCLUDE={here}/portable.cmake",
             f"-DBATTLE_JIT_LIBRARY={lib}/liblua.a", f"-DBATTLE_JIT_INCLUDE={lua}"]
    if platform == "mac":
        sdk = sp.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
        flags += ["-DCMAKE_OSX_DEPLOYMENT_TARGET=14.0", f"-DSQLite3_INCLUDE_DIR={sdk}/usr/include",
                  f"-DSQLite3_LIBRARY={sdk}/usr/lib/libsqlite3.tbd"]
    else:
        archive("libsqlite3.a", [sqlite / "sqlite3.c"])
        flags += [f"-DCMAKE_TOOLCHAIN_FILE={here}/{platform}.cmake", f"-DSQLite3_INCLUDE_DIR={sqlite}",
                  f"-DSQLite3_LIBRARY={lib}/libsqlite3.a"]
    if platform == "linux":
        flags += ["-DSDL_WAYLAND=OFF", "-DSDL_X11=ON", "-DSDL_ALSA=ON"]
    run("cmake", "-S", repo, "-B", root / platform, *flags, env=env)
    programs = ["town", "town_tests"] if platform == "mac" else ["town"]
    run("cmake", "--build", root / platform, "--target", *programs, "-j", str(jobs), env=env)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("-j", type=int, default=7)
    cli.add_argument("--target", choices=targets)
    args = cli.parse_args()
    for target in ([args.target] if args.target else targets):
        build(target, args.j)
