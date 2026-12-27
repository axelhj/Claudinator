# Town visual reviews

Open `docs/transition-lab/index.html` for six terrain comparisons and
`docs/vehicle-lab/index.html` for seven design choices and ten optional
inspection shots. Each directory also contains a self-contained `review.zip`.
Extract the whole archive before opening its index. Captures and the two
reports are local output and are ignored by Git.

The follow-up review in `docs/surface-lab/index.html` compares the shadow
adjustment with the single-surface transition in both directions. It also
shows wheat plants at close range and fixed grass from two heights. The
first six-scene key, `L1.0a6f6ab7.BANNBX`, favoured the new summit and field
arrival, the old slope arrival, neither middle nor close slope, and flagged
the crop-row view. The follow-up replaces that distant view with a close
capture of an actual crop upload.

## Taking part

The terrain review pairs the previous build on the left with the new one on
the right. Play or drag through the same upload with a fixed camera.
The first two frames for the summit and fields bracket the upload at the
same clock time. The slope arrival starts just after the upload, so the first
instantaneous swap on the old build has already happened. A frame's
triangle count covers the scene submitted to the colour pass, including
overlapping meshes. It does not measure fragments or GPU time.

For cars, A is the regular model. B and C are alternatives with the same
wheelbase and tyre radius. The two motorcycle comparisons each have two
new options. Switch angles before voting. Click any shot to enlarge it and
use the left and right arrows to switch between matching views.

Votes are kept in browser storage when available. Choose **Copy key** and
paste the result into the conversation. A dash means skipped, X reports
an issue, T is a tie, N rejects all options and D selects both new designs.
In a single-frame check A means the result looks good. A short note with
the view name helps locate any reported issue.

## Repeating a review

Use the same scene, seed and pixel size on both builds. Capture the old
terrain build with the capture harness included before changing the terrain
or shaders. Keep that folder as the baseline. Run the second terrain
command and the vehicle capture on the current release build.

```bash
./build/release/town --seed 42 --transition-stage docs/transition-lab/before
./build/release/town --seed 42 --transition-stage docs/transition-lab/after
./build/release/town --seed 42 --vehicle-stage docs/vehicle-lab/final
python3 scripts/scene_lab.py transition docs/transition-lab
python3 scripts/scene_lab.py vehicle docs/vehicle-lab
```

For the follow-up, capture the same transition stage into
`docs/surface-lab/bias` with the shadow adjustment and
`docs/surface-lab/surface` with the new terrain interpolation. Use the
current executable for the grass frames.

```bash
./build/release/town --seed 42 --tree-study grass --tree-stage docs/surface-lab/rooted
python3 scripts/scene_lab.py surface docs/surface-lab
```

Append the result key as the third argument to the appropriate Python
command to print the choices. Each key identifies the scene list and the
captured images. Keep the matching index, frames.csv files and images to
decode votes after a new capture.
