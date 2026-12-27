"""Build the offline hillside ballot from --hill-stage DIRECTORY captures."""
import argparse
import csv
import json
import math
from pathlib import Path
from statistics import median
import struct
from zipfile import ZIP_DEFLATED, ZipFile
from zlib import crc32

VIEWS = ["At the rock face · 6 m", "Looking up the ridge · 38 m",
         "Across the valley · 110 m", "Below the summit · 291 m"]
# Name, grid spacing, renderer material index
LOOKS = {
    "original": ("Original scree", 8, 1),
    "stone": ("Weathered stone", 8, 0),
    "beds": ("Warm mineral beds", 8, 2),
    "relief": ("Stronger relief", 8, 3),
    "granite": ("Angular granite", 8, 5),
    "four": ("Weathered stone", 4, 0),
    "facets": ("Faceted normals", 4, 4),
    "two": ("Weathered stone", 2, 0),
    "combined": ("Angular granite", 2, 5),
}
TESTS = [
    ("Surface texture", "original", "stone", [2, 1, 3, 4]),
    ("Rock structure", "stone", "granite", [1, 3, 2, 4]),
    ("Mineral layers", "stone", "beds", [3, 1, 2]),
    ("Depth of the surface", "stone", "relief", [2, 1, 3]),
    ("Ridge shape", "stone", "four", [2, 3]),
    ("Finest mesh", "four", "two", [1, 2]),
    ("Light on the slopes", "four", "facets", [3, 2]),
    ("Fine mesh with angular rock", "granite", "combined", [1, 2]),
]


def collect(root):
    device, size, seed = (root / "device.txt").read_text().splitlines()
    expected = tuple(int(i) for i in size.split("x"))
    with (root / "frames.csv").open(newline="") as src:
        rows = list(csv.DictReader(src))
    # The first ballot used slot zero for weathered stone. Later stages
    # keep zero for the live material and six for the original reference.
    looks = dict(LOOKS)
    if any(r["variant"] == "tuned" for r in rows):
        looks = {tag: (label, grid, material or 6) for tag, (label, grid, material) in looks.items()}
        looks["tuned"] = ("Tuned hillside", 4, 0)
    views = list(VIEWS)
    stats, files, digest = {}, [], 0
    if (root / "ranges.csv").exists():
        names = [name.split(" · ")[0] for name in VIEWS] + ["High approach"]
        with (root / "ranges.csv").open(newline="") as src:
            ranges = list(csv.DictReader(src))
        if [int(r["view"]) for r in ranges] != list(range(1, len(names)+1)):
            raise ValueError("Incomplete hillside ranges")
        views = [f"{name} · {float(r['first_ground_m']):.0f} m to terrain" for name, r in zip(names, ranges)]
        files.append("ranges.csv")
    for view in range(1, len(views) + 1):
        eyes = set()
        for tag, (label, grid, material) in looks.items():
            name = f"{view}-{tag}"
            group = [r for r in rows if r["view"] == str(view) and r["variant"] == tag]
            times = [float(r["scene_ms"]) for r in group]
            counts = {int(r["triangles"]) for r in group}
            if (sorted(int(r["frame"]) for r in group) != list(range(12))
                    or any(not math.isfinite(t) or t <= 0 for t in times)
                    or len(counts) != 1 or min(counts) <= 0
                    or any((int(r["grid_m"]), int(r["material"])) != (grid, material) for r in group)):
                raise ValueError(f"Invalid frame samples for {name}")
            eyes.update((r["eye_x"], r["eye_y"], r["eye_z"]) for r in group)
            data = (root / (name + ".png")).read_bytes()
            if data[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", data[16:24]) != expected:
                raise ValueError(f"Bad capture for {name}")
            files.append(name + ".png")
            stats[name] = dict(label=f"{label} · {grid} m grid", ms=round(median(times), 2),
                               triangles=min(counts), check=crc32(data))
            digest = crc32(data, digest)
        if len(eyes) != 1:
            raise ValueError(f"Camera moved in view {view}")
    pairs = []
    # Preserve the original H1 ballot when rebuilding its archive.
    # A follow-up isolates only the material on the preferred smooth grid.
    tests = TESTS
    if "tuned" in looks:
        tests = [("Weathering and relief", "four", "tuned", range(1, len(views)+1))]
    for topic, left, right, cameras in tests:
        for v in cameras:
            a, b = f"{v}-{left}", f"{v}-{right}"
            if stats[a]["check"] == stats[b]["check"]:
                raise ValueError(f"Identical images for {a} and {b}")
            if crc32(f"{a}/{b}".encode()) & 1:
                a, b = b, a
            pairs.append(dict(topic=topic, view=v, a=a, b=b))
    digest = crc32(json.dumps(pairs).encode(), digest)
    return dict(id=f"H1.{digest:08x}", pairs=pairs, stats=stats, views=views,
                device=device, size=size, seed=seed), files


def decode(study, key):
    prefix, _, votes = key.strip().rpartition(".")
    if prefix != study["id"] or len(votes) != len(study["pairs"]) or set(votes) - set("ABTN-"):
        raise ValueError("Check the study ID and ballot length")
    for n, (pair, vote) in enumerate(zip(study["pairs"], votes), 1):
        a, b = pair["a"], pair["b"]
        result = {"A": a, "B": b, "T": "tie", "N": "neither", "-": "skipped"}[vote]
        print(f"{n:2}  {a:12}  {b:12}  {result}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--decode")
    parser.add_argument("--zip", action="store_true")
    args = parser.parse_args()
    root = args.directory
    if args.decode:
        return decode(json.loads((root / "study.json").read_text()), args.decode)
    study, files = collect(root)
    template = Path(__file__).with_suffix(".html").read_text()
    payload = json.dumps(study).replace("<", r"\u003c")
    (root / "study.json").write_text(payload)
    html = template.replace("/*STUDY*/", payload)
    (root / "index.html").write_bytes(html.replace("\n", "\r\n").encode())
    if args.zip:
        with ZipFile(root / "hillsides.zip", "w", ZIP_DEFLATED, compresslevel=2) as archive:
            for file in files + ["index.html", "frames.csv", "device.txt", "study.json"]:
                archive.write(root / file, file)
    print(study["id"], len(study["pairs"]), "pairs")


if __name__ == "__main__":
    main()
