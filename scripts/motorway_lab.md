# Motorway and meadow review

Open `docs/motorway-lab/index.html` in a browser or unzip `review.zip` and open
`motorway-lab/index.html`. The two directories in the archive go together.
Drag the divider, click either side's button for a full frame, or open the
original PNGs. The optional key records answers in tab order. Y means yes,
N means no, ? means unsure and - means skipped.

## Repeating the lab

Use the same build configuration and seed for both versions. Save the original
shots before making changes. The motorway cameras are fixed to the seed 42
S-bend near world coordinates (-3415, 4520). The diagram uses measured
cross-sections of that bend. If the route changes, check the cameras and
the sampling region together.

Run this once with `version=before`, then with `version=final` on the updated
build. Both builds need the three camera entries in `src/views.hpp`.

```bash
version=before
mkdir -p docs/motorway-lab docs/grass-review
for name in plan bend grade; do
    ./build/release/town --seed 42 --view motorway-"$name" --off cloud-shadows \
        --shot "docs/motorway-lab/$name-$version.png"
done
./build/release/town --seed 42 --tree-study grass --tree-stage "docs/grass-review/$version"
```

On the updated build, capture the same street with and without sun shadows.
Then run the road test and assemble the offline review.

```bash
./build/release/town --seed 42 --view grass-dense --off cloud-shadows \
    --shot docs/grass-review/street-final.png
./build/release/town --seed 42 --view grass-dense --off cloud-shadows,shadows \
    --shot docs/grass-review/street-final-lit.png
./build/release/town_tests --test-case='motorway*' > docs/motorway-lab/test.log
python3 scripts/motorway_lab.py docs/motorway-lab docs/grass-review docs/motorway-lab/test.log
```

The test samples eight wheel paths and both sides of the six stripes, including
the painted portions of dashed lines. It also drives a sedan in both directions
using the traffic controller. These runs check ordinary road following at the
speed chosen by the controller. They do not establish a safe speed for a player
entering the bend at full throttle.
