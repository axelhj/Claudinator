"""Build the third local tree ballot and decode its result key."""
import argparse
import csv
import json
from pathlib import Path
from statistics import median
import zlib

from tree_gallery import NAMES, LEVELS, ISSUES, SYMBOLS, ANGLES, read

VARIANTS = ["young", "old", "spring", "autumn", "winter"]
SHOTS = [
    ("Shadow handover", [160, 270, 296, 320, 360]),
    ("Long range", [600, 1000, 1600]),
    ("Final fade", [2400, 3300, 3900]),
    ("Hillside", ["ridge"]),
    ("Countryside flight", ["flight"]),
    ("Distant forest", ["alt"]),
]
CHOICES = ["Current", "New", "Both", "Neither"]
REASONS = ISSUES + ["Looks too young", "Looks too old", "Too dark", "Too bright", "Pop-in", "Too sparse"]
SIZE = len(NAMES)*len(VARIANTS) + len(SHOTS)


def decode(key):
    tag, album, votes, notes = key.strip().split(".")
    if tag != "T3" or len(votes) != SIZE or len(notes) != SIZE:
        raise ValueError("Invalid tree ballot")
    print("Album", album)
    for i, (vote, note) in enumerate(zip(votes, notes)):
        if vote == "-":
            continue
        pose, pick = divmod(SYMBOLS.index(vote), 4)
        section, item = divmod(i, len(NAMES))
        if section < len(VARIANTS):
            lod, angle = divmod(pose, 3)
            label = f"{NAMES[item]} / {VARIANTS[section]} / {LEVELS[lod]} / {ANGLES[angle]}"
        else:
            title, views = SHOTS[item]
            label = f"{title} / {views[pose]}"
        print(label, CHOICES[pick], REASONS[SYMBOLS.index(note)], sep="\t")


def timings(path):
    with path.open(newline="") as stream:
        samples = list(csv.DictReader(stream))
    data = {}
    for d in (600, 1000, 1600, 2400, 3300):
        delta = []
        for lap in range(4):
            times = []
            for roots in (0, 1):
                frames = [r for r in samples if (int(r["metres"]), int(r["lap"]), int(r["roots"])) == (d, lap, roots)]
                if len(frames) != 16 or len({r["frame"] for r in frames}) != 16:
                    raise ValueError(f"Incomplete timing sample in {path}")
                times.append(median(float(r["alpha_ms"]) for r in frames))
            delta.append(times[1]-times[0])
        data[d] = [median(delta), *delta]
    return data


def build(root):
    checksum = 0

    def include(path):
        nonlocal checksum
        raw = (root/path).read_bytes()
        if not raw.startswith(b"\x89PNG\r\n\x1a\n"):
            raise ValueError(path)
        checksum = zlib.crc32(raw, checksum)

    runs = {name: read(root/name) for name in ["summer", *VARIANTS]}
    ref = runs["summer"]
    for name, run in runs.items():
        if run["counter"] != ref["counter"] or run["device"] != ref["device"]:
            raise ValueError(f"Different capture settings for {name}")
        for m in range(len(NAMES)):
            for lod in range(3):
                for a in range(3):
                    include(run["photos"][f"{m}-{lod}-{a}"][0])
    scenes = []
    for label, shots in SHOTS:
        views = []
        for shot in shots:
            if isinstance(shot, int):
                frames = [f"before/{shot}-on.png", f"after/{shot}-on.png", f"after/{shot}-off.png"]
            elif shot == "alt":
                frames = ["alt-off.png", "alt-on.png"]
            else:
                frames = [f"{shot}-before.png", f"{shot}-after.png"]
            for frame in frames:
                include(frame)
            views.append(frames)
        scenes.append([label, shots, views])
    include("street.png")
    logs = {}
    for name in ["street", "flight-before", "flight-after"]:
        logs[name] = next(line for line in (root/f"{name}.txt").read_text().splitlines() if "frames  avg" in line)
    version = f"T3.{checksum:08x}"
    data = dict(version=version, names=NAMES, levels=LEVELS, angles=ANGLES[:3], reasons=REASONS, symbols=SYMBOLS,
                variants=VARIANTS, scenes=scenes, photos={k: v["photos"] for k, v in runs.items()},
                counter=ref["counter"], device=ref["device"], logs=logs,
                timing=[timings(root/d/"shadow.csv") for d in ("before", "after")])
    page = Path(__file__).with_suffix(".html").read_text()
    page = page.replace("/*DATA*/null", json.dumps(data, separators=(",", ":")).replace("<", "\\u003c"))
    (root/"index.html").write_bytes(page.replace("\n", "\r\n").encode())
    print(version, SIZE, "pairs", (root/"index.html").resolve())


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--root", type=Path, default=Path("docs/tree-lab-03"))
    cli.add_argument("--decode")
    args = cli.parse_args()
    if args.decode:
        decode(args.decode)
    else:
        build(args.root)
