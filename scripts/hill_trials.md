# Hillside study

Run the release renderer and generate the offline ballot from the repository root.
Use a new directory for later rounds so existing result keys still resolve.

```bash
./build/release/town --seed 42 --hill-stage docs/hill-lab-01-tuned
python3 -B scripts/hill_trials.py docs/hill-lab-01-tuned --zip
```

Open `docs/hill-lab-01-tuned/index.html` beside its images, or extract the entire
`hillsides.zip` first. Drag across the image or press Space to alternate.
A and B select a side, T ties them, N rejects both, and Skip leaves a dash.
The gallery and expandable measurements reveal the settings.

Keep `study.json` with the results. The key identifies both the ordered comparisons
and the exact set of screenshots. Decode a returned ballot with

```bash
python3 -B scripts/hill_trials.py docs/hill-lab-01-tuned --decode "$KEY"
```

The original four cameras and the added high approach target a single sunlit
slope. New reports use the first ground crossing along the centre ray sampled
every 25 cm. The original H1 labels instead measured the distance to the target.
The follow-up compares the tuned material with weathered stone at each camera,
both on smooth 4 m terrain. The gallery keeps all the original H1 variants.
The 4 m and 2 m grids refine the central nine patches and retain the
8 m boundary profile. All variants share the same trees and sun. Each view
records twelve opaque scene GPU samples after six warm-up frames. The capture
frame is excluded. Compare grid costs within a view. These timings omit most
gameplay work and do not predict whole-game frame rates.

## First ballot

The 22 votes for H1.67993021 included 12 preferences, five ties and five
rejections. Smooth 4 m terrain won both comparisons with 8 m. It tied once
and won once against smooth 2 m terrain. At 38 m, angular granite and stronger
relief won separate trials. At 110 m, weathered stone beat granite and mineral
beds beat plain stone. Both rejected pairs in view four showed a closer
ridge at about 82 m. Only the added high approach tests a clear 291 m view.
