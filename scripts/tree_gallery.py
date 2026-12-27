"""Build the offline report or decode a ballot. See --help."""
import argparse
import csv
import json
from statistics import median
from pathlib import Path
import zlib

NAMES = ["Broadleaf A", "Broadleaf B", "Broadleaf C", "Live oak A", "Live oak B",
         "Palm A", "Palm B", "Palm C", "Pine A", "Pine B", "Pine C", "Grand hardwood", "Grand pine"]
LEVELS = ["Near", "Middle", "Far"]
ISSUES = ["", "Silhouette", "Density", "Colour", "Trunk connection", "Flat edges", "Shadow", "Cost", "View change", "Lighting"]
ANGLES = ["Front", "Side", "Above"] + [f"{v}°" for v in (5,10,11.25,12.5,17,21,24,28,34,39,45)]
SYMBOLS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_+"
CHOICES = ["Reference", "Candidate", "Tie", "Neither"]


def read(directory):
    with (directory / "metrics.csv").open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    counter = "invocations" if "invocations" in rows[0] else "samples"
    photos, timings = {}, {}
    for row in rows:
        model, lod, angle = (int(row[k]) for k in ("model", "lod", "angle"))
        if model >= 0:
            stem = f"{model}-{lod}-{angle}"
            path = directory / (stem + ".png")
            with path.open("rb") as photo:
                if photo.read(8) != b"\x89PNG\r\n\x1a\n":
                    raise ValueError(path)
            photos[stem] = [str(Path(directory.name) / path.name), int(row["triangles"]), int(row[counter])]
        else:
            timings[f"{lod}/{angle**2}"] = {k: float(v) for k, v in row.items()}
    return dict(photos=photos, times=timings, counter=counter, device=(directory/"device.txt").read_text().splitlines())


def orbit(directory):
    with (directory / "orbit.csv").open(newline="") as stream:
        samples = list(csv.DictReader(stream))
    levels = []
    for lod in (1, 2):
        subset = [r for r in samples if int(r["lod"]) == lod]
        if len(subset) != 270 or len({(r["lap"], r["step"]) for r in subset}) != 270:
            raise ValueError(f"Incomplete orbit in {directory}")
        def times(rows):
            return sorted(float(r["scene_ms"])+float(r["alpha_ms"]) for r in rows)
        values = times(subset)
        laps = [median(times(r for r in subset if int(r["lap"]) == lap)) for lap in range(3)]
        levels.append(dict(median=median(values), p90=values[int(.9*(len(values)-1))], laps=laps))
    return dict(levels=levels, startup=int((directory/"startup-ms.txt").read_text()))


def build(root, previous=None):
    ref, new = read(root/"original"), read(root/"candidate")
    if ref["device"] != new["device"] or ref["counter"] != new["counter"]:
        raise ValueError("Use matching hardware, counters and resolution")
    controls = "11-0-0" not in ref["photos"]
    turns = all((root/folder/"orbit.csv").is_file() for folder in ("original","candidate"))
    orbit_data = [orbit(root/folder) for folder in ("original","candidate")] if turns else []
    angles = ANGLES if turns else ANGLES[:3]
    pairs = []
    digest = 0
    for model in range(len(NAMES)):
        for lod in range(3):
            views = []
            for angle in range(len(angles)):
                stem = f"{model}-{lod}-{angle}"
                # Dedicated thirty-metre forms have their own height-matched controls.
                other = ref["photos"][stem] if model < 11 or not controls else new["photos"]["1"+stem]
                pair = [other, new["photos"][stem]]
                for photo in pair:
                    digest = zlib.crc32((root/photo[0]).read_bytes(), digest)
                views.append(pair)
            pairs.append(views)
    for distance in (95, 240, 850, 851):
        if not (root/"candidate"/f"range-{distance}.png").exists():
            raise ValueError(f"Missing grove at {distance}")
    version = ("T2" if turns else "T1") + f".{digest:08x}"
    history = None
    if previous:
        _, history = parse(previous)
    data = dict(history=history, names=NAMES, levels=LEVELS, issues=ISSUES if turns else ISSUES[:8], angles=angles, version=version, pairs=pairs,
                orbit=orbit_data, symbols=SYMBOLS,
                controls=controls, town=all((root/name).exists() for name in
                    ["street.png", "street.txt", "flyover.txt"] + ([] if turns else ["junction-before.png", "junction-after.png"])),
                timing=[ref["times"], new["times"]], device=new["device"], counter=new["counter"])
    template = Path(__file__).with_suffix(".html").read_text()
    if turns:
        start, _, end = template.split("<!--JUNCTION-->")
        template = start + end
    report = template.replace("/*DATA*/null", json.dumps(data, separators=(",", ":")).replace("<", "\\u003c"))
    (root/"index.html").write_bytes(report.replace("\n", "\r\n").encode())
    print(version, len(pairs), "pairs", (root/"index.html").resolve())


def parse(key):
    prefix, album, votes, issues = key.split(".")
    if prefix not in ("T1","T2") or len(votes) != len(NAMES)*3 or len(issues) != len(votes):
        raise ValueError("Invalid tree ballot")
    answers=[]
    for i, (v, issue) in enumerate(zip(votes, issues)):
        if v == "-":
            answers.append(None)
            continue
        angle, pick = divmod(SYMBOLS[:12 if prefix=="T1" else 4*len(ANGLES)].index(v), 4)
        answers.append([ANGLES[angle], CHOICES[pick], ISSUES[int(issue)]])
    return album, answers


def decode(key):
    album, answers = parse(key)
    print("Album", album)
    for i, answer in enumerate(answers):
        if answer:
            print(NAMES[i//3], LEVELS[i%3], *answer, sep="\t")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--root", type=Path, default=Path("docs/tree-lab"))
    cli.add_argument("--decode", help="Read a T1 or T2 key instead of building the report")
    cli.add_argument("--previous", help="Include previous choices after reveal in this local report")
    args = cli.parse_args()
    if args.decode:
        decode(args.decode)
    else:
        build(args.root,args.previous)
