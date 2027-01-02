# Release guide

This project builds the three game ZIPs on an Apple silicon Mac. GitHub hosts the ZIPs you attach to a release. The automatically generated source archives contain the repository.

## Publish the prepared stage-120 files

The prepared build and tag are local. When ready to publish, follow step 5 below with `tag=stage-120` and `assets="$PWD/.tmp/releases/$tag"` after verifying that HEAD still matches the tag. Then continue here.

1. Open the [new release form](https://github.com/axelhj/Claudinator/releases/new) and choose the existing tag `stage-120`.
2. Enter **Peace-keeping at speed 3 — Stage 120**. Paste the contents of `.tmp/releases/stage-120-notes.md` into the description.
3. From the repository root, run `open .tmp/releases/stage-120` in Terminal. Drag the three ZIPs and `SHA256SUMS.txt` from Finder into the release form.
4. Save a draft and check the title, tag, four uploads and platform notes. For a stable release leave **This is a pre-release** unchecked and select **Set as latest release**.
5. Choose **Publish release**. Check [the release page](https://github.com/axelhj/Claudinator/releases/tag/stage-120) and try the download links. For a permanent blog link use the tagged page. For the newest stable release use [releases/latest](https://github.com/axelhj/Claudinator/releases/latest).

See [GitHub’s instructions for managing releases](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository) for draft, pre-release and immutable release settings.

## Build another stage

Run the following from the repository root. Replace the example stage number with the next unused number. Keep the existing tag when rebuilding a previously released commit.

### 1. Prepare the host

Use an Apple silicon Mac with Xcode command line tools, a working macOS SDK, CMake 3.28 or newer, Ninja, Python 3.11 or newer, and Homebrew LLVM and LLD under `/opt/homebrew`. Have Git, curl, tar, zip, unzip, ditto, codesign and shasum on PATH. The release scripts use the current checkout and the project’s vendored dependencies.

```bash
git status --short --branch
git fetch origin --tags
git log -1 --oneline
git tag --sort=-creatordate | head
python3 --version
xcrun --show-sdk-path
cmake --version
ninja --version
```

With a clean working tree on `main`, incorporate any upstream changes before testing. Review the commit you intend to release. Allow several GB of temporary space for the first build.

### 2. Build and test

```bash
python3 -B scripts/release/build.py
```

The first invocation downloads and verifies the compiler archives and dependencies. The caches and build trees stay in `.tmp/distribution`. Later builds reuse them. To retry one target, add `--target mac`, `--target win` or `--target linux`. Use `-j 4` to reduce CPU and memory use.

| ZIP suffix | Contents and runtime |
| --- | --- |
| macOS-arm64 | Apple silicon app with the Vulkan loader, KosmicKrisp driver and bundled shaders. The script ad hoc signs the app. Downloaded copies may trigger Gatekeeper. For a trusted public build arrange [Developer ID signing and notarization](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution) before making the final ZIP. |
| Windows-x64 | LLVM-MinGW x64 executable with the Vulkan loader and shaders. Install a Vulkan-capable GPU driver. |
| Linux-x64 | Debian 13 x86-64 build for X11 or XWayland. Requires the system Vulkan loader, GPU driver, glibc 2.38+ and libstdc++ with GLIBCXX_3.4.32. |

The Mac test runner uses the same Lua library as the game. For final verification, pass `--full-world` to case-filtered runs so every test uses its original world extent. Source-file runs already do this. These examples exercise key stage-120 changes.

```bash
runner=.tmp/distribution/mac/town_tests
"$runner" '--source-file=*test_bike*.cpp,*test_tyre_effects.cpp,*test_traffic*.cpp,*test_vehicle*.cpp,*test_steering.cpp,*test_saetta_corner.cpp,*test_motorway.cpp,*test_police.cpp,*test_road_mesh.cpp,*test_beach_planes.cpp' --test-suite-exclude=full,benchmark
"$runner" '--source-file=*test_province_roads.cpp,*test_urban_relief.cpp,*atlas_network_checks.hpp,*province_rides.hpp,*test_motorway.cpp' --test-suite-exclude=benchmark
"$runner" --full-world '--test-case=country road*,rural paving*,generated road bend*,road bend*,rural road*'
"$runner" --full-world '--test-case=greenways:*,pond*,waterfront:*,metro parks*,abandoned:*,map keeps each abandoned strip*'
"$runner" --full-world '--test-case=residential footprints:*,*compact neighbourhoods*,*neighbourhood influence*,*country markets*,*small streams:*,*river village cottages*,*archipelago*'
"$runner" --full-world '--test-case=*roof*,*bomb*,*battle*,*military airfield*,*wheel loader*,*scenic pass*,*road recovery*' --test-suite-exclude=benchmark
TOWN_MEADOW_SURVEY=1 "$runner" --full-world '--test-case=greenways:*'
```

For a clean rebuild after updating the compiler or dependency pins, move `.tmp/distribution` aside. Leave `.tmp/releases` in place. If a pinned Debian download expires, update its URL and digest together from the Debian package index, then rebuild and retest.

### 3. Tag and package locally

Commit the tested changes first. Check that the tag is unused both locally and on GitHub.

```bash
tag=stage-121
git status --short --branch
git tag --list "$tag"
git ls-remote origin "refs/tags/$tag"
```

If both tag lookups are empty and the working tree is clean, create the annotated tag and package its commit.

```bash
git tag -a "$tag" -m "Peace-keeping at speed 3 — $tag" HEAD
python3 -B scripts/release/pack.py "$tag"
```

The packager verifies that the tag points to HEAD, updates the builds, signs the Mac app, checks shader contents and archive integrity, and writes four assets to `.tmp/releases/$tag/`. It leaves an existing output folder untouched. Move that folder aside before repeating the packaging step. Do not commit the binaries or temporary build trees.

### 4. Check extracted copies

```bash
assets="$PWD/.tmp/releases/$tag"
(cd "$assets" && shasum -a 256 -c SHA256SUMS.txt)
check=$(mktemp -d)
ditto -x -k "$assets/Claudinator-$tag-macOS-arm64.zip" "$check"
app="$check/Claudinator/Claudinator.app"
codesign --verify --deep --strict "$app"
(cd "$check" && "$app/Contents/MacOS/town" --headless --seed 42 --view hillside --shot "$check/check.png")
open "$check/check.png"
```

Extract the Windows and Linux ZIPs on their respective platforms. Start `town.exe` on Windows and `./town` on Linux. Keep `shaders` and the Windows DLL beside the game. Check the menu, load a world, drive a vehicle, test sound, save and reload. Record any untested platforms in the release description.

### 5. Push and publish

```bash
git rev-parse HEAD "$tag^{commit}"
git push --atomic origin HEAD:refs/heads/main "refs/tags/$tag"
git ls-remote origin refs/heads/main "refs/tags/$tag^{}"
open "$assets"
```

Both commit IDs should match. If another commit has landed on GitHub, stop and reconcile it before releasing. Avoid force-pushing or moving a published tag. Use a new stage number for later fixes.

Follow the publishing steps above with the new tag, title and release notes. The build and packaging scripts never push or publish anything.
