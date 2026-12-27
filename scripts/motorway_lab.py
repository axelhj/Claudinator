"""Build the offline motorway and grass comparison. Run with --help for inputs."""
import argparse
import csv
import json
from pathlib import Path
import re
from zipfile import ZipFile, ZIP_DEFLATED

STYLES = ["medium", "tall", "park", "dry", "pitch"]
ROADS = ["plan", "bend", "grade"]
VIEWS = ROADS + ["shade"] + STYLES


def triangles(folder):
    with (folder / "trial.csv").open() as source:
        return {r["view"]: int(r["opaque_triangles"]) for r in csv.DictReader(source)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Motorway shots named plan, bend and grade with -before and -final suffixes")
    parser.add_argument("grass", type=Path, help="Grass study folders before and final plus street-final and street-final-lit shots")
    parser.add_argument("log", type=Path, help="Passing output from town_tests --test-case='motorway*'")
    parser.add_argument("--key", help="Decode optional M1 review key")
    args = parser.parse_args()
    if args.key:
        votes = {"Y": "resolved", "N": "still visible", "?": "unsure", "-": "skipped"}
        if not re.fullmatch(r"M1\.[YN?-]{9}", args.key):
            parser.error("Expected M1. and nine choices")
        for view, code in zip(VIEWS, args.key[3:]):
            print(view, votes[code])
        return
    log = args.log.read_text()
    summary = re.search(r"minimum local radius (.*) m, max wheel grade (.*), tyre samples (.*), "
                        r"contact error (.*) m, paint samples (.*), lift error (.*) m", log)
    ticks = re.findall(r"drive from .* finished after (\d+) ticks", log)
    if not summary or len(ticks) != 2 or "Status: SUCCESS" not in log:
        parser.error("The test log needs both completed drives and a passing geometry check")
    sections = re.findall(r"section ([-.0-9]+),([-.0-9]+) side ([-.0-9]+),([-.0-9]+) height ([-.0-9]+)", log)
    if len(sections) < 2:
        parser.error("No motorway sections in this log")
    data = {"metrics": list(map(float, summary.groups())), "ticks": list(map(int, ticks)),
            "sections": [list(map(float, row)) for row in sections],
            "before": triangles(args.grass / "before"), "after": triangles(args.grass / "final")}
    page = Path(__file__).with_suffix(".html").read_text().replace("/*RESULTS*/", json.dumps(data))
    files = [args.folder / f"{view}-{version}.png" for version in ("before", "final") for view in ROADS]
    files += [args.grass / f"street-final{suffix}.png" for suffix in ("", "-lit")]
    for version in ("before", "final"):
        staged = args.grass / version
        files += [staged / (style + ".png") for style in STYLES]
        if version == "final":
            files += [staged / (style + "-drive.png") for style in STYLES]
    for path in files:
        if not path.is_file():
            parser.error(f"Missing capture {path}")
    page = page.replace("../grass-review/", "../" + args.grass.name + "/")
    output = args.folder / "index.html"
    output.write_bytes(page.replace("\n", "\r\n").encode())
    with ZipFile(args.folder / "review.zip", "w", ZIP_DEFLATED) as archive:
        for path in files + [output]:
            archive.write(path, path.relative_to(args.folder.parent))


if __name__ == "__main__":
    main()
