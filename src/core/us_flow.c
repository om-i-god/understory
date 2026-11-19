/* Understory — flow signals. See us_flow.h. */
#include "us_flow.h"
#include "us_math.h"
#include <math.h>
#include <string.h>

#define IDLE 0.06f     /* silence settles here, never to a dead stop */
#define MAXSTEP 0.14f  /* per 60 fps frame, on the 0..1 output (spec: <= 0.15) */

/* spring stiffness (critically damped) and held-drive half-lives, per signal */
static const float OMEGA[4] = {9.0f, 9.0f, 11.0f, 14.0f};
static const float HOLD_HALF[4] = {0.5f, 0.4f, 0.3f, 0.16f};

static float fin(float x)
{
	return isfinite(x) ? us_clampf(x, 0.0f, 1.0f) : 0.0f;
}

void us_flow_reset(us_flow *f)
{
	memset(f, 0, sizeof(*f));
}

void us_flow_update(us_flow *f, us_audio *a, float real_dt, float sim_dt)
{
	if (!isfinite(real_dt) || real_dt <= 0)
		real_dt = 1.0f / 60.0f;
	if (real_dt > 0.1f)
		real_dt = 0.1f;
	if (!isfinite(sim_dt) || sim_dt < 0)
		sim_dt = real_dt;

	float level = fin(a->level), onset = fin(a->onset);
	float kick = fin(a->kick), snare = fin(a->snare), hat = fin(a->hat);
	float low = 0.5f * (fin(a->sub) + fin(a->bass));
	float mid = fin(a->mid), hi = 0.5f * (fin(a->high) + fin(a->air));
	float width = isfinite(a->width) ? us_clampf(a->width, 0.0f, 1.0f) : 0.5f;

	/* drives: drums enter through held envelopes so a hit becomes a push that lingers, not a pop */
	float in[4] = {
		us_sat(0.55f * level + 0.45f * fmaxf(onset, fmaxf(kick, snare))),
		us_sat(0.7f * kick + 0.35f * low * level),
		us_sat(0.7f * snare + 0.35f * mid * level),
		us_sat(0.7f * hat + 0.35f * hi * level),
	};
	/* frame-rate independent cap: MAXSTEP per 1/60 s */
	float cap = MAXSTEP * real_dt * 60.0f;
	float *out[4] = {&a->flow, &a->gust, &a->ripple, &a->shimmer};
	for (int k = 0; k < 4; k++) {
		float decay = powf(0.5f, real_dt / HOLD_HALF[k]);
		f->hold[k] = fmaxf(in[k], f->hold[k] * decay);
		if (!isfinite(f->hold[k]))
			f->hold[k] = 0;
		/* critically damped spring toward the held drive (semi-implicit Euler), sub-stepped at <= 1/60 s so
		 * it stays stable when frames run long (a struggling machine hands us up to 0.1 s) */
		float w = OMEGA[k];
		int ns = (int)ceilf(real_dt * 60.0f - 1e-4f);
		if (ns < 1)
			ns = 1;
		float h = real_dt / ns, x0 = f->x[k];
		for (int si = 0; si < ns; si++) {
			f->v[k] += (w * w * (f->hold[k] - f->x[k]) - 2.0f * w * f->v[k]) * h;
			f->x[k] += f->v[k] * h;
			if (f->x[k] < 0 || f->x[k] > 1) {
				f->x[k] = us_clampf(f->x[k], 0.0f, 1.0f);
				f->v[k] = 0;
			}
		}
		/* the frame's total step is still capped (MAXSTEP per 1/60 s) */
		float step = us_clampf(f->x[k] - x0, -cap, cap);
		f->x[k] = x0 + step;
		if (!isfinite(f->x[k]) || !isfinite(f->v[k]))
			f->x[k] = f->v[k] = 0;
		*out[k] = IDLE + (1.0f - IDLE) * f->x[k];
	}

	/* the wind's lean: slow noise in time, nudged by stereo width, eased */
	f->dir_t += real_dt * (0.04f + 0.08f * f->x[1]);
	if (f->dir_t > 1000.0f)
		f->dir_t -= 1000.0f;
	float target = us_clampf(0.85f * us_noise2(f->dir_t, 3.7f) * 1.4f + (width - 0.5f) * 0.4f, -1.0f, 1.0f);
	f->dir = us_approach(f->dir, target, 1.5f, real_dt);
	if (!isfinite(f->dir))
		f->dir = 0;
	a->gust_dir = us_clampf(f->dir, -1.0f, 1.0f);

	f->drift += (double)sim_dt * (0.2 + a->flow);
	if (!isfinite(f->drift))
		f->drift = 0;
	a->drift = f->drift;
}
