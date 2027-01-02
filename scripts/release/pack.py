"""Package the game at an existing local tag. This never updates GitHub."""
import argparse
from pathlib import Path
import plistlib
import re
import shutil
import subprocess as sp
import tempfile
import zipfile

from build import build, deps, digest, fetch, here, llvm, repo, root, run, targets


def tag_commit(tag):
    if not re.fullmatch(r"stage-[1-9][0-9]*", tag):
        raise SystemExit("Expected stage-N")

    def git(*args):
        return sp.check_output(["git", "-C", repo, *args], text=True).strip()

    commit = git("rev-parse", "--verify", "refs/tags/" + tag + "^{commit}")
    if git("rev-parse", "HEAD") != commit or git("status", "--porcelain", "--untracked-files=no"):
        raise SystemExit("Check out the tag with no pending tracked changes first.")
    return commit


def package(tag, jobs):
    commit = tag_commit(tag)
    releases = repo / ".tmp/releases"
    releases.mkdir(parents=True, exist_ok=True)
    public = releases / tag
    if public.exists():
        raise SystemExit(f"Move the previous output aside before rebuilding {public}")
    for platform in targets:
        build(platform, jobs)
    if tag_commit(tag) != commit:
        raise SystemExit("The tag changed during the build.")
    with tempfile.TemporaryDirectory(dir=releases) as temp:
        stage = Path(temp)
        assets = stage / "assets"
        assets.mkdir()
        licenses = stage / "Licenses"
        run("cmake", f"-DOUTPUT={licenses}", f"-DDEPS={deps}", "-P", here / "notices.cmake", cwd=repo)
        if not (licenses / "stb").exists():
            notice = fetch("https://raw.githubusercontent.com/nothings/stb/master/LICENSE",
                           deps / "stb.txt", "eb36e45c704dd0b59730115523e089b051852625b4db0a6fe76c991900af20e7")
            (licenses / "stb").mkdir()
            shutil.copyfile(notice, licenses / "stb/LICENSE.txt")
        for platform in targets:
            ship(platform, stage, assets, tag, commit)
        checksums = "".join(f"{digest(z)}  {z.name}\n" for z in sorted(assets.glob("*.zip")))
        (assets / "SHA256SUMS.txt").write_bytes(checksums.encode("ascii"))
        run("shasum", "-a", "256", "-c", "SHA256SUMS.txt", cwd=assets)
        assets.rename(public)
    print(public)


platforms = {"mac": "macOS-arm64", "win": "Windows-x64", "linux": "Linux-x64"}
instructions = {
    'mac': """Apple silicon Mac
Extract the complete ZIP and open Claudinator.app. The Vulkan loader, driver
and shaders are inside the app. This build is ad hoc signed. It has no
Developer ID signature or Apple notarization. macOS may block it on download.""",
    'win': """Windows x64
Extract the complete ZIP, then double-click town.exe. Keep vulkan-1.dll and
the shaders folder beside it. Use a current Vulkan graphics driver.
Cross-compiled on macOS for Windows x64.""",
    'linux': """Linux x86-64
Extract the ZIP, open a terminal in this folder and run ./town. If your
archive utility drops execute permissions, run chmod +x town first.
Keep the shaders folder beside the game. Use X11 or XWayland and install
the Vulkan loader (libvulkan.so.1) and your GPU's Vulkan driver.
This build targets Debian 13 x86-64.
It requires glibc 2.38 or newer and libstdc++ with GLIBCXX_3.4.32."""
}


def stage_mac(dest, source, tag, commit):
    app = dest / "Claudinator.app"
    run("ditto", "--noextattr", "--norsrc", source / "town.app", app)
    info = app / "Contents/Info.plist"
    fields = plistlib.loads(info.read_bytes())
    number = tag.split("-")[1]
    fields.update(CFBundleShortVersionString=number + ".0.0", CFBundleVersion=number,
                  CFBundleLongVersionString=f"{tag} ({commit[:8]})")
    info.write_bytes(plistlib.dumps(fields))
    for binary in [*sorted((app / "Contents/Frameworks").glob("*.dylib")), app]:
        run("codesign", "--force", "--sign", "-", "--timestamp=none", binary)
    run("codesign", "--verify", "--deep", "--strict", app)
    return app / "Contents/Resources/shaders"


def stage_desktop(dest, source, windows):
    shaders = dest / "shaders"
    shutil.copytree(source / "shaders", shaders)
    for binary in (["town.exe", "vulkan-1.dll"] if windows else ["town"]):
        shutil.copy2(source / binary, dest / binary)
        run(llvm / "llvm-strip", "--strip-debug", dest / binary)
    if windows:
        shutil.copy2(deps / "mingw/LICENSE.TXT", dest / "Licenses/LLVM.txt")
    return shaders


def ship(target, stage, public, tag, commit):
    dest = stage / target / "Claudinator"
    dest.mkdir(parents=True)
    artifact = public / f"Claudinator-{tag}-{platforms[target]}.zip"
    shutil.copytree(stage / "Licenses", dest / "Licenses")
    if target == "mac":
        shaders = stage_mac(dest, root / target, tag, commit)
    else:
        shaders = stage_desktop(dest, root / target, target == "win")
    run("diff", "-qr", repo / "shaders", shaders)
    readme = f"""Peace-keeping at speed 3
Claudinator  |  {tag}  |  {commit[:8]}
https://github.com/axelhj/Claudinator

{instructions[target]}

First steps
Click to capture the mouse. Press Esc to release it and open the menu.
Switch between free flight and your character with Tab. Move with WASD.
Use F to board or leave a vehicle. F3 returns it to a safe spot on the road.
Open the map with M. Use B to find a battle, Shift+A to find an airbase
or I to browse island groups. Close the map with M.
Outside the map, change seasons with O, weather with P and day or night with I.

Source
https://github.com/axelhj/Claudinator/tree/{tag}
Includes Lua 5.1 and SQLite. Third-party notices are in Licenses.
"""
    (dest / "README.txt").write_text(readme, encoding="utf-8", newline="\r\n")
    if target == "mac":
        run("ditto", "-c", "-k", "--norsrc", "--noextattr", "--keepParent", dest, artifact)
    else:
        run("zip", "-q", "-X", "-r", artifact, dest.name, cwd=dest.parent)
    run("unzip", "-tq", artifact)
    with zipfile.ZipFile(artifact) as z:
        for path in (repo / "shaders").rglob("*"):
            if path.is_file():
                entry = shaders.relative_to(dest.parent) / path.relative_to(repo / "shaders")
                if z.read(str(entry)) != path.read_bytes():
                    raise ValueError(f"Shader mismatch in {artifact.name} at {entry}")
        if target == "linux" and not (z.getinfo("Claudinator/town").external_attr >> 16 & 0o111):
            raise ValueError("Linux executable permissions lost")
    print(artifact.name, artifact.stat().st_size)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("tag")
    cli.add_argument("-j", type=int, default=7)
    args = cli.parse_args()
    package(args.tag, args.j)
