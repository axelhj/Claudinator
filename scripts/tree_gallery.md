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
