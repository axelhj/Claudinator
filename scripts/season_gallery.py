"""Capture the same C++ world in several seasons and make an offline comparison page."""
import argparse
from base64 import b64encode
import json
from pathlib import Path
import subprocess


def view(name, camera, label, season="summer", weather="clear", time=60):
    return dict(name=name, label=label, args=[
        "--view", camera, "--tree-season", season, "--weather", weather, "--time", str(time)
    ])


def stage(name, label):
    return dict(name=name, label=label, args=["--view", "riders"])


scenes = [
    dict(label="The cottage", title="Under the pines", frames=[
        view("winter", "lake-cottage", "Snowfall", "winter", "snow"),
        view("summer", "lake-cottage", "Summer"),
        view("falls", "lake-cottage", "Autumn", "autumn"),
        view("spring", "lake-cottage", "April rain", "spring", "rain"),
        view("night", "lake-cottage", "Winter night", "winter", "clear", 825),
    ], caption="Look for the flower boxes, the timber porch and the lit windows after dusk."),
    dict(label="Lakeshore", title="A path to the lake", frames=[
        view("lake", "lake-cottage-high", "Autumn", "autumn"),
        view("snow", "lake-cottage-high", "Snowfall", "winter", "snow"),
    ], caption="The same clearing from above. Each cottage faces the water across its own strip of open ground."),
    dict(label="Downtown", title="One intersection, three surfaces", frames=[
        view("street", "crossing", "Packed snow", "winter"),
        view("clear", "crossing", "Dry"),
        view("rain", "crossing", "Summer rain", "summer", "rain"),
    ], caption="Compare tire paths, asphalt sheen, the rooflines and the palm fronds."),
    dict(label="Drive", title="A block through downtown", frames=[
        dict(name="drive-snow", label="Snowfall",
             args=["--street-benchmark", "--tree-season", "winter", "--weather", "snow"]),
        dict(name="drive-dry", label="Dry", args=["--street-benchmark", "--weather", "clear"]),
        dict(name="drive-rain", label="Rain", args=["--street-benchmark", "--weather", "rain"]),
    ], caption="The end of the same 180 m benchmark with live traffic and pedestrians. Vehicles may move between frames."),
    dict(label="High country", title="From the lane to the peaks", frames=[
        view("lane", "country-lane", "Mountain road", "winter"),
        view("hill", "mountain-face", "Snow squall", "winter", "snow"),
        view("forest", "forest", "Coastal flight", "winter", "snow"),
    ], caption="Steep rock sheds snow. On the coast it extends down to the shore. Water stays open for boats.",
         independent=True),
    dict(label="Traffic", title="Two wheels and a V8", frames=[
        stage("riders", "Street lineup"), stage("cafe", "Café racer"), stage("cruiser", "Cruiser"),
        stage("handlebars", "Rider’s seat"), stage("rider-range", "125 m zoom"),
    ], caption="Staged in the engine with the traffic models. The red Saetta shares the road with both bikes.",
         independent=True),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, help="Capture with this game executable. Otherwise reuse the PNGs.")
    parser.add_argument("--images", type=Path, default=Path("docs/season-captures"))
    parser.add_argument("--out", type=Path, default=Path("docs/season-gallery.html"))
    args = parser.parse_args()
    args.images.mkdir(parents=True, exist_ok=True)
    if args.game:
        subprocess.run([args.game, "--seed", "42", "--garage-stage", args.images, "--view", "riders"], check=True)
    for scene in scenes:
        for frame in scene["frames"]:
            path = args.images / (frame["name"] + ".png")
            if args.game and len(frame["args"]) > 2:
                subprocess.run([args.game, "--seed", "42", *frame["args"], "--shot", path], check=True)
            data = path.read_bytes()
            if not data.startswith(b"\x89PNG\r\n\x1a\n"):
                raise ValueError(f"Expected a game PNG in {path}")
            frame["src"] = "data:image/png;base64," + b64encode(data).decode("ascii")
    template = Path(__file__).with_suffix(".html").read_text(encoding="utf-8")
    page = template.replace("/*SCENES*/[]", json.dumps(scenes, ensure_ascii=False))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(page.replace("\n", "\r\n").encode("utf-8"))
    print(f"Wrote {args.out}")


if __name__ == "__main__":
    main()
