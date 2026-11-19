# Round 8 scene brief: flowing + lush

You are converting **two Understory scenes** (named in your dispatch) the way Meadow was converted in the
pilot. The user approved Meadow's look and feel. Match it.

## Read first

1. `docs/scene-guide.md`: the scene contract, the **flow signals** table, the rules (flowing not
   twitching, nature only, Ink fills) and the **targets**.
2. `docs/superpowers/specs/2026-11-18-flowing-lush-design.md`: intent, anti-goals, §3 (remove man-made),
   §4 (lush).
3. The worked example: `git show 0c29c27 -- src/scenes/meadow.c` (and the current `src/scenes/meadow.c`).
   Look at how it handles:
   - `gust_at()`, a travelling gust front: `bow * (0.55 + 0.45*sin(x*5 - drift*4))`.
   - Springs fed by `gust`, `ripple` and `shimmer`. The old kick and snare springs were deleted.
   - `*_hit` used only to spawn things: seed puffs, a hop, a startle.
   - `fill_disc` and `sward()` / `shrubs()`: Ink is dark-filled with an overwrite fill plus a lit rim; Pixel
     draws the rim and tuft line only, over its existing solid ground.
4. Your scenes' rows in `docs/superpowers/plans/round8-baseline.txt` (the new metric, the old metric, and
   the **serial** ink720 timing at the bottom).

## Rules

- Edit **only your two `src/scenes/<id>.c` files** (and their README lines, see Deliverables). Never touch
  `src/core`, `src/obs`, `tools`, other scenes or `us_journey.c`. If world_bonus/journey text names a thing you
  removed, report the exact string and I'll change it centrally.
- **Motion:** every position, size, angle or brightness that read `kick`/`snare`/`hat`/`onset`/`beat` directly
  now rides `flow`/`gust`/`ripple`/`shimmer`/`gust_dir`/`drift`. Prefer travelling waves (phase offset by
  position) over everything swaying in unison. `*_hit` only spawns.
- Creatures keep their life but move smoothly: birds glide and bank, fish school and surge. Nothing
  teleports or twitches.
- **Remove** every person, figure and man-made thing (spec §3 list plus anything else you find, including
  anything drawn as a figure). Where it was a focal point or carried an audio mapping, replace it with
  something natural doing the same job. Stick or hairline animals are redrawn with solid bodies, or removed.
- **Lush:** layered foreground, mid and back growth suited to the biome (spec §4), with plants overlapping
  each other. Plants are the main carriers of the flow. Keep the biome's identity: the desert stays a desert,
  the abyss stays dark. Ink: dark fill + fine lit rim. Pixel: keep solid silhouettes, and no fill that lands
  on the ground's own shade, which makes a flat slab.
- **Density:** 0 is sparse but still green (or still alive, for the sea and desert); 1 stays within perf.
- **Perf:** ink 720p avg_frame ≤ 1.2 × your scene's serial baseline. Lushness gives way first: use row-span
  fills, one polyline per shape, and no per-pixel loops over big discs.
- **Vibrant:** the user likes saturated, bold colour. Muted palettes and lone hairlines read as dull.
- Anti-goals:
  - A wobble or warp-filter look.
  - Busy motion that ignores the music.
  - Strobes. Storm's lightning is the only full-frame flash allowed.
  - Every scene turning into the same jungle.

## Setup (your worktree is already created for you)

```sh
cd <your worktree>          # given in the dispatch; deps/ and out/tracks are symlinked
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build build -j4
./build/us_tests            # must end: all core tests passed (17 scenes)
```

## Verify, per scene

```sh
./build/us_render --scene <id> --synth --style ink   --prewarm 40 --start 40 --seconds 24 --at 41,50,58,63 --out out/<id>/ink   --size 1280x720
./build/us_render --scene <id> --synth --style pixel --prewarm 40 --start 40 --seconds 24 --at 41,50,58,63 --out out/<id>/pixel --size 1280x720 --pixel 5 --palette 0
./build/us_render --scene <id> --synth --style mono  --tint 255,176,60 --prewarm 40 --start 40 --seconds 24 --at 41,50,58,63 --out out/<id>/mono --size 1280x720
./build/us_render --scene <id> --synth --style ink --prewarm 66 --start 66 --seconds 2 --at 67 --out out/<id>/silent --size 1280x720
./build/us_render --scene <id> --synth --style ink --density 0 --prewarm 50 --start 50 --seconds 1 --at 50 --out out/<id>/d0 --size 1280x720
./build/us_render --scene <id> --synth --style ink --density 1 --prewarm 50 --start 50 --seconds 1 --at 50 --out out/<id>/d1 --size 1280x720
# motion GIFs, 6 s at 10 fps, build (~44 s) and drop (~56 s):
./build/us_render --scene <id> --synth --style ink --prewarm 44 --start 44 --seconds 6 --every 3 --out out/<id>/gb --size 640x360
ffmpeg -y -loglevel error -framerate 10 -i out/<id>/gb/<id>_%06d.ppm out/<id>_build.gif   # likewise gd/drop at 56
python3 tools/reactivity.py <id>                     # compare against the targets in scene-guide.md
./build/us_render --scene <id> --synth --style ink --size 1280x720 --seconds 26   # avg_frame (timing)
```

Convert the PPMs to PNG (`sips -s format png` or ffmpeg) and **look at every image** with the Read tool
before you report. Other agents are rendering at the same time, so your timings run under load: report
them, and I re-time serially at merge.

## Deliverables

1. Commits on your worktree branch, one per scene: "<Scene>: flowing + lush". Update that scene's README
   creature/plant line if it changed.
2. A report with, per scene:
   - What you removed and what replaced it.
   - What lush growth you added.
   - Which drums map to what flowing answer.
   - The `reactivity.py` table next to its baseline rows, target by target (pass/fail).
   - The ink720 avg_frame against the serial baseline.
   - The absolute paths of the PNGs (ink/pixel/mono at 50 and 58, silent, d0, d1) and both GIFs.
   - Any journey/world_bonus strings that need changing.
   - Any target you missed, with why.
