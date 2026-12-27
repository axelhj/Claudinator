"""Build the offline report or decode a ballot. See --help."""
import argparse
import csv
import json
from pathlib import Path
import zlib

NAMES = ["Broadleaf A", "Broadleaf B", "Broadleaf C", "Live oak A", "Live oak B",
         "Palm A", "Palm B", "Palm C", "Pine A", "Pine B", "Pine C", "Grand hardwood", "Grand pine"]
LEVELS = ["Near", "Middle", "Far"]
ISSUES = ["", "Silhouette", "Density", "Colour", "Trunk connection", "Flat edges", "Shadow", "Cost"]
ANGLES = ["Front", "Side", "Above"]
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


def build(root):
    ref, new = read(root/"original"), read(root/"candidate")
    if ref["device"] != new["device"] or ref["counter"] != new["counter"]:
        raise ValueError("Use matching hardware, counters and resolution")
    controls = "11-0-0" not in ref["photos"]
    pairs = []
    digest = 0
    for model in range(len(NAMES)):
        for lod in range(3):
            views = []
            for angle in range(3):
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
    version = f"T1.{digest:08x}"
    data = dict(names=NAMES, levels=LEVELS, issues=ISSUES, angles=ANGLES, version=version, pairs=pairs,
                controls=controls, town=all((root/name).exists() for name in
                    ["street.png", "street.txt", "flyover.txt", "junction-before.png", "junction-after.png"]),
                timing=[ref["times"], new["times"]], device=new["device"], counter=new["counter"])
    template = Path(__file__).with_suffix(".html").read_text()
    report = template.replace("/*DATA*/null", json.dumps(data, separators=(",", ":")).replace("<", "\\u003c"))
    (root/"index.html").write_bytes(report.replace("\n", "\r\n").encode())
    print(version, len(pairs), "pairs", (root/"index.html").resolve())


def decode(key):
    prefix, album, votes, issues = key.split(".")
    if prefix != "T1" or len(votes) != len(NAMES)*3 or len(issues) != len(votes):
        raise ValueError("Invalid tree ballot")
    print("Album", album)
    for i, (v, issue) in enumerate(zip(votes, issues)):
        if v == "-":
            continue
        angle, pick = divmod("ABCDEFGHIJKL".index(v), 4)
        print(NAMES[i//3], LEVELS[i%3], ANGLES[angle], CHOICES[pick], ISSUES[int(issue)], sep="\t")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--root", type=Path, default=Path("docs/tree-lab"))
    cli.add_argument("--decode", help="Read a T1 key instead of building the report")
    args = cli.parse_args()
    if args.decode:
        decode(args.decode)
    else:
        build(args.root)
