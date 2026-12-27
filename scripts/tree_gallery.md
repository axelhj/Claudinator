# Tree trials

Build the release game. Run the same command with two builds, saving the first run in `original` and the second in `candidate`. Each stage run replaces the captures in its output directory. Choose a fresh directory per ballot to preserve previous results.

```bash
./build/release/town.app/Contents/MacOS/town --tree-stage docs/trial-02/original
./build/release/town.app/Contents/MacOS/town --tree-stage docs/trial-02/candidate
python3 scripts/tree_gallery.py --root docs/trial-02
```

Open `docs/trial-02/index.html` in a browser. The report works offline and needs its sibling capture directories. The default root is `docs/tree-lab`. Every image is a game capture. The first ballot compares the eleven original trees from e0bc6fc9 to the new generator. For the two new grand trees, it compares controls grown to 30 m from ordinary models with dedicated 30 m meshes under identical rendering. When both builds include grand trees, their actual captures are paired.

The result key stores one choice per tree and detail level, the active angle at voting and an optional reason. Decode it with `python3 scripts/tree_gallery.py --decode "$KEY"`. Match the printed album ID to the footer of the saved gallery. The image checksum identifies a set of pictures independently of timing noise. Nothing uploads votes or changes game settings.

Keep the camera, stage dimensions, device and grove layout fixed. Run with the machine idle. Compare multiple runs before drawing conclusions about small timing changes. Use the live street benchmark and flyover to check whole-game performance. The gallery documents which draws each counter includes.
