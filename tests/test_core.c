/* Core unit tests: analyser, world, rasteriser, compose, every scene survives every style. */
#include "core/us_journey.h"
#include "../src/core/us_scene.h"
#include "../src/core/us_math.h"
#include "../src/core/us_flow.h"
#include <math.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0;
#define CHECK(cond, ...)                                  \
	do {                                              \
		if (!(cond)) {                            \
			fails++;                          \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__);              \
			printf("\n");                     \
		}                                         \
	} while (0)

static long ink_sum(const us_canvas *c)
{
	long s = 0;
	for (int i = 0; i < c->w * c->h; i++)
		s += c->ink[i];
	return s;
}

static void test_raster(void)
{
	us_canvas c;
	us_canvas_init(&c, 320, 180, 0);
	us_line(&c, 0.1f, 0.1f, 1.5f, 0.9f, 0.003f, 1.0f, US_MAT_STEM);
	CHECK(ink_sum(&c) > 0, "AA line drew nothing");
	us_canvas_clear(&c);
	/* far off-canvas line must not hang or write */
	us_line(&c, -50, -50, -40, -40, 0.01f, 1, 1);
	CHECK(ink_sum(&c) == 0, "offscreen line wrote pixels");
	us_line(&c, -1e6f, 0.5f, 1e6f, 0.5f, 0.002f, 1, 1);
	CHECK(ink_sum(&c) > 0, "huge line clipped away");
	us_canvas_clear(&c);
	us_disc(&c, 0.5f, 0.5f, 0.1f, 1, US_MAT_BLOOM);
	CHECK(c.mat[(90) * 320 + 90] == US_MAT_BLOOM, "disc material missing at centre");
	us_canvas_fade(&c, 0.5f);
	CHECK(c.ink[90 * 320 + 90] > 100 && c.ink[90 * 320 + 90] < 140, "fade 0.5 wrong: %d", c.ink[90 * 320 + 90]);
	us_canvas_free(&c);

	us_canvas_init(&c, 64, 36, 1);
	us_line(&c, 0, 0, 1.7f, 1, 0.001f, 1, 1);
	CHECK(ink_sum(&c) >= 255 * 50, "crisp line too short");
	us_tri(&c, 0.2f, 0.2f, 0.8f, 0.2f, 0.5f, 0.8f, 1, 2);
	us_ring(&c, 0.9f, 0.5f, 0.3f, 0.01f, 1, 3);
	us_canvas_free(&c);
}

static void test_compose(void)
{
	us_canvas c;
	us_canvas_init(&c, 8, 8, 1);
	c.ink[0] = 255;
	c.mat[0] = US_MAT_BLOOM;
	uint8_t rgba[8 * 8 * 4];
	us_look look = {.style = US_STYLE_MONO, .tint = {255, 176, 60}};
	us_compose(&c, &look, rgba);
	CHECK(rgba[0] == 255 && rgba[1] == 176 && rgba[2] == 60, "mono full ink != tint");
	CHECK(rgba[4] == 0 && rgba[7] == 255, "mono bg not black/opaque");
	c.ink[1] = 120;
	us_compose(&c, &look, rgba);
	CHECK(rgba[4] % 17 == 0 || rgba[4] == (255 * ((rgba[4] * 15 + 127) / 255) * 17 / 255), "mono not quantized");
	for (int p = 0; p < us_palette_count; p++) {
		look.style = US_STYLE_PIXEL;
		look.palette = p;
		us_compose(&c, &look, rgba);
		CHECK(rgba[3] == 255, "pixel alpha");
	}
	us_canvas_free(&c);
}

static void test_audio(void)
{
	us_analyzer *an = us_analyzer_create();
	us_audio a;
	float L[800], R[800];
	/* silence */
	memset(L, 0, sizeof(L));
	for (int i = 0; i < 60; i++) {
		us_analyzer_push(an, L, L, 800, 48000);
		us_analyzer_update(an, 1.0f / 60, 1, 1, 1, 1, &a);
	}
	CHECK(a.level < 0.05f && a.beat == 0, "silence not silent: lvl %.2f", a.level);
	CHECK(a.silence > 0.5f, "silence timer %.2f", a.silence);
	/* periodic kick at 2 Hz for 4 s: expect beats and bass */
	int beats = 0;
	float maxbass = 0;
	double t = 0;
	for (int f = 0; f < 240; f++) {
		for (int i = 0; i < 800; i++) {
			float bt = fmodf((float)t, 0.5f);
			L[i] = R[i] = 0.8f * expf(-bt * 10) * sinf(US_TAU * 55.0f * (float)t) + 0.01f * sinf((float)t * 3000);
			t += 1.0 / 48000;
		}
		us_analyzer_push(an, L, R, 800, 48000);
		us_analyzer_update(an, 1.0f / 60, 1, 1, 1, 1, &a);
		beats += a.beat;
		if (a.bass > maxbass) maxbass = a.bass;
	}
	CHECK(beats >= 5 && beats <= 12, "expected ~8 beats in 4 s, got %d", beats);
	CHECK(maxbass > 0.5f, "bass never rose: %.2f", maxbass);
	us_analyzer_destroy(an);
}

/* the narrow lowest log bands must follow a low tone switching on and off (not sit stuck at a constant) */
static void test_low_bands(void)
{
	us_analyzer *an = us_analyzer_create();
	us_audio a;
	float L[800];
	double t = 0;
	float on[4] = {0}, off[4] = {0};
	for (int f = 0; f < 600; f++) {
		int tone = (f / 60) % 2; /* 1 s on, 1 s off */
		for (int i = 0; i < 800; i++) {
			L[i] = 0.05f * sinf(US_TAU * 2000.0f * (float)t) +
			       (tone ? 0.6f * sinf(US_TAU * 38.0f * (float)t) : 0.0f);
			t += 1.0 / 48000;
		}
		us_analyzer_push(an, L, L, 800, 48000);
		us_analyzer_update(an, 1.0f / 60, 1, 1, 1, 1, &a);
		if (f >= 240 && f % 60 >= 40)
			for (int b = 0; b < 4; b++)
				(tone ? on : off)[b] += a.bands[b] / 100.0f;
	}
	for (int b = 0; b < 4; b++)
		CHECK(on[b] - off[b] > 0.25f, "band %d doesn't follow a 38 Hz tone: on %.2f off %.2f", b, on[b], off[b]);
	us_analyzer_destroy(an);
}

/* feeds a 6 s pattern and counts which drums the analyzer reports */
typedef enum { PAT_KICKS, PAT_SNARES, PAT_HATS, PAT_PAD, PAT_NOTES, PAT_NAN } pat_kind;
static void count_drums(pat_kind kind, int *nk, int *ns, int *nh)
{
	us_analyzer *an = us_analyzer_create();
	us_audio a;
	float L[800];
	us_rng rng;
	us_rng_seed(&rng, 11);
	double t = 0;
	*nk = *ns = *nh = 0;
	float lp = 0, ph = 0;
	for (int f = 0; f < 360; f++) {
		for (int i = 0; i < 800; i++) {
			float bt = (float)fmod(t, 0.5); /* a hit every half second */
			float x = 0.02f * sinf(US_TAU * 330.0f * (float)t); /* quiet bed so the mix is never empty */
			if (kind == PAT_KICKS) {
				ph += (50.0f + 110.0f * expf(-bt * 35.0f)) / 48000.0f;
				x += 0.9f * expf(-bt * 9.0f) * sinf(US_TAU * ph);
			} else if (kind == PAT_SNARES) {
				x += 0.5f * expf(-bt * 20.0f) * us_randr(&rng, -1, 1);
			} else if (kind == PAT_HATS) {
				float n = us_randr(&rng, -1, 1);
				lp += 0.7f * (n - lp);
				x += 0.3f * expf(-bt * 70.0f) * (n - lp);
			} else if (kind == PAT_PAD) {
				x += 0.3f * (0.5f + 0.5f * sinf((float)t * 0.7f)) * sinf(US_TAU * 220.0f * (float)t);
			} else if (kind == PAT_NOTES) {
				static const float notes[4] = {523.3f, 659.3f, 784.0f, 1046.5f};
				float fr = notes[(int)(t / 0.5) & 3];
				x += 0.4f * expf(-bt * 4.0f) * sinf(US_TAU * fr * (float)t);
			} else if (kind == PAT_NAN) {
				x = (i % 97 == 0) ? NAN : (i % 89 == 0 ? INFINITY : x);
			}
			L[i] = x;
			t += 1.0 / 48000;
		}
		us_analyzer_push(an, L, L, 800, 48000);
		us_analyzer_update(an, 1.0f / 60, 1, 1, 1, 1, &a);
		if (f >= 60) { /* let it settle for a second */
			*nk += a.kick_hit;
			*ns += a.snare_hit;
			*nh += a.hat_hit;
		}
		if (kind == PAT_NAN) {
			int finite = isfinite(a.level) && isfinite(a.bass) && isfinite(a.kick) && isfinite(a.bands[5]);
			CHECK(finite, "NaN/inf input leaked into the features at frame %d", f);
			if (!finite)
				break;
		}
	}
	us_analyzer_destroy(an);
}

static void test_drums(void)
{
	int k, s, h;
	/* 5 s after settling = 10 hits */
	count_drums(PAT_KICKS, &k, &s, &h);
	CHECK(k >= 9 && k <= 11 && s <= 1 && h <= 1, "kicks: kick %d snare %d hat %d (want ~10/0/0)", k, s, h);
	count_drums(PAT_SNARES, &k, &s, &h);
	CHECK(s >= 8 && s <= 11 && k <= 1, "snares: kick %d snare %d hat %d (want ~0/10/any)", k, s, h);
	count_drums(PAT_HATS, &k, &s, &h);
	CHECK(h >= 8 && h <= 11 && k == 0 && s <= 1, "hats: kick %d snare %d hat %d (want 0/0/10)", k, s, h);
	count_drums(PAT_PAD, &k, &s, &h);
	CHECK(k + s + h == 0, "a swelling pad read as drums: kick %d snare %d hat %d", k, s, h);
	count_drums(PAT_NOTES, &k, &s, &h);
	CHECK(s + h <= 1 && k == 0, "plucked notes read as drums: kick %d snare %d hat %d", k, s, h);
	count_drums(PAT_NAN, &k, &s, &h);
}

/* hostile inputs: every primitive must survive NaN / inf / huge / negative values quickly */
static float nasty(us_rng *r)
{
	switch (us_rng_u32(r) % 8) {
	case 0: return NAN;
	case 1: return INFINITY;
	case 2: return -INFINITY;
	case 3: return 1e30f;
	case 4: return -1e30f;
	case 5: return us_randr(r, -3, 3);
	case 6: return us_randr(r, -1e6f, 1e6f);
	default: return us_rand(r);
	}
}

static void test_canvas_torture(void)
{
	for (int crisp = 0; crisp < 2; crisp++) {
		us_canvas c;
		us_canvas_init(&c, 320, 180, crisp);
		us_rng r;
		us_rng_seed(&r, 99);
		float field[16] = {0.5f, NAN, 1, INFINITY, 0.2f, 0.3f, -1, 2, 0, 0, 1, 1, 0.5f, 0.5f, 0.5f, 0.5f};
		clock_t t0 = clock();
		for (int i = 0; i < 4000; i++) {
			float a = nasty(&r), b = nasty(&r), d = nasty(&r), e = nasty(&r), f = nasty(&r), g = nasty(&r);
			float v = (i & 3) ? us_rand(&r) : nasty(&r);
			us_disc(&c, a, b, d, v, 1);
			us_line(&c, a, b, d, e, f, v, 2);
			us_arc(&c, a, b, d, e, f, g, v, 3);
			us_ring(&c, a, b, d, e, v, 3);
			us_tri(&c, a, b, d, e, f, g, v, 4);
			us_field(&c, field, 4, 4, v, 5, a, b, d, e);
			float xy[6] = {a, b, d, e, f, g};
			us_polyline(&c, xy, 3, us_rand(&r) * 0.01f, v, 6);
			us_put(&c, (int)(us_rand(&r) * 400) - 40, (int)(us_rand(&r) * 300) - 60, v, 7);
		}
		double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
		CHECK(secs < 5.0, "hostile draws took %.1f s on a %s canvas (something loops on bad input)", secs,
		      crisp ? "crisp" : "ink");
		us_canvas_free(&c);
	}
}

static void test_world_corrupt(void)
{
	const char *path = "us_world_corrupt.json";
	FILE *f = fopen(path, "w");
	CHECK(f != NULL, "write corrupt world");
	if (!f)
		return;
	fprintf(f, "{ \"age\": nan, \"energy\": -5, \"moisture\": 1e30, \"water_level\": -inf, \"season\": 9.5,"
		   " \"day_phase\": -0.25, \"growth\": \"oops\", \"bloom\": 0.4");
	fclose(f);
	us_world w;
	CHECK(us_world_load(&w, path), "load corrupt world");
	CHECK(w.age == 0 && w.energy == 0, "age/energy not sanitised: %f %f", w.age, w.energy);
	CHECK(w.moisture >= 0 && w.moisture <= 1, "moisture out of range: %f", w.moisture);
	CHECK(w.water_level >= 0 && w.water_level <= 1, "water_level out of range: %f", w.water_level);
	CHECK(w.season >= 0 && w.season < 4, "season out of range: %f", w.season);
	CHECK(w.day_phase >= 0 && w.day_phase < 1, "day_phase out of range: %f", w.day_phase);
	CHECK(fabsf(w.bloom - 0.4f) < 1e-4f, "a good field next to bad ones was lost: %f", w.bloom);
	float before = w.growth;
	us_world_add(&w, &w.growth, NAN, 0.1f);
	CHECK(w.growth == before, "NaN reached the world through us_world_add");
	remove(path);
}

static void test_world(void)
{
	us_world w;
	us_world_init(&w);
	us_audio a;
	memset(&a, 0, sizeof(a));
	a.level = 0.8f;
	a.swell = 0.8f;
	a.bass = 0.8f;
	a.active = 1;
	int steps = 0;
	for (int i = 0; i < 3600; i++)
		steps += us_world_step(&w, &a, i / 60.0, 1.0f / 60, 1);
	CHECK(steps == 3600, "steps %d", steps);
	CHECK(us_world_step(&w, &a, 3599 / 60.0, 1.0f / 60, 1) == 0, "double step not deduped");
	CHECK(w.storm_charge > 0.1f, "storm didn't charge: %.3f", w.storm_charge);
	CHECK(w.growth > 0.15f, "growth didn't rise: %.3f", w.growth);
	const char *path = "us_world_test.json"; /* cwd: portable (no /tmp on Windows) */
	CHECK(us_world_save(&w, path), "save");
	CHECK(us_world_save(&w, path), "save over an existing file");
	us_world r;
	CHECK(us_world_load(&r, path), "load");
	CHECK(fabsf(r.growth - w.growth) < 1e-4f && fabsf(r.season - w.season) < 1e-4f, "roundtrip");
	remove(path);
	float sum = 0;
	for (int s = 0; s < 4; s++)
		sum += us_world_season_w(&w, s);
	CHECK(sum > 0.7f && sum < 1.3f, "season weights sum %.2f", sum);
}


/* ---- us_flow: momentum signals ---- */
#define FDT (1.0f / 60.0f)
static float *flow_sig(us_audio *a, int k)
{
	return k == 0 ? &a->flow : k == 1 ? &a->gust : k == 2 ? &a->ripple : &a->shimmer;
}
static const char *flow_name[4] = {"flow", "gust", "ripple", "shimmer"};

/* strong drums on every 15th frame, decaying x0.8/frame; everything loud */
static void hot_input(us_audio *a, int f)
{
	float env = powf(0.8f, (float)(f % 15));
	memset(a, 0, sizeof(*a));
	a->level = 1;
	a->onset = env;
	a->kick = a->snare = a->hat = env;
	a->sub = a->bass = a->lowmid = a->mid = a->high = a->air = 1;
	a->kick_hit = a->snare_hit = a->hat_hit = a->beat = (f % 15) == 0;
	a->swell = 1;
	a->width = 0.5f;
	a->active = 1;
}

/* runs `frames` of hot input; returns per-signal peaks; checks the per-frame step limit */
static void flow_hot_run(us_flow *f, int frames, float sim_dt, float peak[4], float at18[4], int *step_fail)
{
	float prev[4] = {0};
	for (int i = 0; i < frames; i++) {
		us_audio a;
		hot_input(&a, i);
		us_flow_update(f, &a, FDT, sim_dt);
		for (int k = 0; k < 4; k++) {
			float v = *flow_sig(&a, k);
			if (i > 0 && fabsf(v - prev[k]) > 0.15f + 1e-5f)
				(*step_fail)++;
			if (v > peak[k])
				peak[k] = v;
			if (i == 18)
				at18[k] = v;
			prev[k] = v;
		}
		CHECK(a.gust_dir >= -1 && a.gust_dir <= 1, "gust_dir %f out of range", a.gust_dir);
	}
}

static void test_flow_smooth_hot(void)
{
	us_flow f;
	us_flow_reset(&f);
	float peak[4] = {0}, at18[4] = {0};
	int steps = 0;
	flow_hot_run(&f, 8 * 60, FDT, peak, at18, &steps);
	CHECK(steps == 0, "flow signals stepped > 0.15 in one frame %d times", steps);
	for (int k = 0; k < 4; k++)
		CHECK(peak[k] > 0.4f, "%s never rose on a loud hot mix: peak %.2f", flow_name[k], peak[k]);
}

static void test_flow_rise(void)
{
	us_flow f;
	us_flow_reset(&f);
	float peak[4] = {0}, at18[4] = {0};
	int steps = 0;
	flow_hot_run(&f, 8 * 60, FDT, peak, at18, &steps);
	for (int k = 0; k < 4; k++)
		CHECK(at18[k] >= 0.6f * peak[k], "%s too slow: %.2f at 0.3 s vs peak %.2f", flow_name[k], at18[k],
		      peak[k]);
}

static void test_flow_silence_idle(void)
{
	us_flow f;
	us_flow_reset(&f);
	float peak[4] = {0}, at18[4] = {0};
	int steps = 0;
	flow_hot_run(&f, 8 * 60, FDT, peak, at18, &steps);
	us_audio a;
	memset(&a, 0, sizeof(a));
	us_flow_update(&f, &a, FDT, FDT);
	double d0 = a.drift, dprev = a.drift;
	int stuck = 0;
	for (int i = 0; i < 6 * 60; i++) {
		memset(&a, 0, sizeof(a));
		us_flow_update(&f, &a, FDT, FDT);
		if (!(a.drift > dprev))
			stuck++;
		dprev = a.drift;
	}
	for (int k = 0; k < 4; k++) {
		float v = *flow_sig(&a, k);
		CHECK(v > 0 && v <= 0.15f, "%s after 6 s silence = %.3f (want gentle idle in (0, 0.15])", flow_name[k], v);
	}
	CHECK(a.drift - d0 >= 0.2 * 6 - 1e-3, "drift advanced only %.3f in 6 s of silence", a.drift - d0);
	CHECK(stuck == 0, "drift stood still on %d silent frames", stuck);
}

/* at low frame rates (a struggling machine: OBS hands the engine up to 0.1 s per frame) the springs must still
 * settle to idle in silence, never ring frame to frame */
static void test_flow_low_fps_settles(void)
{
	const float dts[3] = {1.0f / 30, 1.0f / 12, 0.1f};
	for (int di = 0; di < 3; di++) {
		float dt = dts[di];
		us_flow f;
		us_flow_reset(&f);
		us_audio a;
		int n = (int)(4.0f / dt);
		for (int i = 0; i < n; i++) {
			hot_input(&a, i);
			us_flow_update(&f, &a, dt, dt);
		}
		float prev[4] = {0};
		int flips = 0;
		for (int i = 0; i < n; i++) {
			memset(&a, 0, sizeof(a));
			us_flow_update(&f, &a, dt, dt);
			for (int k = 0; k < 4; k++) {
				float v = *flow_sig(&a, k);
				if (i > n / 2 && fabsf(v - prev[k]) > 0.02f)
					flips++;
				prev[k] = v;
			}
		}
		for (int k = 0; k < 4; k++) {
			float v = *flow_sig(&a, k);
			CHECK(v > 0 && v <= 0.15f, "dt %.3f: %s after 4 s silence = %.3f (want settled idle)", dt, flow_name[k], v);
		}
		CHECK(flips == 0, "dt %.3f: springs still moving %d times in the last 2 s of silence (ringing)", dt, flips);
	}
}

static void test_flow_slow_speed(void)
{
	us_flow f;
	us_flow_reset(&f);
	float peak[4] = {0}, at18[4] = {0}, prevd = -1;
	int steps = 0, stuck = 0;
	for (int i = 0; i < 4 * 60; i++) {
		us_audio a;
		hot_input(&a, i);
		us_flow_update(&f, &a, FDT, 0.2f * FDT);
		if (!(a.drift > prevd))
			stuck++;
		prevd = (float)a.drift;
		float v = a.flow;
		if (v > peak[0])
			peak[0] = v;
		if (i == 18)
			at18[0] = v;
	}
	(void)steps;
	CHECK(stuck == 0, "drift stalled at Speed x0.2 on %d frames", stuck);
	CHECK(at18[0] >= 0.6f * peak[0], "flow slowed by the Speed macro: %.2f at 0.3 s vs peak %.2f", at18[0], peak[0]);
}

static void test_flow_nan(void)
{
	us_flow f;
	us_flow_reset(&f);
	int bad = 0;
	for (int i = 0; i < 120; i++) {
		us_audio a;
		hot_input(&a, i);
		if (i < 60) {
			float junk = (i & 1) ? NAN : INFINITY;
			a.level = a.onset = a.kick = a.snare = a.hat = junk;
			a.sub = a.bass = a.lowmid = a.mid = a.high = a.air = a.width = -junk;
		}
		us_flow_update(&f, &a, FDT, FDT);
		for (int k = 0; k < 4; k++) {
			float v = *flow_sig(&a, k);
			if (!isfinite(v) || v < 0 || v > 1)
				bad++;
		}
		if (!isfinite(a.gust_dir) || a.gust_dir < -1 || a.gust_dir > 1 || !isfinite(a.drift))
			bad++;
	}
	CHECK(bad == 0, "non-finite audio leaked into flow outputs %d times", bad);
}

/* the flow belongs to the engine (one per source): a scene change keeps the swell going */
static void test_flow_survives_scene_change(void)
{
	us_engine e;
	us_engine_init(&e);
	us_engine_set_scene(&e, "meadow", 3);
	us_look look = {.style = US_STYLE_PIXEL, .tint = {200, 220, 255}};
	us_engine_configure(&e, &look, 320, 180, 1, 1.0f);
	e.params.reactivity = 1.0f; /* hottest setting */
	double t = 0;
	for (int i = 0; i < 3 * 60; i++) {
		us_audio a;
		hot_input(&a, i);
		t += FDT;
		us_engine_frame(&e, &a, FDT, t);
	}
	us_flow before = e.flow;
	CHECK(before.drift > 0.3, "engine never advanced the flow (drift %.3f)", before.drift);
	CHECK(before.x[0] > 0.4f, "engine flow didn't rise on loud audio (%.2f)", before.x[0]);
	us_engine_set_scene(&e, "storm", 3);
	CHECK(memcmp(&before, &e.flow, sizeof(before)) == 0, "scene change reset the flow");
	us_audio a;
	hot_input(&a, 180);
	us_engine_frame(&e, &a, FDT, t + FDT);
	for (int k = 0; k < 4; k++)
		CHECK(fabsf(e.flow.x[k] - before.x[k]) <= 0.15f, "%s jumped %.2f across the scene change", flow_name[k],
		      e.flow.x[k] - before.x[k]);
	us_engine_free(&e);
}

static void test_scenes(void)
{
	us_analyzer *an = us_analyzer_create();
	for (int si = 0; si < us_scene_count; si++) {
		const us_scene_vt *vt = us_scene_list[si];
		CHECK(us_scene_find(vt->id) == vt, "find %s", vt->id);
		for (int style = 0; style < US_STYLE_COUNT; style++) {
			us_engine e;
			us_engine_init(&e);
			us_engine_set_scene(&e, vt->id, 3);
			us_look look = {.style = style, .tint = {200, 220, 255}};
			us_engine_configure(&e, &look, 640, 360, 4, 1.0f);
			us_audio a;
			memset(&a, 0, sizeof(a));
			double t = 0;
			for (int f = 0; f < 90; f++) {
				a.level = a.bass = a.high = 0.5f + 0.5f * sinf(f * 0.3f);
				a.beat = (f % 15) == 0;
				a.onset = a.beat ? 1 : a.onset * 0.8f;
				a.active = 1;
				t += 1.0 / 30;
				us_engine_frame(&e, &a, 1.0f / 30, t + si * 1000 + style * 100);
			}
			/* switch style live mid-run */
			look.style = (style + 1) % US_STYLE_COUNT;
			us_engine_configure(&e, &look, 1280, 720, 6, 0.5f);
			for (int f = 0; f < 10; f++)
				us_engine_frame(&e, &a, 1.0f / 30, t + f / 30.0 + 0.5);
			/* density extremes + aspect change */
			e.params.density = 1;
			us_engine_configure(&e, &look, 1080, 1080, 6, 0.5f);
			for (int f = 0; f < 10; f++)
				us_engine_frame(&e, &a, 1.0f / 30, t + f / 30.0 + 2);
			e.params.density = 0;
			for (int f = 0; f < 10; f++)
				us_engine_frame(&e, &a, 1.0f / 30, t + f / 30.0 + 4);
			us_engine_free(&e);
		}
	}
	us_analyzer_destroy(an);
}

static void test_journey(void)
{
	us_journey j;
	us_journey_init(&j, 7);
	us_world w;
	us_world_init(&w);
	us_audio a;
	memset(&a, 0, sizeof(a));
	a.active = 1;
	int cur = 0, switches = 0, early = 0;
	float since = 0, dt = 1.0f / 30;
	for (int f = 0; f < 30 * 600; f++) {
		float t = f * dt;
		int loud = ((int)(t / 40)) % 2; /* 40 s quiet / 40 s loud sections */
		a.level = loud ? 0.85f : 0.15f;
		a.swell = us_approach(a.swell, a.level, 8, dt);
		a.centroid = 0.4f;
		a.beat = loud && (f % 15 == 0);
		since += dt;
		int nx = us_journey_step(&j, &a, &w, dt, cur, 30, 120);
		if (nx >= 0) {
			CHECK(nx != cur && nx < us_scene_count, "journey picked an invalid scene");
			if (since < 30 - 1e-3f)
				early++;
			since = 0;
			cur = nx;
			switches++;
		}
	}
	CHECK(early == 0, "journey switched before min dwell");
	CHECK(switches >= 5 && switches <= 20, "journey switched %d times in 10 min", switches);
	/* silence: no turning points, only the max-dwell timeout */
	memset(&a, 0, sizeof(a));
	switches = 0;
	for (int f = 0; f < 30 * 100; f++)
		if (us_journey_step(&j, &a, &w, dt, cur, 30, 120) >= 0)
			switches++;
	CHECK(switches <= 1, "journey wandered in silence (%d)", switches);
}

int main(void)
{
	test_raster();
	test_compose();
	test_audio();
	test_low_bands();
	test_drums();
	test_canvas_torture();
	test_world_corrupt();
	test_world();
	test_flow_smooth_hot();
	test_flow_rise();
	test_flow_silence_idle();
	test_flow_low_fps_settles();
	test_flow_slow_speed();
	test_flow_nan();
	test_flow_survives_scene_change();
	test_scenes();
	test_journey();
	if (fails) {
		printf("%d failure(s)\n", fails);
		return 1;
	}
	printf("all core tests passed (%d scenes)\n", us_scene_count);
	return 0;
}
