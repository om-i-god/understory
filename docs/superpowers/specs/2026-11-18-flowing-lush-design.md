# Flowing + lush: Understory round 8

Date: 2026-11-18. Status: draft for approval (builder-checked).

## Intent

The user wants Understory to feel like real, living nature:

1. **No people or man-made things.** Remove the stick figures "and such".
2. **Flowing reactivity.** The music should move through a scene the way wind moves grass or a current moves
   water. Motion builds up, carries momentum and eases off. It never pops on a drum hit.
3. **Lush nature.** Denser, fuller, richer living growth in every scene.

Why the current scenes feel wrong: rounds 5–7 tuned every scene to `tools/reactivity.py`. That tool scores
the picture change in the 3 frames after each kick, snare or hat against typical frame change, with targets
kickX ≥ 2, snareX ≥ 1.8 and hatX ≥ 1.4. Agents found that idle motion lowered the score, so they made
creatures and plants move mostly *on hits* and stay still in between. The result is twitchy and mechanical.
This round replaces that incentive.

## Goals

- Every scene's audio response is continuous and has momentum. Drums **feed** the flow (a kick adds energy
  to a current that then carries and decays over ~0.5–2 s). They never directly set a position, size or
  brightness that jumps in one frame.
- Louder or busier music means more motion, fuller growth and more light. Quiet music settles the scene
  without freezing it.
- Every scene is clearly fuller and more alive with plant life, suited to its setting.
- No humans, human figures, buildings, structures, vehicles, lights or signage in any scene.
- Animals drawn as stick or hairline shapes (e.g. the Storm deer, the Aurora reindeer) are redrawn as
  solid-bodied creatures with real silhouettes, or removed.

## Non-goals

- No new scenes, styles or OBS settings.
- No change to the shared world model (`us_world`), the journey director or the OBS module, except where a
  scene's world_bonus mentions something being removed.
- No new audio features beyond the flow signals below (the analyzer's detectors stay as they are).

## Anti-goals (a failure even if it works)

- Scenes that look like they are under a wobble/warp filter, or smeared, rather than genuinely moving.
- Constant churn that ignores the music: busy-but-deaf is as bad as twitchy.
- Strobing or full-frame flashes (lightning in Storm is the only allowed one, and stays).
- "Lush" that turns every scene into the same jungle: the desert stays a desert, the deep sea stays dark.
- Losing performance (builder's call on the line: each scene's ink 720p avg_frame may grow at most 20% over
  its main baseline; lushness gives way before this does): budgets in `docs/scene-guide.md` still hold (ink 720p ≤ ~4 ms avg is the guide;
  measured scenes run 6–10 ms on an idle machine and must not get meaningfully slower. OBS with US_BIG must
  stay at 0 lag on all 17).

## Approaches considered

- **A. Shared flow layer in core + per-scene pass (chosen by the user).** Add momentum-carrying signals to
  `us_audio`, replace the drum-jump metric with a flow metric, then one agent per scene moves its motion onto
  the flow signals, removes man-made things and adds lushness. Biggest job; gives consistent feel across all
  17 scenes and a measurement that stops regression to twitchiness.
- B. Smooth each scene locally. Cheaper, inconsistent, and the old metric would keep rewarding hits.
- C. A global audio-driven warp over the finished frame. Fast, but the twitch remains underneath and it
  blurs the ink linework (an anti-goal).

## Design

### 1. Flow signals (core)

Add to `us_audio`. **Where they're computed (builder's call, recorded):** in the engine (`us_engine_frame`),
per source, *after* the Reactivity scaling, fed from the already-scaled features (level, onset, kick, snare,
hat, high, air, width). The springs live in `us_engine` state, so Reactivity changes how hard the music
pushes, not the output directly: the springs still guarantee smoothness at any Reactivity setting, and
outputs are never re-scaled or clipped by `us_sat`. `drift` advances on the Speed-scaled sim dt, so the
Speed macro speeds the music clock as it does everything else. Sensitivity and gains reach the flow signals
through the analyzer features as now.

| field | what it is | feel |
|---|---|---|
| `flow` | overall energy with momentum: driven by level + onset/drum energy into a critically-damped spring (rise ~0.3 s, settle ~1.5 s) | the "current" everything rides |
| `gust` | low/kick-driven push: each kick adds an impulse to a damped spring; slower release (~1–2 s) | wind gusts, swells, surges |
| `ripple` | snare/mid-driven, faster spring (~0.4–0.8 s) | ripples, flutters, mid-height sway |
| `shimmer` | hat/high/air-driven, light and quick but still smooth (~0.2–0.4 s, no single-frame steps) | glints, leaf flicker, sparkle density |
| `drift` | phase accumulator: integrates `0.2 + flow` over time (seconds-scale), monotonic | a "music clock" scenes use for noise offsets / wave phase so motion speeds up with the music instead of jumping |
| `gust_dir` | slow -1..1 wandering direction (noise in time, nudged by stereo width) | which way the wind leans |

Exact constants are the builder's call; the requirements are: no output changes by more than ~15% of its
range in one 60 fps frame, each reaches near its peak within ~0.3 s of a strong hit run, and all decay to a
gentle non-zero idle in silence (`drift` keeps advancing at its idle rate, so scenes never freeze).

The engine's bloom `light_pulse` (us_engine.c ~line 241, currently an eased kick envelope that jumps 60%
toward the kick) is moved onto `flow`/`gust` so bloom breathes rather than blinks.

`docs/scene-guide.md` gains an "Inputs" entry for the flow signals and its guidance changes from "give each
drum a distinct visible answer" to "give each drum a distinct *flowing* answer through gust/ripple/shimmer;
use `*_hit` only to spawn things (a leaping fish, a falling seed) whose own motion is then smooth". The
"do not modify core" rule still holds for scene agents; the core change is done once, before the scene pass.

### 2. Flow metric (tools/reactivity.py)

Keep the harness (us_render --measure, test tracks). Replace the per-drum scores with:

- **follow**: correlation of a smoothed motion measure (frame delta, smoothed ~0.5 s) with the music's
  smoothed energy. Should be clearly positive on every track. This is the headline "answers the music" score.
- **kick/snare/hat lift**: mean motion over the 0.2–1.5 s window after each drum vs. the window before it.
  Should be > 1 (the drum visibly adds energy) but measured over a window, so a smooth rise scores and a
  one-frame pop does not score extra. Builder's call: lift is computed only at drums with none of the same
  drum in the preceding 1.0 s (phrase starts, breaks, sparse patterns), since regular beats every 0.5 s
  make the windows overlap. Tracks with fewer than 3 such drums report n/a.
- **jerk**: ratio of frame-to-frame change in motion (second difference of delta) to motion itself, i.e.
  how spiky the motion is. Lower is smoother. Report the scene's value against the pre-round baseline; it
  must drop.
- **rLvl** stays as it is. **gapCalm** is measured over the last 1.0 s of the techno gap (46.9–47.9 s)
  instead of the whole gap, so the springs have ~0.6 s to settle before it counts (builder's call). `dMed` stays as a sanity check (alive, not frantic), but idle
  motion is no longer penalised as such; the gap must still read calmer than the music.

Targets are set after the core change is in, by running the new metric on 2–3 scenes before and after a
trial conversion (Meadow, the reference scene, is the first). The builder records the targets in
scene-guide.md before the parallel scene pass starts. Baselines for all 17 scenes are captured on main
before any change.

### 3. Remove people and man-made things (per scene)

Known items (from a grep of src/scenes; agents should look for more, including anything drawn as a figure):

- Wind: kite + the small figure flying it; barn.
- Rain: fence + posts; house; chimney.
- Tide: lighthouse, lamps, lantern, fence.
- Snowfall: cabin + chimney (and its window light).
- Aurora: cabin, tent, chimney, lamp/light post.
- Pond: jetty.
- River: bridge, signs, fence, post.
- Valley: lanterns.
- Abyss: anything man-made (check "tent"/"chimney" hits; hydrothermal chimneys are natural and stay).
- Storm: barn, fence. Stick-figure deer are redrawn.
- Fireflies: lantern.

Where a removed thing was a focal point or carried an audio mapping, replace it with something natural
doing the same job (e.g. the Tide lighthouse's beam → a sea stack or headland with moonlight on it; the
Wind kite's melody-lift → a hawk riding thermals or seed heads lifting; the cabin window glow → nothing, or
a natural light source like moon on snow). Any world_bonus/journey text that names a removed thing is
updated. README creature lists are updated.

### 4. Lush (per scene)

Each scene gets substantially denser, layered living growth suited to its biome: foreground, mid and
background layers, varied species, plants overlapping and partly hiding each other. Plants also become the
main carriers of the flow: grass, leaves, reeds, kelp, coral polyps, etc. sway on `gust`/`gust_dir`,
ripple on `ripple`, and glint on `shimmer`, with travelling waves (motion visibly moving across a field
or along a frond) rather than everything swaying in unison.

Biome guidance (agents refine):
- Meadow, Wind, Field-type scenes: tall mixed grasses, wildflowers in drifts, shrubs, hedgerow edges.
- River, Pond, Fireflies, Rain: reeds, rushes, ferns, overhanging willows, mossy banks, lily/duckweed cover.
- Storm, Valley, Murmuration: denser tree lines and understorey at the horizon and foreground.
- Snowfall, Aurora: dense mixed evergreens, snow-laden branches, shrubs poking through snow.
- Dunes: oasis edge, desert bloom, grasses on dune crests, succulents; still clearly a desert.
- Coral, Abyss, Tide: kelp forests, sea grass meadows, sponge gardens, anemone fields; Abyss stays dark.
- Mycelium, Pollen: richer forest floor (mosses, ferns, leaf litter, fruiting bodies) and flowering plants.

Creatures stay; their motion moves onto the flow signals as well (birds glide and bank, fish school and
surge, not teleport or twitch).

**Ink rule (user decided):** dense plants and creatures are drawn dark-filled with a fine lit edge: the body is
filled darker than what is behind it, so it hides the layers behind, and keeps a bright hairline rim. This
is the same rule for all 17 scenes. Pixel keeps its existing solid silhouettes.

Lushness must hold in both Ink and Pixel, at density 0 and 1 (density 0 can be sparse but still green),
and within the performance budget.

## Execution shape (user decided A; the rest is the builder's)

1. Baseline: run the current metric and the new metric on main for all 17 scenes; save numbers.
2. Core: flow signals, engine bloom, scene-guide update, new reactivity.py. Tests + build green.
3. Pilot: convert Meadow fully (all three parts). Review its frames, GIFs and metrics; set the targets.
   **User checkpoint (user decided):** stop here and show the user Meadow stills, a motion GIF and an OBS
   install. The scene pass starts only after they approve the pilot's feel.
4. Parallel scene pass: one worktree agent per scene (or two scenes each, as round 7 did), shared brief,
   review each agent's PNGs + GIFs + metrics, one follow-up round, cherry-pick to main.
5. Verify: us_tests, all 17 × styles rendered, contact sheet refreshed, OBS host test at US_BIG, perf.
6. Push + install as before; not released until the user has watched it in OBS.

## Left to the builder

- Spring constants and exact formulas for the flow signals, within the requirements above.
- Exact metric formulas and final numeric targets (set from the pilot).
- Which natural element replaces each removed focal item, and which plants each scene gains.
- Agent batching and worktree layout.
