# Tree trials

Build the release game. Run the same command with two builds, saving the first run in `original` and the second in `candidate`. Each stage run replaces the captures in its output directory. Choose a fresh directory per ballot to preserve previous results.

```bash
./build/release/town.app/Contents/MacOS/town --tree-stage docs/trial-02/original
./build/release/town.app/Contents/MacOS/town --tree-stage docs/trial-02/candidate
python3 scripts/tree_gallery.py --root docs/trial-02
```

Open `docs/trial-02/index.html` in a browser. The report works offline and needs its sibling capture directories. The default root is `docs/tree-lab`. Every image is a game capture. The first ballot compares the eleven original trees from e0bc6fc9 to the new generator. For the two new grand trees, it compares controls grown to 30 m from ordinary models with dedicated 30 m meshes under identical rendering. When both builds include grand trees, their actual captures are paired.

Round two uses the capture layout from aa83f39a. Both directories need complete matching runs for the camera slider and timing table. The first three frames are the standard views, followed by eleven more low-angle views on a 45° arc. The moving benchmark records three laps per detail level, 90 samples each. The timing table adds scene and alpha times per frame before computing percentiles. Use the same hardware and avoid running the game during another capture.

The generator issues T2 ballots for these paired orbits. The decoder also accepts T1 ballots. Pass an earlier key via `--previous "$KEY"` to show the last vote and optional reason after reveal. This embeds the choices in that local HTML file.

The result key stores one choice per tree and detail level, the active angle at voting and an optional reason. Decode it with `python3 scripts/tree_gallery.py --decode "$KEY"`. Match the printed album ID to the footer of the saved gallery. The image checksum identifies a set of pictures independently of timing noise. Nothing uploads votes or changes game settings.

Keep the camera, stage dimensions, device and grove layout fixed. Run with the machine idle. Compare multiple runs before drawing conclusions about small timing changes. Use the live street benchmark and flyover to check whole-game performance. The gallery documents which draws each counter includes.

## Age, seasons and ground shading

The game accepts `--tree-age young|mature|old` and `--tree-season spring|summer|autumn|winter`. Defaults are mature and summer. The selection applies to the whole renderer at launch, including the baked views. Tree placement and collisions retain the original layout. Seasons affect tree foliage and distant canopy, with no calendar or weather changes.

Use a new report directory for each round. The reference build for the shadow study is 58437a9c. Set `OLD` and `NEW` to the respective executables with their matching shaders. The following commands capture a complete T3 album on macOS.

```bash
D=docs/trial-03
mkdir -p "$D"
for age in young old; do
  "$NEW" --tree-stage "$D/$age" --tree-study portraits --tree-age "$age"
done
for season in summer spring autumn winter; do
  "$NEW" --tree-stage "$D/$season" --tree-study portraits --tree-season "$season"
done
for version in before after; do
  game="$OLD"
  if [[ "$version" = after ]]; then game="$NEW"; fi
  "$game" --tree-stage "$D/$version" --tree-study shadows
  "$game" --seed 42 --view ridge-country --off cloud-shadows --shot "$D/ridge-$version.png"
  "$game" --seed 42 --view country-lane --flyover --shot "$D/flight-$version.png" > "$D/flight-$version.txt"
done
"$NEW" --seed 42 --short-draw-distance --view forest-flight --off cloud-shadows,forest-shade --shot "$D/alt-off.png"
"$NEW" --seed 42 --short-draw-distance --view forest-flight --off cloud-shadows --shot "$D/alt-on.png"
"$NEW" --seed 42 --street-benchmark --shot "$D/street.png" > "$D/street.txt"
python3 -B scripts/tree_seasons.py --root "$D"
```

Open `index.html`. Use Ground shadows and Play approach for the staged 3.9 km to 160 m sequence. The lens changes to keep the grove in frame. The timing runs use a fixed lens and a separate 1,024-tree grove. The last comparison isolates the terrain shading with shorter draw distance. Decode a T3 key with `python3 -B scripts/tree_seasons.py --decode "$KEY"`. Earlier rounds keep their original decoder.

## Fixed-lens distance study

Run `"$NEW" --tree-stage docs/tree-lab-04/distance --tree-study distance` to see the normal detail transitions on a grid of 1,024 trees. The camera holds a 46° vertical field of view and 14° downward tilt from 600 to 4,500 m. The plain receiver has no forest coverage texture, so the last view is intentionally empty at full draw distance.

Each range has eight warmup frames, 24 timed frames in `distance.csv` and a separate PNG and coverage query. Tree draws include both opaque and blended tree submissions. Ground footprints are counted separately. Opaque triangles and instances include overlapping detail levels and submissions discarded by the shader. The scene and alpha timings cover their whole passes.

Check the header in `coverage.csv`. The pipeline query reports opaque fragment invocations when available. The fallback counts opaque samples passing depth, which excludes discarded fragments and blended coverage. A fading tree can remain visible with zero opaque samples.

## Forest colour and personal distance

The forest stage fixes the camera distance at 1,050 m. Each of three stands has a different planting probability at 8 m spacing. The reference keeps individual trees. On this stage only, `--short-draw-distance` scales the range to 18% to move the entire plot beyond the terrain handoff while keeping the camera below the clouds. Use `--off forest-view` to restore the previous terrain shading. The colour error compares the mean RGB of the same sampled rectangle on each side.

The close stage uses a single tree and normal detail selection. Use `--off tree-close` for the control. The report checks all 13 views beyond the outer fade for exact image equality. The flight and street logs are separate game runs.

```bash
D=docs/tree-lab-05
mkdir -p "$D"
for look in summer spring autumn winter young old; do
  suffix="-$look"
  args=(--tree-season "$look")
  case "$look" in
    summer) suffix="" ;;
    young|old) args=(--tree-age "$look") ;;
  esac
  "$NEW" --tree-study forest --tree-stage "$D/real$suffix" "${args[@]}"
  "$NEW" --tree-study forest --tree-stage "$D/new$suffix" "${args[@]}" --short-draw-distance
done
"$NEW" --tree-study forest --tree-stage "$D/old" --short-draw-distance --off forest-view
"$NEW" --tree-study close --tree-stage "$D/standard" --off tree-close
"$NEW" --tree-study close --tree-stage "$D/detail"
"$NEW" --seed 42 --view forest-flight --short-draw-distance --off cloud-shadows,forest-view --shot "$D/alt-old.png"
"$NEW" --seed 42 --view forest-flight --short-draw-distance --off cloud-shadows --shot "$D/alt-new.png"
"$NEW" --seed 42 --view country-lane --flyover --off forest-view,tree-close --shot "$D/flight-off.png" > "$D/flight-off.log"
"$NEW" --seed 42 --view country-lane --flyover --shot "$D/flight-on.png" > "$D/flight-on.log"
"$NEW" --seed 42 --street-benchmark --shot "$D/street-on.png" > "$D/street-on.log"
python3 -B scripts/tree_trials.py "$D"
```
