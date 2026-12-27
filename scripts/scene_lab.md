# Town visual reviews

Open `docs/transition-lab/index.html` for six terrain comparisons and
`docs/vehicle-lab/index.html` for seven design choices and ten optional
inspection shots. Each directory also contains a self-contained `review.zip`.
Extract the whole archive before opening its index. Captures and the two
reports are local output and are ignored by Git.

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

Append the result key as the third argument to the appropriate Python
command to print the choices. Each key identifies the scene list and the
captured images. Keep the matching index, frames.csv files and images to
decode votes after a new capture.
