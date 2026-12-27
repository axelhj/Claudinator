# Hillside study

Run the release renderer and generate the offline ballot from the repository root.
Use a new directory for later rounds so existing result keys still resolve.

```bash
./build/release/town --seed 42 --hill-stage docs/hill-lab-01
python3 -B scripts/hill_trials.py docs/hill-lab-01 --zip
```

Open `docs/hill-lab-01/index.html` beside its images, or extract the entire
`hillsides.zip` first. Drag across the image or press Space to alternate.
A and B select a side, T ties them, N rejects both, and Skip leaves a dash.
The gallery and expandable measurements reveal the settings.

Keep `study.json` with the results. The key identifies both the ordered comparisons
and the exact set of screenshots. Decode a returned ballot with

```bash
python3 -B scripts/hill_trials.py docs/hill-lab-01 --decode "$KEY"
```

The four cameras target a single sunlit slope. Distances are measured to that
target. The 4 m and 2 m grids refine the central nine patches and retain the
8 m boundary profile. All variants share the same trees and sun. Each view
records twelve opaque scene GPU samples after six warm-up frames. The capture
frame is excluded. Compare grid costs within a view. These timings omit most
gameplay work and do not predict whole-game frame rates.
