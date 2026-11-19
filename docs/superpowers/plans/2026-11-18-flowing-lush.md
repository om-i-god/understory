# Flowing + Lush (round 8) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every Understory scene moves with the music through smooth momentum-carrying signals, contains no people or man-made things, and is lush with living growth.

**Architecture:** A new core unit `us_flow` turns the reactivity-scaled audio features into spring-smoothed signals (`flow gust ripple shimmer drift gust_dir`) that the engine writes into the `us_audio` every scene reads. `tools/reactivity.py` is rewritten to score following, smoothness and windowed drum lift. Meadow is converted as a pilot, shown to the user, then the other 16 scenes are converted in parallel worktrees from a shared brief.

**Tech Stack:** C11 (CMake, portable core + OBS module), Python 3 + numpy for the metric, ffmpeg for PNG/GIF review.

**Spec:** `docs/superpowers/specs/2026-11-18-flowing-lush-design.md`

## Global Constraints

- No flow output changes by more than 0.15 (15% of its 0..1 range) between two 60 fps frames, at any Reactivity setting.
- Each of flow/gust/ripple/shimmer reaches ≥ 60% of its run peak within 0.3 s of the start of a strong hit run.
- In silence all of flow/gust/ripple/shimmer decay to a gentle non-zero idle (0 < x ≤ 0.15 after 6 s); `drift` advances at ≥ 0.2 × sim_dt per frame forever.
- Flow springs live in the engine, fed from reactivity-scaled features; outputs are never passed through `us_sat`/rescaled by k. `drift` advances on Speed-scaled sim dt.
- Drums feed the flow; `*_hit` flags are used only to spawn things whose own motion is then smooth. No position/size/brightness may step on a hit.
- No humans, figures, buildings, structures, vehicles, lights or signage in any scene. Hydrothermal chimneys (natural) stay. Lightning in Storm is the only full-frame flash.
- Ink rule: dense plants and creatures are dark-filled (darker than what's behind, occluding it) with a fine bright hairline rim. Pixel keeps solid silhouettes.
- Lush stays biome-true: desert stays a desert, Abyss stays dark.
- Perf: each scene's ink 1280×720 `avg_frame` ≤ 1.20 × its main baseline; OBS host test at US_BIG 0 lag on all 17. Lushness gives way first.
- gapCalm window is 46.9–47.9 s; drum lift is computed only at drums with none of the same drum in the preceding 1.0 s; < 3 such drums → n/a.
- Scenes never modify `src/core/*`. Never commit device names/IPs. READMEs describe behaviour (no "what it won't do").
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus

- Reactivity at max (k = 2) on a loud, dense mix: flow outputs must still obey the 0.15/frame step limit (pinned in Task 2 `test_flow_smooth_hot`).
- Minutes of silence (stream paused, mic muted): scenes must still drift, never freeze (pinned in Task 2 `test_flow_silence_idle`; per-scene silent render in Task 5/7 checks).
- Speed macro at 0 (×0.2): drift still advances, flow signals still respond in real time (pinned in Task 2 `test_flow_slow_speed`).
- NaN/inf audio from a broken source: flow outputs stay finite (pinned in Task 2 `test_flow_nan`).
- Scene switch mid-song (journey dissolve): flow state belongs to the engine, so the new scene picks up mid-swell instead of from zero (pinned in Task 3 `test_flow_survives_scene_change`).

---

### Task 1: Flow metric + baselines

**Files:**
- Modify: `tools/reactivity.py` (rewrite report section; keep CLI + rendering)
- Create: `docs/superpowers/plans/round8-baseline.txt`

**Interfaces:**
- Consumes: us_render `--measure` CSV columns as today (`t,level,onset,kick_hit,snare_hit,hat_hit,luma,delta,...`).
- Produces: report columns `follow kickL snareL hatL jerk rLvl gapCalm dMed`; `--old` flag keeps the old kickX/snareX/hatX table for comparison.

- [ ] **Step 1: Implement the metric.** With fps from `t` diffs and `sm(x, sec)` = moving average:
  - `follow` = corr(sm(delta, 0.5), sm(level + 0.5·onset, 0.5)).
  - `kickL/snareL/hatL` = for hits whose previous same-drum hit is ≥ 1.0 s earlier: mean(delta over t+0.2..t+1.5) / mean(delta over t−1.0..t), averaged; n/a when < 3 such hits.
  - `jerk` = median(|Δ²delta|) / (median(delta) + 0.05).
  - `gapCalm` on techno over 46.9 < t < 47.9; `rLvl`, `dMed` unchanged.
- [ ] **Step 2: Sanity-check on two scenes.** Run: `python3 tools/reactivity.py meadow && python3 tools/reactivity.py storm`. Expected: numbers on every track, no NaN except n/a lifts; follow mostly positive.
- [ ] **Step 3: Capture baselines on unchanged main code.** For all 17 scene ids in `src/scenes/registry.c`: new metric table, `--old` table, and `avg_frame` from `./build/us_render --scene <id> --synth --style ink --prewarm 40 --start 40 --seconds 12 --size 1280x720 --every 1000000 --out out/base`. Save all to `round8-baseline.txt`.
- [ ] **Step 4: Commit** `tools/reactivity.py` + baseline: "reactivity.py: flow metric (follow, windowed drum lift, jerk)".

### Task 2: `us_flow` core unit

**Files:**
- Create: `src/core/us_flow.h`, `src/core/us_flow.c` (picked up by the CMake glob; re-run configure)
- Modify: `src/core/us_audio.h` (new fields at the end of `us_audio`)
- Test: `tests/test_core.c` (new `test_flow_*` functions, called from `main`)

**Interfaces:**
- Produces, in `us_audio`: `float flow, gust, ripple, shimmer, gust_dir; double drift;`
- Produces:
  ```c
  typedef struct us_flow { /* spring states; layout is the implementer's */ } us_flow;
  void us_flow_reset(us_flow *f);
  /* reads a's (already reactivity-scaled) level/onset/kick/snare/hat/mid/high/air/width; writes a->flow..drift */
  void us_flow_update(us_flow *f, us_audio *a, float real_dt, float sim_dt);
  ```

- [ ] **Step 1: Write failing tests** driving `us_flow_update` with hand-built `us_audio` at real_dt = sim_dt = 1/60:
  - `test_flow_smooth_hot`: 8 s of kick/snare/hat = 1 on every 15th frame decaying ×0.8/frame, level = 1, onset = 1 on hits; every signal |Δ| ≤ 0.15 per frame.
  - `test_flow_rise`: same input; each of flow/gust/ripple/shimmer ≥ 0.6 × its 8 s peak by frame 18 (0.3 s).
  - `test_flow_silence_idle`: after the hot run, 6 s of zeros → each of the four in (0, 0.15]; drift increased by ≥ 0.2 × 6 over those 6 s.
  - `test_flow_slow_speed`: sim_dt = 0.2/60 → drift still strictly increases each frame; flow still reaches ≥ 0.6 × peak by 0.3 s (springs on real_dt).
  - `test_flow_nan`: NaN/inf in every input field for 60 frames then normal input → all outputs finite throughout and within [0,1] (gust_dir [-1,1]).
  - `gust_dir` within [-1, 1] in every test.
- [ ] **Step 2: Run** `cmake -S . -B build -DUNDERSTORY_BUILD_PLUGIN=OFF && cmake --build build -j && ./build/us_tests`. Expected: FAIL (link error / missing symbols).
- [ ] **Step 3: Implement.** Each of flow/gust/ripple/shimmer is a critically-damped spring toward a target, stepped on real_dt, with velocity clamped so the per-frame step stays ≤ 0.15. Targets: flow ← level + onset/drums; gust ← kick + sub/bass impulse (held target that decays over ~1–2 s); ripple ← snare + mid (~0.4–0.8 s); shimmer ← hat + high/air (~0.2–0.4 s). Idle floor ~0.05–0.1 so silence settles but never reaches 0. `drift += sim_dt * (0.2 + flow)`. `gust_dir` = slow time noise nudged by width. Sanitise non-finite inputs to 0 at entry.
- [ ] **Step 4: Run** `./build/us_tests`. Expected: all pass, including existing tests.
- [ ] **Step 5: Commit** "core: us_flow — momentum signals (flow/gust/ripple/shimmer/drift/gust_dir)".

### Task 3: Engine wiring, bloom, measure columns

**Files:**
- Modify: `src/core/us_scene.h` (`us_engine` gains `us_flow flow;`, remove `light_pulse`)
- Modify: `src/core/us_engine.c:154-176` (call `us_flow_update(&e->flow, &a, dt, sdt)` after the reactivity scaling and speed calc), `:238-244` (bloom)
- Modify: `tools/us_render.c:258` (append `,flow,gust,ripple,shimmer` to the CSV header + rows)
- Test: `tests/test_core.c`

**Interfaces:**
- Consumes: Task 2 `us_flow_update`, `us_flow_reset`.
- Produces: `ctx->a->flow` etc. valid in every scene `frame` call.

- [ ] **Step 1: Failing test `test_flow_survives_scene_change`**: init engine, set scene `meadow`, run 3 s of loud synthetic audio, record `e.flow` signal values, `us_engine_set_scene(&e, "storm", seed)`, assert flow state unchanged (not reset) and next frame's `a.flow` within 0.15 of the previous.
- [ ] **Step 2: Run tests** — expected FAIL (no `e.flow`).
- [ ] **Step 3: Implement.** `us_engine_init` calls `us_flow_reset`; set_scene does not. Bloom: `amt = bloom * (1 + act * (0.35*a.flow + 0.25*a.gust + 0.25*(a.swell-0.4)))` (no light_pulse). us_render measure rows write the four signals.
- [ ] **Step 4: Run** `./build/us_tests` → pass; `python3 tools/reactivity.py meadow` → still runs; Meadow ink render at 41/50/58 s looks unchanged apart from bloom.
- [ ] **Step 5: Commit** "engine: flow signals per source; bloom breathes on flow".

### Task 4: Scene guide

**Files:** Modify `docs/scene-guide.md` (Inputs + reactivity sections), `docs/design.md` (one line about flow signals).

- [ ] **Step 1:** Document the six signals and their feel (table from the spec §1). Replace the "distinct, visible answer / kickX ≥ 2" guidance with: drums answer through gust/ripple/shimmer; `*_hit` only spawns; motion phase from `drift`; travelling waves (phase offset by position) not unison sway; the Ink dark-fill + lit-rim rule; no man-made things. Targets left as `TBD after pilot` placeholders that Task 6 fills.
- [ ] **Step 2: Commit** "docs: scene guide for flowing reactivity".

### Task 5: Meadow pilot

**Files:** Modify `src/scenes/meadow.c`, `README.md` (Meadow creature/plant list if changed).

- [ ] **Step 1: Audit.** List every place meadow.c reads `kick snare hat onset beat *_hit` (34 today) and every man-made/stick element; note which become flow-driven vs spawn-on-hit.
- [ ] **Step 2: Convert motion** to flow signals per Task 4 guide.
- [ ] **Step 3: Lush pass**: layered fore/mid/back growth, mixed grasses, wildflower drifts, shrubs/hedgerow edges, overlap with Ink dark-fill + lit rim; density 0 sparse-but-green, density 1 within perf.
- [ ] **Step 4: Verify.** `./build/us_tests` pass; renders per scene-guide (ink/pixel/mono at 41,50,58,63; silent `--start 66`; `--density 0` and `1`); 6 s motion GIF at 10 fps for build and drop; `python3 tools/reactivity.py meadow`: follow > baseline, jerk < baseline, lifts > 1 where measured, gapCalm < 1; avg_frame ≤ 1.2 × baseline. Look at every PNG.
- [ ] **Step 5: Commit** "Meadow: flowing + lush (pilot)".

### Task 6: User checkpoint

- [ ] **Step 1:** Install (`tools/install.sh`, needs OBS restart) and show the user Meadow stills (before/after), the GIFs, and metric deltas.
- [ ] **Step 2:** Apply their feedback to Meadow (and to us_flow constants if the feel is off — rerun Task 2 tests).
- [ ] **Step 3:** Fill the targets in `docs/scene-guide.md` from Meadow's final numbers (follow ≥ X, jerk ≤ Y×baseline, lifts ≥ Z, gapCalm < 1). Write the shared brief `docs/superpowers/plans/round8-scene-brief.md`: guide pointer, constraints from this plan, Meadow as the worked example (diff path), the scene's removal list from spec §3, its biome lush list from spec §4, verification commands, deliverables (PNGs, GIFs, metric table, timing).
- [ ] **Step 4: Commit** "round 8: pilot targets + scene brief". **Do not start Task 7 until the user approves the pilot.**

### Task 7: Scene pass (parallel worktrees)

Batches (2 scenes per agent, disjoint files): river+pond · fireflies+rain · storm+wind · tide+coral · snowfall+aurora · dunes+abyss · mycelium+pollen · valley+murmuration.

**Files per agent:** its two `src/scenes/<id>.c`; `src/core/us_journey.c` only for world_bonus text naming removed things (I apply those centrally after cherry-pick to avoid conflicts).

- [ ] **Step 1:** Dispatch 8 worktree agents with the brief; each does Task 5 Steps 1–4 for its scenes.
- [ ] **Step 2:** Review each agent's PNGs + GIFs + metrics + timing; send at most one follow-up each.
- [ ] **Step 3:** Cherry-pick to main; apply journey/README text changes; `./build/us_tests` pass after each pick.

### Task 8: Verify, ship

- [ ] **Step 1:** Full build incl. plugin; `./build/us_tests`; all 17 × ink/pixel/mono renders reviewed; `reactivity.py` for all 17 vs baseline appended to `round8-baseline.txt`; perf table.
- [ ] **Step 2:** `obs_host_test` with US_BIG: 0 lag on all 17.
- [ ] **Step 3:** grep scenes for `kite|cabin|house|lighthouse|lamp|lantern|fence|post|jetty|bridge|sign|barn|tent|figure` → only natural uses remain.
- [ ] **Step 4:** Refresh `docs/scenes.png` contact sheet + README; commit; push main; confirm Windows CI green; `tools/install.sh`. No release until the user has watched it in OBS.
