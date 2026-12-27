"""Build the fixed-camera forest and personal-distance report without image dependencies."""
import argparse
import csv
import json
from pathlib import Path
from statistics import mean, median
import zlib

from tree_gallery import NAMES

ANGLES = (15, 40, 75)
LOOKS = ("summer", "spring", "autumn", "winter", "young", "old")


def samples(file):
    # The stage writes 640-square RGB8 PNGs. Undo PNG row filters only as
    # far as the measurement strips, which fit inside the lowest camera view.
    data = file.read_bytes()
    if data[16:29] != bytes.fromhex("00000280000002800802000000"):
        raise ValueError(f"Expected 640 square RGB8 stage capture in {file}")
    offset = 8
    stream = bytearray()
    while offset < len(data):
        size = int.from_bytes(data[offset:offset+4], "big")
        if data[offset+4:offset+8] == b"IDAT":
            stream.extend(data[offset+8:offset+8+size])
        offset += size+12
    raw = zlib.decompress(stream)
    bands = [[], [], []]
    row = bytearray(1920)
    for y in range(371):
        start = y*1921
        mode = raw[start]
        previous, row = row, bytearray(raw[start+1:start+1921])
        for i, value in enumerate(row):
            a = row[i-3] if i >= 3 else 0
            b = previous[i]
            c = previous[i-3] if i >= 3 else 0
            if mode == 4:
                da, db, dc = abs(b-c), abs(a-c), abs(a+b-2*c)
                predictor = a if da <= min(db, dc) else b if db <= dc else c
            else:
                predictor = (0, a, b, (a+b)//2)[mode]
            row[i] = (value+predictor) % 256
        if y >= 270 and y % 2 == 0:
            for band, centre in zip(bands, (100, 320, 540)):
                band.extend(row[x*3:x*3+3] for x in range(centre-78, centre+79, 2))
    return [[round(mean(channel), 1) for channel in zip(*band)] for band in bands]


def timings(root, name):
    with (root/name/"trial.csv").open() as f:
        rows = list(csv.DictReader(f))
    result = {}
    for model in range(len(NAMES)):
        for distance in (3, 4, 7, 11):
            view = f"{model}-{distance}"
            group = [r for r in rows if r["view"] == view]
            if len(group) != 16 or not (root/name/(view+".png")).is_file():
                raise ValueError(f"Missing measurements for {name} {view}")
            result[view] = [int(group[0]["tree_draws"]), int(group[0]["opaque_triangles"]),
                            round(median(float(r["scene_ms"])+float(r["alpha_ms"]) for r in group), 3)]
    return result


def build(root):
    data = dict(names=NAMES, looks=LOOKS, angles=ANGLES, rgb={})
    for look in LOOKS:
        for folder in ("real", "new"):
            name = folder if look == "summer" else folder+"-"+look
            data["rgb"][name] = [samples(root/name/f"{a}.png") for a in ANGLES]
    data["rgb"]["old"] = [samples(root/"old"/f"{a}.png") for a in ANGLES]
    for name in ("standard", "detail"):
        data[name] = timings(root, name)
    for model in range(len(NAMES)):
        shot = f"{model}-11.png"
        if (root/"standard"/shot).read_bytes() != (root/"detail"/shot).read_bytes():
            raise ValueError(f"Close-up detail did not return to baseline at {shot}")
    page = Path(__file__).with_suffix(".html").read_text()
    (root/"index.html").write_text(page.replace("/*DATA*/", json.dumps(data)), encoding="utf-8", newline="\r\n")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("root", type=Path)
    build(cli.parse_args().root)
