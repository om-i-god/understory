/* Understory scene: Misty Valley — a mountain valley in the manner of an ink-wash landscape (shan shui).
 *
 * Four ranges stand one behind the other: pale far spires, the towering main massif, the cliff the
 * waterfall drops from (with a wooded spur in front of it, a flowering tree on its tip) and the near cliffs (an old pine
 * reaching out over the valley on the left, a bamboo grove on the right bank). Every peak has its own stepped silhouette:
 * flanks broken into shelves and risers (count, phase and sharpness per peak and side), a few leaning
 * spires; each shelf edge juts as a lip with a cut shadow under it, axe-cut strokes run down the riser and
 * small pines cling to some shelves. Each range is a graded wash that is darkest
 * at its crest and dissolves downward into mist, textured with streaky "hemp-fibre" strokes; crest lines,
 * texture strokes, moss dots and far pines are drawn on top as fine single-weight lines. The washes are
 * resolved painter-style in a low-res grid (nearer ranges cover farther ones), mist is mixed into the same
 * grid, then the grid is upsampled once onto the canvas. A thin waterfall feeds a river that winds through
 * the valley floor toward the viewer (it pours over a jutting rock lip, down a dark streaked cliff face between
 * gorge walls, and boils up white in the plunge pool); red-crowned cranes stand in the shallows and cross the sky.
 * Lush: forest crowns (pines and round broadleaf masses) line the mid and near crests, scrub and ferns crowd the
 * near cliffs and the foreground, reeds stand along the near river banks; all dark-filled with a lit rim in Ink.
 * Audio (flowing: drums feed the engine's gust / ripple / shimmer springs, hits only spawn things):
 *        gust (kick + lows) -> a front of wind rolls across the valley: forest crowns, bamboo, reeds, the old pine
 *        and the scrub lean in a travelling wave (gust_dir shades the lean), the waterfall swells (more strands,
 *        brighter, faster) and a bank of mist rolls out along the valley floor from its foot; a kick hit throws
 *        spray and a billow of mist off the plunge pool; ripple (snare + mids) -> leaves and needles flutter, the
 *        mist streams faster, cranes beat harder; a snare hit shakes needles loose and lifts cranes off the
 *        shallows / out of the mist; shimmer (hats + air) -> glints twinkle at the fall's foot, down the river,
 *        on the bamboo tips and the pine pads; flow -> the glow-worms and fireflies over the shallows brighten;
 *        loudness -> the mist thins and lifts to reveal the far peaks, the light warms (sun halo, gold-lit
 *        crests); swell -> mist height; bands[] -> ripple marks down the river (far = highs, near = lows);
 *        width -> mist drift; sub -> rings on the plunge pool; lowmid -> the fireflies' glow;
 *        air -> how much glitters. Pixel styles keep the mist and light it with the loudness instead.
 * World: daylight (sun / moon, stars, fireflies), season (spring plum blossom, summer green, autumn maple
 *        and falling leaves, winter snow caps, a thinner half-frozen fall and snowfall), moisture (mist
 *        density), water_level (river width, fall volume), wind (mist drift, bamboo lean), flock (how many
 *        cranes); writes moisture (the fall's spray).
 * Silence: mist keeps drifting and breathing, water keeps falling, cranes preen and now and then one
 *          glides in to land or flies off; the scene never stops.
 */
#include "../core/us_scene.h"
#include "../core/us_math.h"
#include <stdlib.h>
#include <string.h>

#define NL 4         /* mountain ranges, far -> near */
#define RN 513       /* ridge samples per range over u in [0,1] */
#define GWM 480      /* wash grid max */
#define GHM 272
#define MW 96        /* mist grid */
#define MH 56
#define MAXCOL 4096
#define MAX_CUN 260
#define MAX_DOT 260
#define MAX_FARPINE 40
#define MAX_CRANE 10
#define MAX_PART 360
#define MAX_PUFF 10
#define MAX_BAMBOO 16
#define MAX_RIP 70
#define MAX_STAR 120
#define NRIV 64      /* river centreline samples */
#define MAX_FOLD 96
#define MAX_LEDGE 200
#define FOLD_N 45
#define PINE_SEG 48
#define PINE_PAD 14
#define NPINE 4
#define NFLY 30     /* fireflies / glow-worms over the shallows */
#define NREED 56    /* reeds along the near river banks */

/* crisp-canvas ink values that land on palette shade steps 1..3 (after the compose gamma lift) */
#define STEP1 0.17f
#define STEP2 0.38f
#define STEP3 0.62f

#define U_FALL 0.700f /* the waterfall's column (fraction of width) */
#define Y_POOL 0.745f
#define U_PAV 0.583f  /* the wooded spur in front of the fall */

typedef struct {
	float c, wl, wr, top, foot, pw;
} peak_t;

typedef struct {
	float u, len, bend, v; /* a texture stroke down a flank */
	int l;
} cun_t;

typedef struct {
	float u, dy, r;
	int l;
} dot_t;

typedef struct {
	float u, h;
	int l;
} fpine_t;

typedef struct {
	float x, y, vx, vy; /* x as a fraction of width */
	float ph, rate, sc, life, tgt_x, tgt_y, t, kick;
	int state; /* 0 off, 1 standing, 2 flying away, 3 gliding in to land, 4 crossing */
	float dir;
} crane_t;

typedef struct {
	float x, y, vx, vy, life, len, ang, spin, age; /* x in normalized units (not fraction) */
	uint8_t mat, kind; /* kind 0 needle, 1 spray, 2 petal/leaf, 3 snow */
} part_t;

typedef struct {
	float x, y, r, life, amp; /* x fraction of width */
} puff_t;

typedef struct {
	float u, h, lean, ph;
	int nodes;
} bamboo_t;

typedef struct {
	float t, s, len, ph; /* along the river (0 far .. 1 near), across (-1..1) */
	int band;
} rip_t;

typedef struct {
	/* a pine: trunk + branch segments (pairs of points) and needle pads, relative to its root, height 1 */
	float seg[PINE_SEG * 4];
	int nseg;
	float pad[PINE_PAD * 3]; /* dx, dy, r */
	int npad;
	float u, y, sc, flip;
} pine_t;

typedef struct {
	us_rng rng;
	float ridge[NL][RN];
	float occ[NL][RN]; /* top of the nearest range in front of range l */
	cun_t cun[MAX_CUN];
	int ncun;
	dot_t dot[MAX_DOT];
	int ndot;
	fpine_t fp[MAX_FARPINE];
	int nfp;
	pine_t pine[NPINE];
	crane_t cr[MAX_CRANE];
	part_t pt[MAX_PART];
	int pt_i;
	puff_t pf[MAX_PUFF];
	int pf_i;
	bamboo_t bb[MAX_BAMBOO];
	int nbb;
	rip_t rp[MAX_RIP];
	float star[MAX_STAR * 3];
	float riv[NRIV * 3]; /* centre u, y, half-width (normalized height units) */
	float ledge_u[MAX_LEDGE];
	int ledge_l[MAX_LEDGE], ledge_d[MAX_LEDGE], nledge;
	float fold_u[MAX_FOLD][FOLD_N], fold_y[MAX_FOLD][FOLD_N], fold_k[MAX_FOLD][FOLD_N]; /* k: ink weight, 0 = hidden */
	int fold_l[MAX_FOLD], nfold;

	/* static wash grid, rebuilt when the grid size / aspect changes */
	int gw, gh;
	float gA;
	uint8_t lay[GWM * GHM];   /* visible range (255 = sky) */
	float st[GWM * GHM];      /* static wash value (shape * texture) */
	float snow[GWM * GHM];    /* where snow would lie */
	uint8_t water[GWM * GHM]; /* river coverage */
	uint8_t face[GWM * GHM];  /* the waterfall's cliff face (1) and its wet channel (2) */
	float fv[GWM * GHM];      /* per-frame composite value (land / water / snow, behind the mist) */
	float fq[GWM * GHM];      /* ... and the mist in front of it */
	uint8_t fm[GWM * GHM];    /* ... and material */
	float mist[MW * MH];
	int cx0[MAXCOL], cx1[MAXCOL];
	float ctx_[MAXCOL];
	float rowmax[GHM];
	/* two wash rows expanded to canvas width (land, mist, material), reused across canvas rows */
	float hv[2][MAXCOL], hq[2][MAXCOL];
	uint8_t hm[2][MAXCOL];
	int hrow[2];

	/* envelopes */
	float lvl, sflash, gust, dthx, dthy, surge, billow, kage, flash, glint, hat_seedf, shake, warm, sub_env, lm_env, air_env, drift, mistT, fallT;
	float bsw; /* bamboo: the wind's steady lean */
	float bandv[US_NBANDS];
	float snare_cool, kick_cool, land_t, cross_t, ring_t[3], snare_age, billow_w;
	int ring_i;
	/* the flow this frame (from the engine's springs): gust lean, ripple flutter, music clock */
	float fbow, frat, fdrift, fgu, fri, fshm, ffl, t;
	/* the rolling gust / flurry fronts a hit sends across (two slots each, so a new one never cuts off the last) */
	float gf_x[2], gf_amp[2], gf_dir[2], gf_age[2], gf_str[2], sf_x[2], sf_amp[2], sf_dir[2], sf_age[2], sf_str[2]; /* the rolling gust / flurry a hit sends across */
	float fly_u[NFLY], fly_y[NFLY], fly_ph[NFLY];
	float reed_t[NREED], reed_s[NREED], reed_h[NREED];
	int inited;
} st_t;

/* ------------------------------------------------------------------ helpers */

static float hash1(int k, float seed)
{
	uint32_t h = (uint32_t)k * 2654435761u ^ (uint32_t)(seed * 1000.0f) * 40503u;
	h ^= h >> 15;
	h *= 2246822519u;
	h ^= h >> 13;
	return (h & 0xffffff) / 16777216.0f;
}

/* Fast thin line for ink: Wu-style two-pixel antialiasing (falls back to us_line on crisp / wide lines). */
static void wline(us_canvas *c, float ax, float ay, float bx, float by, float width, float v, uint8_t mat)
{
	float wp = width * c->s;
	if (c->crisp || wp > 1.6f) {
		us_line(c, ax, ay, bx, by, width, v, mat);
		return;
	}
	if (!(v > 0.004f))
		return;
	v *= us_clampf(wp, 0.35f, 1.0f);
	float x0 = ax * c->s - 0.5f, y0 = ay * c->s - 0.5f, x1 = bx * c->s - 0.5f, y1 = by * c->s - 0.5f;
	if (!(x0 == x0) || !(y0 == y0) || !(x1 == x1) || !(y1 == y1))
		return;
	float dx = x1 - x0, dy = y1 - y0;
	int steep = fabsf(dy) > fabsf(dx);
	if (steep) {
		float t = x0; x0 = y0; y0 = t;
		t = x1; x1 = y1; y1 = t;
		t = dx; dx = dy; dy = t;
	}
	if (x0 > x1) {
		float t = x0; x0 = x1; x1 = t;
		t = y0; y0 = y1; y1 = t;
	}
	float g = fabsf(dx) > 1e-6f ? dy / dx : 0.0f;
	int i0 = (int)floorf(x0 + 0.5f), i1 = (int)floorf(x1 + 0.5f);
	int lim = steep ? c->h : c->w;
	if (i0 < 0) i0 = 0;
	if (i1 > lim - 1) i1 = lim - 1;
	if (i1 - i0 > 4000)
		return;
	for (int i = i0; i <= i1; i++) {
		float yy = y0 + g * (i - x0);
		int j = (int)floorf(yy);
		float f = yy - j;
		if (steep) {
			us_put(c, j, i, v * (1.0f - f), mat);
			us_put(c, j + 1, i, v * f, mat);
		} else {
			us_put(c, i, j, v * (1.0f - f), mat);
			us_put(c, i, j + 1, v * f, mat);
		}
	}
}

static void wpoly(us_canvas *c, const float *xy, int n, float width, float v, uint8_t mat)
{
	for (int i = 0; i + 1 < n; i++)
		wline(c, xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], width, v, mat);
}

/* a crisp-aware stroke: fine in ink, one pixel in pixel styles */
static void stroke(us_canvas *c, float ax, float ay, float bx, float by, float wi, float v, uint8_t m)
{
	if (c->crisp)
		us_line(c, ax, ay, bx, by, 0.001f, v, m);
	else
		wline(c, ax, ay, bx, by, wi, v, m);
}

/* slender leaf / petal: filled lens when crisp, outlined lens in ink */
static void petal(us_canvas *c, float cx, float cy, float ang, float len, float wid, float v, uint8_t mat)
{
	float dx = cosf(ang), dy = sinf(ang);
	float tx = cx + dx * len, ty = cy + dy * len;
	float mx = cx + dx * len * 0.45f, my = cy + dy * len * 0.45f;
	float nx = -dy * wid, ny = dx * wid;
	if (c->crisp) {
		us_tri(c, cx, cy, mx + nx, my + ny, tx, ty, v, mat);
		us_tri(c, cx, cy, mx - nx, my - ny, tx, ty, v, mat);
	} else {
		float pts[] = {cx, cy, mx + nx, my + ny, tx, ty, mx - nx, my - ny, cx, cy};
		wpoly(c, pts, 5, 0.0011f, v, mat);
	}
}

/* a glint: a bright point with a small four-ray star */
static void sparkle(us_canvas *c, float x, float y, float r, float v, uint8_t m)
{
	if (v < 0.02f)
		return;
	if (c->crisp) {
		us_point(c, x, y, 0.003f, v, m);
		if (v > 0.5f) {
			us_line(c, x - r, y, x + r, y, 0.001f, v * 0.6f, m);
			us_line(c, x, y - r, x, y + r, 0.001f, v * 0.6f, m);
		}
		return;
	}
	us_disc(c, x, y, 0.0014f, v, m);
	wline(c, x - r, y, x + r, y, 0.001f, v * 0.7f, m);
	wline(c, x, y - r, x, y + r, 0.001f, v * 0.7f, m);
}

/* the gust lean at x: a front that rolls across the valley with the music clock, so the trees bow in a
 * travelling wave rather than all at once */
static float gust_at(const st_t *s, float x)
{
	float g = s->fbow * (0.55f + 0.45f * sinf(x * 5.0f - s->fdrift * 4.0f)) + 0.025f * us_noise2(x * 1.7f - s->fdrift * 0.5f, 3.3f);
	/* a kick hit sends one gust rolling across the valley: a front that swells in, crosses and dies away */
	for (int k = 0; k < 2; k++)
		if (s->gf_amp[k] > 0.001f) {
			float d = (x - s->gf_x[k]) / 0.35f;
			if (d > -3.0f && d < 3.0f)
				g += s->gf_amp[k] * expf(-d * d);
		}
	return g;
}

/* the ripple's flutter at x: a quicker shiver, also travelling; a snare hit sends a flurry across too */
static float flut_at(const st_t *s, float x, float k)
{
	float f = s->frat;
	for (int k = 0; k < 2; k++)
		if (s->sf_amp[k] > 0.001f) {
			float d = (x - s->sf_x[k]) / 0.3f;
			if (d > -3.0f && d < 3.0f)
				f += s->sf_amp[k] * expf(-d * d);
		}
	return f * sinf(s->t * 7.0f + x * 9.0f + k) * (0.6f + 0.4f * sinf(s->t * 2.3f + k * 0.7f));
}

/* a glint's twinkle: k's own slow cycle; returns the cycle number (re-seeds its position while it is dark) and
 * the brightness 0..1 (a smooth sin^4 bump, so it eases in and out) */
static float twinkle(int k, float t, float rate, float *v)
{
	float ph = t * rate * (0.6f + 0.8f * hash1(k, 71.0f)) + hash1(k, 73.0f) * 7.0f;
	float cyc = floorf(ph), fr = ph - cyc;
	float sb = sinf(US_PI * fr);
	*v = sb * sb * sb * sb;
	return cyc + 0.5f;
}

/* an overwriting disc (darker than what is behind it: the MAX blend can only brighten); one span per row */
static void fill_disc(us_canvas *c, float x, float y, float r, float v, uint8_t mat)
{
	int iv = (int)(us_sat(v) * 255.0f + 0.5f);
	float rr = r * c->s, cx = x * c->s, cy = y * c->s;
	if (!(rr > 0) || rr > 4096 || !(cx == cx) || !(cy == cy))
		return;
	int j0 = (int)floorf(cy - rr), j1 = (int)ceilf(cy + rr);
	if (j0 < 0) j0 = 0;
	if (j1 > c->h - 1) j1 = c->h - 1;
	for (int j = j0; j <= j1; j++) {
		float dy = j + 0.5f - cy, q2 = rr * rr - dy * dy;
		if (q2 <= 0)
			continue;
		float hw = sqrtf(q2);
		int a = (int)ceilf(cx - hw - 0.5f), b = (int)floorf(cx + hw - 0.5f);
		if (a < 0) a = 0;
		if (b > c->w - 1) b = c->w - 1;
		if (a > b)
			continue;
		memset(c->ink + (size_t)j * c->w + a, iv, (size_t)(b - a + 1));
		memset(c->mat + (size_t)j * c->w + a, mat, (size_t)(b - a + 1));
	}
}

/* an overwriting triangle, one span per row */
static void fill_tri(us_canvas *c, float ax, float ay, float bx, float by, float cx, float cy, float v, uint8_t mat)
{
	int iv = (int)(us_sat(v) * 255.0f + 0.5f);
	float S = c->s;
	float X[3] = {ax * S, bx * S, cx * S}, Y[3] = {ay * S, by * S, cy * S};
	float y0 = fminf(Y[0], fminf(Y[1], Y[2])), y1 = fmaxf(Y[0], fmaxf(Y[1], Y[2]));
	if (!(y0 == y0) || !(y1 == y1) || y1 - y0 > 4096)
		return;
	int j0 = (int)floorf(y0), j1 = (int)ceilf(y1);
	if (j0 < 0) j0 = 0;
	if (j1 > c->h - 1) j1 = c->h - 1;
	for (int j = j0; j <= j1; j++) {
		float yy = j + 0.5f, lo = 1e9f, hi = -1e9f;
		for (int e = 0; e < 3; e++) {
			float xa = X[e], ya = Y[e], xb = X[(e + 1) % 3], yb = Y[(e + 1) % 3];
			if ((ya <= yy && yb > yy) || (yb <= yy && ya > yy)) {
				float xx = xa + (xb - xa) * (yy - ya) / (yb - ya);
				lo = fminf(lo, xx);
				hi = fmaxf(hi, xx);
			}
		}
		if (hi < lo)
			continue;
		int a = (int)ceilf(lo - 0.5f), b = (int)floorf(hi - 0.5f);
		if (a < 0) a = 0;
		if (b > c->w - 1) b = c->w - 1;
		if (a > b)
			continue;
		memset(c->ink + (size_t)j * c->w + a, iv, (size_t)(b - a + 1));
		memset(c->mat + (size_t)j * c->w + a, mat, (size_t)(b - a + 1));
	}
}

static float ridge_at(const st_t *s, int l, float u)
{
	float f = us_sat(u) * (RN - 1);
	int i = (int)f;
	if (i >= RN - 1)
		i = RN - 2;
	return us_lerp(s->ridge[l][i], s->ridge[l][i + 1], f - i);
}

static float occ_at(const st_t *s, int l, float u)
{
	float f = us_sat(u) * (RN - 1);
	int i = (int)f;
	if (i >= RN - 1)
		i = RN - 2;
	return us_lerp(s->occ[l][i], s->occ[l][i + 1], f - i);
}

static float mist_at(const st_t *s, float x, float y, float A)
{
	float fx = x / A * MW - 0.5f, fy = y * MH - 0.5f;
	if (!(fx == fx) || !(fy == fy))
		return 0;
	int ix = (int)floorf(fx), iy = (int)floorf(fy);
	float tx = fx - ix, ty = fy - iy;
	int x0 = ix < 0 ? 0 : ix >= MW ? MW - 1 : ix, x1 = ix + 1 < 0 ? 0 : ix + 1 >= MW ? MW - 1 : ix + 1;
	int y0 = iy < 0 ? 0 : iy >= MH ? MH - 1 : iy, y1 = iy + 1 < 0 ? 0 : iy + 1 >= MH ? MH - 1 : iy + 1;
	float a = us_lerp(s->mist[y0 * MW + x0], s->mist[y0 * MW + x1], tx);
	float b = us_lerp(s->mist[y1 * MW + x0], s->mist[y1 * MW + x1], tx);
	return us_lerp(a, b, ty);
}

/* ------------------------------------------------------------------ the ranges */

/* each peak stands on its own foot; beyond its half-width the flank keeps falling, so ranges never end in
 * a flat baseline: {centre, half-width left, right, top y, foot y, roundness (smaller = steeper, blunter)} */
static const peak_t P0[] = {{0.03f, 0.06f, 0.04f, 0.49f, 0.63f, 0.6f},  {0.11f, 0.02f, 0.05f, 0.38f, 0.63f, 0.4f},
			    {0.19f, 0.05f, 0.06f, 0.47f, 0.63f, 0.7f},  {0.28f, 0.03f, 0.025f, 0.40f, 0.63f, 0.35f},
			    {0.36f, 0.05f, 0.04f, 0.50f, 0.63f, 0.6f},  {0.62f, 0.025f, 0.05f, 0.32f, 0.63f, 0.4f},
			    {0.70f, 0.05f, 0.03f, 0.41f, 0.63f, 0.6f},  {0.785f, 0.04f, 0.02f, 0.29f, 0.63f, 0.35f},
			    {0.87f, 0.06f, 0.05f, 0.31f, 0.63f, 0.5f},  {0.955f, 0.03f, 0.06f, 0.36f, 0.63f, 0.45f}};
static const peak_t P1[] = {{0.47f, 0.045f, 0.075f, 0.10f, 0.74f, 0.4f},  {0.402f, 0.03f, 0.042f, 0.25f, 0.74f, 0.38f},
			    {0.552f, 0.026f, 0.05f, 0.215f, 0.74f, 0.45f}, {0.335f, 0.05f, 0.03f, 0.37f, 0.74f, 0.32f},
			    {0.64f, 0.035f, 0.05f, 0.32f, 0.74f, 0.5f},    {0.235f, 0.06f, 0.035f, 0.46f, 0.74f, 0.28f},
			    {0.12f, 0.07f, 0.05f, 0.5f, 0.74f, 0.6f},      {0.865f, 0.05f, 0.08f, 0.41f, 0.74f, 0.35f},
			    {0.745f, 0.035f, 0.05f, 0.45f, 0.74f, 0.55f},  {0.292f, 0.012f, 0.03f, 0.33f, 0.74f, 0.3f},
			    {0.598f, 0.028f, 0.011f, 0.30f, 0.74f, 0.3f}};
static const peak_t P2[] = {{0.785f, 0.115f, 0.24f, 0.37f, 0.80f, 0.3f}, {U_PAV, 0.026f, 0.03f, 0.655f, 0.765f, 0.5f},
			    {0.19f, 0.06f, 0.045f, 0.61f, 0.80f, 0.5f}, {0.95f, 0.06f, 0.06f, 0.33f, 0.80f, 0.4f},
			    {0.285f, 0.035f, 0.05f, 0.68f, 0.81f, 0.55f}, {0.875f, 0.012f, 0.035f, 0.30f, 0.80f, 0.3f}};
static const peak_t P3[] = {{0.0f, 0.1f, 0.165f, 0.40f, 1.02f, 0.42f}, {1.0f, 0.2f, 0.2f, 0.80f, 1.05f, 0.6f},
			    {0.335f, 0.06f, 0.08f, 0.955f, 1.03f, 0.35f}};
static const int NPK[NL] = {10, 11, 6, 3};
static const float ROUGH[NL] = {0.007f, 0.014f, 0.015f, 0.014f};
static const float STEPAMT[NL] = {0.55f, 0.9f, 0.9f, 0.75f}; /* how strongly flanks break into ledges */
static const float FADE[NL] = {0.07f, 0.15f, 0.17f, 0.45f};
static const float LV[NL] = {0.19f, 0.34f, 0.42f, 0.5f}; /* wash strength at the crest */

static const peak_t *peaks(int l)
{
	return l == 0 ? P0 : l == 1 ? P1 : l == 2 ? P2 : P3;
}

static float peak_y(const peak_t *p, float u)
{
	float d = u - p->c, w = d < 0 ? p->wl : p->wr;
	float t = fabsf(d) / w;
	float h = p->foot - p->top;
	if (t < 1.0f) /* |t|^1.4: crowns come to a point instead of a dome */
		return p->foot - h * powf(1.0f - powf(t, 1.4f + 0.6f * (p->pw > 0.35f)), p->pw);
	return p->foot + (t - 1.0f) * w * 2.5f;
}

/* flanks broken into ledges: t (0 crown .. 1 foot) is remapped onto a staircase -- long flat-ish shelves
 * and steep risers -- with a count, phase and sharpness of its own for each peak and side */
static float peak_y_crag(const peak_t *p, float u, int id, float amt)
{
	float d = u - p->c, w = d < 0 ? p->wl : p->wr;
	float t = fabsf(d) / w;
	if (t < 1.0f && amt > 0) {
		float side = d < 0 ? 0.0f : 0.5f;
		int n = 2 + (int)(hash1(id * 3 + 1, 2.0f + side) * 3.99f);
		float ph = hash1(id * 3 + 2, 5.0f + side);
		float sharp = 2.2f + 2.5f * hash1(id * 3, 7.0f + side);
		float tt = t * n + ph, fl = floorf(tt), fr = tt - fl;
		float t2 = (fl + powf(fr, sharp) - ph) / n;
		if (t2 < 0)
			t2 = 0;
		t = us_lerp(t, t2, amt * us_smooth(0.1f, 0.3f, t));
		float h = p->foot - p->top;
		return p->foot - h * powf(1.0f - powf(t, 1.4f + 0.6f * (p->pw > 0.35f)), p->pw);
	}
	return peak_y(p, u);
}

static void build_ridges(st_t *s, float jit)
{
	for (int l = 0; l < NL; l++) {
		const peak_t *P = peaks(l);
		for (int i = 0; i < RN; i++) {
			float u = i / (float)(RN - 1);
			float y = 1.6f, top = 1.0f;
			for (int k = 0; k < NPK[l]; k++) {
				float py = peak_y_crag(&P[k], u, l * 16 + k, STEPAMT[l]);
				if (py < y) {
					y = py;
					top = P[k].top;
				}
			}
			/* crags: ridged noise, stronger high up and on tall peaks */
			float hgt = us_sat((0.85f - y) / 0.6f);
			float rn = 1.0f - fabsf(us_fbm2(u * (16.0f + 5 * l), l * 7.3f + jit, 3));
			y -= ROUGH[l] * (0.5f + 2.0f * hgt) * rn * rn;
			/* shoulders and ledges down the flanks: a slow ridged wave, so no peak is a smooth bullet */
			float sh = 1.0f - fabsf(us_noise2(u * (7.0f + 2 * l), l * 5.9f + jit + 2.0f));
			y -= (l == 0 ? 0.012f : 0.034f) * sh * sh * sh * (0.4f + hgt);
			y += 0.004f * us_noise2(u * 70.0f, l * 3.1f + jit);
			(void)top;
			if (l == 2) /* the notch the waterfall pours through */
				y += 0.016f * expf(-(u - U_FALL) * (u - U_FALL) / (0.008f * 0.008f));
			s->ridge[l][i] = y;
		}
	}
	for (int l = 0; l < NL; l++)
		for (int i = 0; i < RN; i++) {
			float o = 2.0f;
			for (int k = l + 1; k < NL; k++)
				if (s->ridge[k][i] < o)
					o = s->ridge[k][i];
			s->occ[l][i] = o;
		}
}

static void build_ledges(st_t *s)
{
	s->nledge = 0;
	for (int l = 0; l < NL; l++) {
		const float *r = s->ridge[l];
		float du = 2.0f / (RN - 1);
		for (int i = 4; i < RN - 5 && s->nledge < MAX_LEDGE; i++) {
			if (r[i] > 0.93f)
				continue;
			float sl = (r[i + 1] - r[i - 1]) / du;
			if (fabsf(sl) > 0.7f)
				continue;
			int dir = 0;
			float sr = (r[i + 4] - r[i + 2]) / du, sL = (r[i - 2] - r[i - 4]) / du;
			if (sr > 2.2f)
				dir = 1; /* the riser drops away to the right */
			else if (sL < -2.2f)
				dir = -1;
			if (!dir)
				continue;
			s->ledge_u[s->nledge] = i / (float)(RN - 1);
			s->ledge_l[s->nledge] = l;
			s->ledge_d[s->nledge] = dir;
			s->nledge++;
			i += 6;
		}
	}
}

static void build_folds(st_t *s)
{
	s->nfold = 0;
	for (int l = 1; l < NL; l++) {
		const peak_t *P = peaks(l);
		for (int k = 0; k < NPK[l]; k++) {
			const peak_t *pk = &P[k];
			float h = pk->foot - pk->top;
			if (h < 0.1f)
				continue;
			for (int f = 0; f < 3 && s->nfold < MAX_FOLD; f++) {
				peak_t q = *pk;
				float side = (f == 1) ? 1.0f : -1.0f;
				float sc = f == 2 ? 0.28f : 0.55f;
				q.c = pk->c + side * (f == 2 ? 0.45f : 0.3f) * (side > 0 ? pk->wr : pk->wl);
				q.wl = pk->wl * sc;
				q.wr = pk->wr * sc;
				q.top = pk->top + h * (f == 2 ? 0.3f : 0.14f + 0.06f * f);
				q.pw = pk->pw * 1.1f;
				int fi = s->nfold++;
				s->fold_l[fi] = l;
				for (int i = 0; i < FOLD_N; i++) {
					float u = q.c - q.wl + (q.wl + q.wr) * i / (FOLD_N - 1);
					float y = peak_y(&q, u) + 0.004f * us_noise2(u * 60.0f, k * 3.0f + f);
					float dy = y - ridge_at(s, l, u);
					int vis = u > 0 && u < 1 && dy > 0.008f && y < occ_at(s, l, u) - 0.003f && dy < FADE[l] * 1.4f;
					s->fold_u[fi][i] = u;
					s->fold_y[fi][i] = y;
					s->fold_k[fi][i] = vis ? expf(-dy / (FADE[l] * 0.9f)) : 0.0f;
				}
			}
		}
	}
}

/* river centreline: a winding path from the plunge pool toward the viewer */
static void build_river(st_t *s)
{
	static const float K[][3] = {{U_FALL, Y_POOL, 0.006f}, {0.635f, 0.765f, 0.009f}, {0.53f, 0.79f, 0.014f},
				     {0.45f, 0.83f, 0.022f},   {0.50f, 0.89f, 0.036f},  {0.60f, 0.95f, 0.055f},
				     {0.58f, 1.06f, 0.08f}};
	int nk = 7;
	for (int i = 0; i < NRIV; i++) {
		float f = i / (float)(NRIV - 1) * (nk - 1);
		int k = (int)f;
		if (k >= nk - 1)
			k = nk - 2;
		float t = f - k;
		/* Catmull-Rom */
		int k0 = k > 0 ? k - 1 : 0, k3 = k + 2 < nk ? k + 2 : nk - 1;
		for (int d = 0; d < 3; d++) {
			float p0 = K[k0][d], p1 = K[k][d], p2 = K[k + 1][d], p3 = K[k3][d];
			s->riv[i * 3 + d] = 0.5f * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t +
						    (-p0 + 3 * p1 - 3 * p2 + p3) * t * t * t);
		}
	}
}

static void river_at(const st_t *s, float t, float *u, float *y, float *hw)
{
	float f = us_sat(t) * (NRIV - 1);
	int i = (int)f;
	if (i >= NRIV - 1)
		i = NRIV - 2;
	float k = f - i;
	*u = us_lerp(s->riv[i * 3], s->riv[i * 3 + 3], k);
	*y = us_lerp(s->riv[i * 3 + 1], s->riv[i * 3 + 4], k);
	*hw = us_lerp(s->riv[i * 3 + 2], s->riv[i * 3 + 5], k);
}

/* the static wash: which range shows where, how strongly, textured with hemp-fibre streaks */
static void build_grid(st_t *s, int gw, int gh, float A, int crisp)
{
	s->gw = gw;
	s->gh = gh;
	s->gA = A;
	for (int gx = 0; gx < gw; gx++) {
		float u = (gx + 0.5f) / gw, x = u * A;
		float r[NL];
		for (int l = 0; l < NL; l++)
			r[l] = ridge_at(s, l, u);
		/* river: nearest centreline distance per row is found below */
		for (int gy = 0; gy < gh; gy++) {
			float y = (gy + 0.5f) / gh;
			int i = gy * gw + gx;
			int L = -1;
			for (int l = NL - 1; l >= 0; l--)
				if (y >= r[l]) {
					L = l;
					break;
				}
			s->water[i] = 0;
			s->face[i] = 0;
			s->snow[i] = 0;
			if (L < 0) {
				s->lay[i] = 255;
				s->st[i] = 0;
				continue;
			}
			float dy = y - r[L];
			/* streaks run down the flanks: low frequency vertically, high across */
			float tex = 0.62f + 0.55f * us_fbm2(x * 34.0f + L * 13.0f, y * 5.5f + L * 3.0f, 3);
			tex += 0.25f * us_noise2(x * 9.0f + L, y * 14.0f);
			tex = us_clampf(tex, 0.15f, 1.3f);
			float prof = expf(-dy / FADE[L]) * (0.62f + 0.38f * expf(-dy / 0.018f));
			/* faces turned away from the light (to the right of each crest) hold more ink */
			float sl = ridge_at(s, L, u + 0.004f) - ridge_at(s, L, u - 0.004f);
			prof *= 0.85f + 0.3f * us_clampf(sl * 40.0f, -1.0f, 1.0f);
			if (crisp) /* pixel: flatter shapes, the steps do the shading */
				tex = 0.75f + 0.35f * (tex - 0.62f);
			s->st[i] = LV[L] * prof * tex;
			s->lay[i] = (uint8_t)L;
			if (L < 3) {
				float sn = us_smooth(0.035f, 0.004f, dy) * us_smooth(0.45f, 0.75f, tex + 0.15f * us_noise2(x * 60.0f, y * 60.0f));
				s->snow[i] = sn * (L == 0 ? 0.8f : 1.0f);
			}
			/* the cliff the waterfall falls down: a solid, streaked rock face from the lip to the pool,
			 * with the wet channel itself cut darker so the water reads against it */
			if (L == 2) {
				float d = fabsf(x - U_FALL * A);
				float lip = ridge_at(s, 2, U_FALL);
				float fw = 0.035f + 0.022f * us_noise2(y * 14.0f, 3.0f) + 0.012f * us_noise2(y * 40.0f, 9.0f) +
					   0.02f * us_sat((Y_POOL - y) / 0.25f);
				if (d < fw + 0.02f && y < Y_POOL + 0.012f) {
					float face = us_smooth(fw + 0.02f, fw - 0.01f, d) * us_smooth(Y_POOL + 0.012f, Y_POOL - 0.02f, y);
					float streak = 0.7f + 0.45f * us_noise2(x * 90.0f, y * 6.0f);
					float fv = LV[2] * (0.75f + 0.25f * expf(-dy / 0.05f)) * streak;
					if (fv * face > s->st[i])
						s->st[i] = us_lerp(s->st[i], fv, face);
					if (face > 0.5f)
						s->face[i] = 1;
				}
				if (d < 0.013f && y > lip - 0.01f && y < Y_POOL + 0.01f) {
					s->st[i] *= 0.2f + 0.8f * us_smooth(0.005f, 0.013f, d);
					if (d < 0.008f)
						s->face[i] = 2;
				}
			}
		}
	}
	/* river coverage */
	for (int k = 0; k < NRIV * 4; k++) {
		float t = k / (float)(NRIV * 4 - 1), u, y, hw;
		river_at(s, t, &u, &y, &hw);
		int gy = (int)(y * gh);
		if (gy < 0 || gy >= gh)
			continue;
		float x = u * A;
		int gx0 = (int)((x - hw) / A * gw), gx1 = (int)((x + hw) / A * gw);
		for (int gx = gx0; gx <= gx1; gx++) {
			if (gx < 0 || gx >= gw)
				continue;
			float xx = (gx + 0.5f) / gw * A;
			float e = 1.0f - fabsf(xx - x) / (hw + 1e-4f);
			int i = gy * gw + gx;
			int wv = (int)(255 * us_sat(e * 3.0f));
			if (s->lay[i] == 3 && y < ridge_at(s, 3, (gx + 0.5f) / gw) + 0.005f)
				continue;
			if (wv > s->water[i])
				s->water[i] = (uint8_t)wv;
		}
	}
}

/* ------------------------------------------------------------------ pines */

static void build_pine(pine_t *p, us_rng *r, float lean, int big)
{
	p->nseg = 0;
	p->npad = 0;
	/* gnarled trunk: bends left and right, leaning out */
	float x = 0, y = 0, ang = -US_PI / 2 + lean;
	int n = big ? 9 : 6;
	float step = 1.0f / n;
	float tx[12], ty[12];
	tx[0] = x;
	ty[0] = y;
	for (int i = 1; i <= n; i++) {
		ang += us_randr(r, -0.35f, 0.35f) + (big ? 0.06f * lean : 0.0f);
		x += cosf(ang) * step;
		y += sinf(ang) * step;
		tx[i] = x;
		ty[i] = y;
		if (p->nseg < PINE_SEG) {
			float *sg = &p->seg[p->nseg++ * 4];
			sg[0] = tx[i - 1];
			sg[1] = ty[i - 1];
			sg[2] = x;
			sg[3] = y;
		}
	}
	/* branches from the upper trunk, each ending in a flat needle pad */
	for (int i = n / 3; i <= n; i++) {
		if (i < n && us_rand(r) < 0.35f)
			continue;
		float side = (i & 1) ? 1.0f : -1.0f;
		if (big && us_rand(r) < 0.6f)
			side = lean > 0 ? 1.0f : -1.0f;
		float bl = us_randr(r, 0.18f, 0.42f) * (i == n ? 0.5f : 1.0f);
		float bx = tx[i], by = ty[i];
		float a = side > 0 ? us_randr(r, -0.5f, 0.1f) : US_PI + us_randr(r, -0.1f, 0.5f);
		float ex = bx + cosf(a) * bl, ey = by + sinf(a) * bl * 0.6f;
		float mx = (bx + ex) * 0.5f, my = (by + ey) * 0.5f + bl * 0.08f;
		if (p->nseg + 2 <= PINE_SEG) {
			float *sg = &p->seg[p->nseg++ * 4];
			sg[0] = bx; sg[1] = by; sg[2] = mx; sg[3] = my;
			sg = &p->seg[p->nseg++ * 4];
			sg[0] = mx; sg[1] = my; sg[2] = ex; sg[3] = ey;
		}
		if (p->npad < PINE_PAD) {
			float *pd = &p->pad[p->npad++ * 3];
			pd[0] = ex;
			pd[1] = ey;
			pd[2] = us_randr(r, 0.14f, 0.22f) * (big ? 1.0f : 1.15f);
		}
	}
}

/* one flat pine pad: a fan of needle strokes radiating up and out (ink) or stacked discs (pixel) */
static void draw_pad(us_canvas *c, float x, float y, float rr, float v, uint8_t m, int seed, float sw)
{
	if (c->crisp) {
		us_disc(c, x, y - rr * 0.1f, rr * 0.55f, v, m);
		us_disc(c, x - rr * 0.55f, y, rr * 0.38f, v, m);
		us_disc(c, x + rr * 0.55f, y, rr * 0.38f, v, m);
		us_line(c, x - rr * 0.9f, y + rr * 0.25f, x + rr * 0.9f, y + rr * 0.25f, 0.001f, v * 1.25f, m);
		return;
	}
	int n = 13;
	for (int k = 0; k < n; k++) {
		float a = US_PI + US_PI * (k + 0.5f) / n; /* upper half fan */
		float l = rr * (0.75f + 0.35f * hash1(k, (float)seed));
		float ex = x + cosf(a) * l * 1.35f + sw, ey = y + sinf(a) * l * 0.55f;
		wline(c, x, y + rr * 0.12f, ex, ey, 0.0011f, v * (0.75f + 0.25f * hash1(k + 7, (float)seed)), m);
	}
	wline(c, x - rr * 1.3f, y + rr * 0.12f, x + rr * 1.3f, y + rr * 0.12f, 0.0012f, v * 0.9f, m);
}

/* lean: the gust's bow (the tree bends from the root, more toward the crown); flut: the ripple's flutter of the pads */
static void draw_pine(us_canvas *c, const pine_t *p, float A, float v, float lean, float flut, float t, float winter, float mistk,
		      int seed)
{
	float rx = p->u * A, ry = p->y, sc = p->sc, fl = p->flip;
	float tw = c->crisp ? 0.0f : 0.0026f * sc / 0.2f;
	float lk = 0.22f * lean * sc; /* sideways shift per unit of height above the root */
	for (int i = 0; i < p->nseg; i++) {
		const float *sg = &p->seg[i * 4];
		float w = i < 9 ? tw * (1.0f - 0.07f * i) : tw * 0.45f;
		float x0 = rx + fl * sg[0] * sc - lk * sg[1] * fabsf(sg[1]), x1 = rx + fl * sg[2] * sc - lk * sg[3] * fabsf(sg[3]);
		if (c->crisp)
			us_line(c, x0, ry + sg[1] * sc, x1, ry + sg[3] * sc, i < 4 ? 0.006f : 0.001f, v * 0.8f * mistk, US_MAT_STEM);
		else
			wline(c, x0, ry + sg[1] * sc, x1, ry + sg[3] * sc, w < 0.0011f ? 0.0011f : w, v * 0.85f * mistk, US_MAT_STEM);
	}
	for (int i = 0; i < p->npad; i++) {
		const float *pd = &p->pad[i * 3];
		float sw = flut * 0.012f * sinf(t * 5.0f + i * 1.7f) * sc / 0.2f;
		float px = rx + fl * pd[0] * sc - lk * pd[1] * fabsf(pd[1]) + sw, py = ry + pd[1] * sc;
		draw_pad(c, px, py, pd[2] * sc, us_sat(v * mistk * (1.0f + 0.35f * flut)), US_MAT_LEAF, seed * 31 + i, sw * 0.5f);
		if (winter > 0.05f) /* snow resting on the pads */
			stroke(c, px - pd[2] * sc * 0.9f, py - pd[2] * sc * 0.18f, px + pd[2] * sc * 0.9f, py - pd[2] * sc * 0.18f, 0.0016f,
			       winter * 0.75f * mistk, US_MAT_ACCENT);
	}
}

/* ------------------------------------------------------------------ cranes */

static void draw_crane_fly(us_canvas *c, float x, float y, float sz, float ph, float dir, float v, float mistk)
{
	v *= mistk;
	if (v < 0.02f)
		return;
	int cr = c->crisp;
	float wi = cr ? 0.001f : 0.0012f;
	/* body: a slim lens along the flight line; neck straight forward, legs trailing straight back */
	float hx = x + dir * sz * 0.3f, hy = y - sz * 0.01f;
	float tx = x - dir * sz * 0.28f, ty = y + sz * 0.01f;
	petal(c, tx, ty, atan2f(hy - ty, hx - tx), sz * 0.58f, sz * 0.07f, v, US_MAT_ACCENT);
	float nx = hx + dir * sz * 0.42f, ny = hy - sz * 0.02f;
	stroke(c, hx, hy, nx, ny, wi, v, US_MAT_ACCENT);
	stroke(c, nx, ny, nx + dir * sz * 0.1f, ny + sz * 0.015f, wi, v * 0.8f, US_MAT_ACCENT); /* bill */
	us_point(c, nx, ny - sz * 0.005f, cr ? 0.003f : 0.0019f, v, US_MAT_BLOOM);               /* red crown */
	stroke(c, tx, ty, tx - dir * sz * 0.5f, ty + sz * 0.05f, wi, v * 0.7f, US_MAT_STEM);     /* legs */
	/* wings, seen three-quarter: the near wing sweeps from high over the back down through the beat, the far
	 * wing shows below/behind; gliding (mid-beat) they spread as a shallow V. Black primaries at the tips. */
	float sx = x + dir * sz * 0.05f, sy = y - sz * 0.01f;
	float fl = sinf(ph);
	for (int k = 1; k >= 0; k--) {
		float span = sz * (k ? 0.7f : 1.0f);
		/* angle measured from "straight back" (0) upward (+) */
		float th = k ? -0.15f - 0.35f * fl : 0.55f + 0.75f * fl;
		float bx = -dir * cosf(th), by = -sinf(th);
		float a = atan2f(by, bx);
		float wv = v * (k ? 0.6f : 1.0f);
		petal(c, sx, sy, a, span * 0.7f, sz * 0.12f, wv, US_MAT_ACCENT);
		float mx = sx + bx * span * 0.64f, my = sy + by * span * 0.64f;
		petal(c, mx, my, a, span * 0.38f, sz * 0.075f, wv * (cr ? 0.55f : 0.6f), US_MAT_ACCENT);
	}
}

static void draw_crane_stand(us_canvas *c, float x, float y, float sz, float ph, float dir, float v, float mistk, float bow)
{
	v *= mistk;
	if (v < 0.02f)
		return;
	int cr = c->crisp;
	float wi = cr ? 0.001f : 0.0012f;
	/* legs */
	float by = y - sz * 0.5f;
	stroke(c, x - sz * 0.05f, y, x - sz * 0.02f, by, wi, v * 0.6f, US_MAT_STEM);
	stroke(c, x + sz * 0.06f, y, x + sz * 0.02f, by, wi, v * 0.6f, US_MAT_STEM);
	/* body: an egg leaning forward, the black tail bustle behind */
	float bx = x, bcy = by - sz * 0.12f;
	if (cr) {
		us_disc(c, bx, bcy, sz * 0.14f, v, US_MAT_ACCENT);
		us_disc(c, bx - dir * sz * 0.12f, bcy + sz * 0.02f, sz * 0.09f, v * 0.85f, US_MAT_ACCENT);
	} else {
		float pts[14];
		for (int k = 0; k < 7; k++) {
			float a = US_TAU * k / 6.0f;
			pts[2 * k] = bx + dir * cosf(a) * sz * 0.2f;
			pts[2 * k + 1] = bcy + sinf(a) * sz * 0.1f - dir * cosf(a) * sz * 0.03f * dir;
		}
		wpoly(c, pts, 7, 0.0013f, v, US_MAT_ACCENT);
		wline(c, bx - dir * sz * 0.18f, bcy, bx - dir * sz * 0.3f, bcy + sz * 0.05f, 0.0014f, v * 0.5f, US_MAT_STEM);
	}
	/* neck: an S up to the head; bows to preen */
	float nx0 = bx + dir * sz * 0.16f, ny0 = bcy - sz * 0.04f;
	float hx = nx0 + dir * sz * (0.08f + 0.18f * bow), hy = ny0 - sz * (0.42f - 0.32f * bow);
	float mx = nx0 + dir * sz * 0.02f, my = (ny0 + hy) * 0.5f;
	stroke(c, nx0, ny0, mx, my, wi, v, US_MAT_ACCENT);
	stroke(c, mx, my, hx, hy, wi, v, US_MAT_ACCENT);
	stroke(c, hx, hy, hx + dir * sz * 0.12f, hy + sz * 0.02f + sz * 0.06f * bow, wi, v * 0.8f, US_MAT_ACCENT);
	us_point(c, hx, hy - sz * 0.01f, cr ? 0.003f : 0.0018f, v, US_MAT_BLOOM);
	(void)ph;
}

/* ------------------------------------------------------------------ particles */

static part_t *spawn(st_t *s)
{
	part_t *p = &s->pt[s->pt_i];
	s->pt_i = (s->pt_i + 1) % MAX_PART;
	memset(p, 0, sizeof(*p));
	return p;
}

static void puff(st_t *s, float x, float y, float r, float amp)
{
	puff_t *p = &s->pf[s->pf_i];
	s->pf_i = (s->pf_i + 1) % MAX_PUFF;
	p->x = x;
	p->y = y;
	p->r = r;
	p->life = 1.0f;
	p->amp = amp;
}

/* ------------------------------------------------------------------ create */

static void place_crane_stand(st_t *s, crane_t *k)
{
	us_rng *r = &s->rng;
	float t = us_randr(r, 0.42f, 0.62f), u, y, hw;
	river_at(s, t, &u, &y, &hw);
	float side = us_rand(r) < 0.6f ? -1.0f : 1.0f;
	k->x = u + side * hw * us_randr(r, 0.4f, 0.85f) / 1.78f;
	k->y = y + us_randr(r, -0.004f, 0.006f);
}

static void *create(uint32_t seed)
{
	st_t *s = calloc(1, sizeof(st_t));
	if (!s)
		return NULL;
	us_rng_seed(&s->rng, seed ^ 0x5A11E7u);
	us_rng *r = &s->rng;
	float jit = (seed % 97) * 0.37f;
	build_ridges(s, jit);
	build_folds(s);
	build_ledges(s);
	build_river(s);

	/* texture strokes down the flanks of the three farther-but-one ranges */
	s->ncun = 0;
	for (int i = 0; i < MAX_CUN; i++) {
		cun_t *k = &s->cun[s->ncun];
		int l = 1 + (int)(us_rand(r) * 3) % 3;
		k->l = l;
		k->u = us_rand(r);
		if (l == 3 && ridge_at(s, 3, k->u) > 0.9f) { /* the near ground: only the cliffs carry strokes */
			continue;
		}
		k->len = us_randr(r, 0.025f, 0.07f) * (l == 1 ? 0.8f : 1.0f);
		k->bend = us_randr(r, -0.4f, 0.4f);
		k->v = us_randr(r, 0.5f, 1.0f);
		s->ncun++;
	}
	/* moss dots and far pines on the crests */
	s->ndot = 0;
	for (int i = 0; i < MAX_DOT; i++) {
		dot_t *d = &s->dot[s->ndot];
		d->l = 1 + (int)(us_rand(r) * 3) % 3;
		d->u = us_rand(r);
		if (d->l == 3 && ridge_at(s, 3, d->u) > 0.9f)
			continue;
		d->dy = us_randr(r, 0.001f, 0.012f) * (us_rand(r) < 0.3f ? 3.0f : 1.0f);
		d->r = us_randr(r, 0.0012f, 0.0026f) * (d->l == 1 ? 0.8f : 1.0f);
		s->ndot++;
	}
	s->nfp = 0;
	for (int i = 0; i < MAX_FARPINE; i++) {
		fpine_t *f = &s->fp[s->nfp];
		f->l = us_rand(r) < 0.55f ? 1 : 2;
		f->u = us_rand(r);
		f->h = us_randr(r, 0.011f, 0.02f) * (f->l == 1 ? 0.8f : 1.1f);
		/* only on high ground (tops and shoulders) */
		if (ridge_at(s, f->l, f->u) > (f->l == 1 ? 0.5f : 0.62f))
			continue;
		if (f->l == 2 && fabsf(f->u - U_PAV) < 0.02f)
			continue;
		s->nfp++;
	}
	/* pines: the old pine on the near cliff, one on the wooded spur, one at the fall's lip, one on the near cliff */
	build_pine(&s->pine[0], r, 0.75f, 1);
	s->pine[0].u = 0.105f;
	s->pine[0].y = ridge_at(s, 3, 0.105f) + 0.012f;
	s->pine[0].sc = 0.2f;
	s->pine[0].flip = 1.0f;
	build_pine(&s->pine[1], r, -0.15f, 0);
	s->pine[1].u = U_PAV - 0.024f;
	s->pine[1].y = ridge_at(s, 2, U_PAV - 0.024f) + 0.006f;
	s->pine[1].sc = 0.075f;
	s->pine[1].flip = -1.0f;
	build_pine(&s->pine[2], r, 0.3f, 0);
	s->pine[2].u = U_FALL - 0.018f;
	s->pine[2].y = ridge_at(s, 2, U_FALL - 0.018f) + 0.004f;
	s->pine[2].sc = 0.06f;
	s->pine[2].flip = -1.0f;
	build_pine(&s->pine[3], r, -0.4f, 0);
	s->pine[3].u = 0.19f;
	s->pine[3].y = ridge_at(s, 3, 0.19f) + 0.01f;
	s->pine[3].sc = 0.09f;
	s->pine[3].flip = 1.0f;

	/* bamboo on the right bank */
	s->nbb = 0;
	for (int i = 0; i < MAX_BAMBOO; i++) {
		bamboo_t *b = &s->bb[s->nbb++];
		b->u = 0.83f + 0.16f * (i + us_randr(r, -0.3f, 0.3f)) / MAX_BAMBOO;
		b->h = us_randr(r, 0.26f, 0.48f) * (i & 1 ? 0.85f : 1.0f);
		b->lean = us_randr(r, -0.12f, 0.06f);
		b->ph = us_rand(r) * US_TAU;
		b->nodes = 6 + (int)(us_rand(r) * 4);
	}
	/* river ripple marks, each tied to a band */
	for (int i = 0; i < MAX_RIP; i++) {
		rip_t *p = &s->rp[i];
		p->t = us_rand(r);
		p->s = us_randr(r, -0.75f, 0.75f);
		p->len = us_randr(r, 0.3f, 0.7f);
		p->ph = us_rand(r);
		p->band = 0;
	}
	for (int i = 0; i < MAX_STAR; i++) {
		s->star[3 * i] = us_rand(r);
		s->star[3 * i + 1] = us_randr(r, 0.01f, 0.45f);
		s->star[3 * i + 2] = us_randr(r, 0.2f, 1.0f);
	}
	/* cranes: some standing in the shallows, the rest off-screen */
	for (int i = 0; i < MAX_CRANE; i++) {
		crane_t *k = &s->cr[i];
		k->state = 0;
		k->ph = us_rand(r) * US_TAU;
		k->sc = us_randr(r, 0.9f, 1.1f);
	}
	/* fireflies + glow-worms: each keeps to its own patch of the valley floor, the spur and the shallows */
	for (int i = 0; i < NFLY; i++) {
		s->fly_u[i] = us_randr(r, 0.47f, 0.76f);
		s->fly_y[i] = us_randr(r, 0.66f, 0.86f);
		if (i < 8) { /* a knot of them round the spur's grove */
			s->fly_u[i] = U_PAV + us_randr(r, -0.04f, 0.05f);
			s->fly_y[i] = us_randr(r, 0.6f, 0.7f);
		}
		s->fly_ph[i] = us_rand(r) * 100.0f;
	}
	/* reeds on both near banks of the river */
	for (int i = 0; i < NREED; i++) {
		s->reed_t[i] = us_randr(r, 0.45f, 1.0f);
		s->reed_s[i] = (i & 1 ? 1.0f : -1.0f) * us_randr(r, 1.02f, 1.5f);
		s->reed_h[i] = us_randr(r, 0.5f, 1.0f);
	}
	s->land_t = 4.0f;
	s->cross_t = 6.0f;
	s->kage = s->snare_age = 9.0f;
	for (int k = 0; k < 2; k++)
		s->gf_age[k] = s->sf_age[k] = 9.0f;
	return s;
}

static void destroy(void *p) { free(p); }

/* one wash row expanded (linearly) to canvas width into cache slot `slot` */
static void expand_row(st_t *s, int g, int slot, int gw, int W)
{
	const float *rv = s->fv + g * gw, *rq = s->fq + g * gw;
	const uint8_t *rm = s->fm + g * gw;
	float *ov = s->hv[slot], *oq = s->hq[slot];
	uint8_t *om = s->hm[slot];
	for (int px = 0; px < W; px++) {
		float tx = s->ctx_[px];
		int a0 = s->cx0[px], a1 = s->cx1[px];
		ov[px] = 255.0f * (rv[a0] + (rv[a1] - rv[a0]) * tx);
		oq[px] = 255.0f * (rq[a0] + (rq[a1] - rq[a0]) * tx);
		om[px] = rm[tx < 0.5f ? a0 : a1];
	}
	s->hrow[slot] = g;
}

/* ------------------------------------------------------------------ lush */

/* the lit upper rim of a round leaf mass: little scallops (leaves) that flicker with the shimmer */
static void crown_rim(st_t *s, us_canvas *c, float cx, float cy, float r, float v, uint8_t m, int seed)
{
	enum { NSC = 11 };
	float pl[2 * NSC];
	float fk = 0.12f * s->fshm;
	for (int k = 0; k < NSC; k++) {
		float an = US_PI * (1.08f + 0.84f * k / (NSC - 1));
		float rk = r * (1.0f + ((k & 1) ? 0.08f + fk * sinf(s->t * 8.0f + k + seed * 1.7f) : -0.03f));
		pl[2 * k] = cx + cosf(an) * rk;
		pl[2 * k + 1] = cy + sinf(an) * rk;
	}
	if (c->crisp)
		us_polyline(c, pl, NSC, 0.001f, v, m);
	else
		wpoly(c, pl, NSC, 0.001f, v, m);
}

/* a leafy mass: lobes in a dome, dark-filled (Ink) / solid (Pixel), the lobes' tops rimmed with light. lean shifts
 * the top lobes downwind (more the higher they sit). */
static void leaf_mass(st_t *s, us_canvas *c, float gx, float gy, float R, float lean, float fillv, float rimv, uint8_t m,
		      uint8_t rm, int seed, int nb)
{
	float cx[7], cy[7], cr[7];
	if (nb > 7)
		nb = 7;
	for (int b = 0; b < nb; b++) {
		float f = (b + 0.5f) / nb - 0.5f;
		float hb = 1.0f - 2.2f * f * f; /* taller in the middle */
		float hh = 0.35f + 0.85f * hb * hash1(seed * 7 + b, 21.0f) + 0.25f;
		cr[b] = R * (0.5f + 0.35f * hash1(seed * 7 + b, 23.0f)) * (0.8f + 0.3f * hb);
		cx[b] = gx + f * R * 2.4f + lean * R * hh * hh;
		cy[b] = gy - R * hh;
	}
	for (int b = 0; b < nb; b++)
		fill_disc(c, cx[b], cy[b], cr[b], fillv, m);
	fill_disc(c, gx + lean * R * 0.1f, gy - R * 0.25f, R * 1.0f, fillv, m);
	for (int b = 0; b < nb; b++)
		crown_rim(s, c, cx[b], cy[b], cr[b], rimv, rm, seed * 7 + b);
}

/* the season's leaf colour for a crown (h picks between neighbours) */
static uint8_t leaf_m(float autumn, float winter, float h, int broad)
{
	if (winter > 0.6f)
		return US_MAT_STEM;
	if (broad && autumn > 0.5f && h < 0.6f)
		return US_MAT_BLOOM; /* maples turn */
	if (broad && autumn > 0.35f && h < 0.3f)
		return US_MAT_EARTH;
	return US_MAT_LEAF;
}

/* forest crowns along range L's crest: groves of pines (stacked tiers) and round broadleaf masses */
static void forest(st_t *s, us_canvas *c, int L, float A, float dens, float G, float lgL, float winter, float autumn,
		   float summer)
{
	int crisp = c->crisp;
	int n = (int)((L == 1 ? 150 : 120) * (0.45f + 0.75f * dens));
	float sc = L == 1 ? 0.62f : 1.0f;
	(void)G;
	for (int i = 0; i < n; i++) {
		float h0 = hash1(i, 31.0f + L), h1 = hash1(i, 37.0f + L), h2 = hash1(i, 41.0f + L), h3 = hash1(i, 43.0f + L);
		float u = (i + 0.1f + 0.8f * h0) / n;
		if (fabsf(u - U_FALL) < 0.03f || u < 0.01f || u > 0.99f)
			continue;
		/* groves with clearings between them */
		if (us_noise2(u * 11.0f, L * 3.7f + 1.0f) < -0.35f + 0.3f * (1.0f - dens))
			continue;
		float ry = ridge_at(s, L, u);
		if (ry > 0.93f || ry > occ_at(s, L, u) - 0.01f * sc)
			continue;
		float sl = (ridge_at(s, L, u + 0.004f) - ridge_at(s, L, u - 0.004f)) / 0.008f;
		if (fabsf(sl) > 5.0f) /* sheer rock: no foothold */
			continue;
		float x = u * A, y = ry + (0.004f + 0.004f * h3 + 0.002f * fabsf(sl)) * sc; /* on a slope it roots a little lower */
		float H = (0.017f + 0.022f * h1) * sc * (1.0f - 0.25f * us_smooth(0.45f, 0.25f, ry));
		float ma = mist_at(s, x, y - H * 0.5f, A), mk = 1.0f - 0.85f * ma;
		float lean = 3.2f * gust_at(s, x) + 1.0f * flut_at(s, x, i * 0.37f);
		int broad = h2 > 0.55f;
		uint8_t m = leaf_m(autumn, winter, h3, broad);
		float fillv = crisp ? STEP1 * (L == 2 ? 1.0f : 0.8f) + 0.12f * ma : 0.022f + 0.012f * L + 0.24f * ma;
		float rimv = crisp ? STEP2 * (0.8f + 0.2f * L) * mk : (0.42f + 0.1f * L) * lgL * mk * (1.0f + 0.15f * summer + 0.2f * s->fshm);
		uint8_t rm = winter > 0.5f ? US_MAT_ACCENT : m;
		if (broad) {
			stroke(c, x, y, x + lean * H * 0.1f, y - H * 0.35f, 0.0011f, rimv * 0.7f, US_MAT_STEM);
			leaf_mass(s, c, x, y - H * 0.25f, H * 0.5f, lean * 1.2f, fillv, rimv, m, rm, i + L * 400, 3 + (int)(2 * h0));
		} else {
			/* a pine: three tiers, each a triangle, the top one swinging furthest */
			float rim[2 * 7];
			for (int k = 0; k < 3; k++) {
				float yb = y - H * (0.12f + 0.27f * k), yt = yb - H * 0.5f;
				float wv = H * (0.34f - 0.08f * k);
				float fb = (y - yb) / H, ft = (y - yt) / H;
				float xb = x + lean * H * fb * fb, xt = x + lean * H * ft * ft;
				fill_tri(c, xb - wv, yb, xb + wv, yb, xt, yt, fillv, m);
				rim[0] = xb - wv, rim[1] = yb, rim[2] = xt, rim[3] = yt, rim[4] = xb + wv, rim[5] = yb;
				if (crisp)
					us_polyline(c, rim, 3, 0.001f, rimv, rm);
				else
					wpoly(c, rim, 3, 0.001f, rimv, rm);
			}
		}
	}
}

/* reeds standing in the shallows along both near banks of the river: they lean in the gust front and flutter */
static void reeds(st_t *s, us_canvas *c, float A, float dens, float G, float winter, float autumn)
{
	int n = (int)(NREED * (0.35f + 0.65f * dens));
	uint8_t m = winter > 0.6f ? US_MAT_STEM : (autumn > 0.5f ? US_MAT_EARTH : US_MAT_LEAF);
	for (int i = 0; i < n; i++) {
		float u, y, hw;
		river_at(s, s->reed_t[i], &u, &y, &hw);
		float x = u * A + s->reed_s[i] * hw;
		if (y > 1.0f || y > ridge_at(s, 3, x / A) - 0.002f)
			continue;
		float H = (0.012f + 0.05f * s->reed_t[i] * s->reed_t[i]) * s->reed_h[i];
		float mk = 1.0f - 0.7f * mist_at(s, x, y - H, A);
		float lean = 2.2f * gust_at(s, x) + 1.2f * flut_at(s, x, i * 0.9f) + 0.06f * sinf(s->t * 0.7f + i);
		float pts[8];
		for (int q = 0; q < 4; q++) {
			float f = q / 3.0f;
			pts[2 * q] = x + lean * H * f * f;
			pts[2 * q + 1] = y - H * f;
		}
		float v = (0.42f + 0.2f * s->reed_h[i]) * G * mk;
		if (c->crisp)
			us_polyline(c, pts, 4, 0.001f, v, m);
		else
			wpoly(c, pts, 4, 0.0011f, v, m);
		if (i % 3 == 0) /* a seed head on some */
			us_point(c, pts[6], pts[7], c->crisp ? 0.003f : 0.0018f, v * 1.1f, autumn > 0.4f ? US_MAT_BLOOM : US_MAT_EARTH);
		else if (!c->crisp) /* a blade arching off the stem */
			wline(c, pts[2], pts[3], pts[2] + (i & 1 ? 1 : -1) * H * 0.35f + lean * H * 0.3f, pts[3] - H * 0.25f, 0.001f, v * 0.8f, m);
	}
}

/* scrub along the near cliffs' crests: rounded bushes, dark with a lit scalloped top */
static void scrub(st_t *s, us_canvas *c, float A, float dens, float G, float winter, float autumn)
{
	int n = (int)(22 + 22 * dens);
	float fillv = c->crisp ? STEP1 : 0.03f;
	float rimv = c->crisp ? STEP2 * 0.9f : 0.42f * G;
	for (int i = 0; i < n; i++) {
		float h0 = hash1(i, 51.0f), h1 = hash1(i, 53.0f), h2 = hash1(i, 57.0f);
		float u = (i + 0.2f + 0.6f * h0) / n;
		float ry = ridge_at(s, 3, u);
		if (ry > 0.985f || ry < 0.36f)
			continue;
		float sl = (ridge_at(s, 3, u + 0.004f) - ridge_at(s, 3, u - 0.004f)) / 0.008f;
		if (fabsf(sl) > 1.8f) /* the cliff faces stay bare rock */
			continue;
		float R = (0.013f + 0.016f * h1) * (1.0f - 0.25f * winter);
		float x = u * A, y = ry + 0.006f + R * 0.35f * fabsf(sl);
		uint8_t m = leaf_m(autumn, winter, h2, 1);
		float lean = 2.6f * gust_at(s, x) + 1.2f * flut_at(s, x, i * 1.1f);
		leaf_mass(s, c, x, y, R, lean, fillv, rimv, m, winter > 0.5f ? US_MAT_ACCENT : m, i + 800, 4 + (int)(3 * h2));
	}
}

/* the foreground: big bushes and fern fronds along the bottom edge, leaving the river's mouth open */
static void understorey(st_t *s, us_canvas *c, float A, float dens, float G, float winter, float autumn)
{
	int crisp = c->crisp;
	int nb = (int)(7 + 7 * dens);
	float fillv = crisp ? STEP1 : 0.02f;
	float rimv = crisp ? STEP2 : 0.5f * G;
	float ru, ry, rhw;
	river_at(s, 1.0f, &ru, &ry, &rhw);
	float rx0 = ru * A - rhw * 1.5f, rx1 = ru * A + rhw * 1.5f;
	for (int i = 0; i < nb; i++) {
		float h0 = hash1(i, 61.0f), h1 = hash1(i, 63.0f), h2 = hash1(i, 67.0f);
		float x = (i + 0.2f + 0.6f * h0) / nb * A;
		if (x > rx0 - 0.02f && x < rx1 + 0.02f)
			continue;
		float R = (0.04f + 0.035f * h1) * (1.0f - 0.3f * winter);
		uint8_t m = leaf_m(autumn, winter, h2, 1);
		float lean = 2.2f * gust_at(s, x) + 1.2f * flut_at(s, x, i * 1.9f);
		leaf_mass(s, c, x, 1.03f, R, lean, fillv, rimv, m, winter > 0.5f ? US_MAT_ACCENT : m, i + 1200, 5 + (int)(2 * h2));
	}
	/* ferns: arching fronds with leaflets, the tips nodding in the gust and flickering with the ripple */
	if (winter > 0.85f)
		return;
	int nf = (int)(8 + 10 * dens);
	uint8_t fm = autumn > 0.55f ? US_MAT_EARTH : US_MAT_LEAF;
	for (int i = 0; i < nf; i++) {
		float h0 = hash1(i, 71.0f), h1 = hash1(i, 73.0f);
		float x0 = (i + 0.3f + 0.4f * h0) / nf * A;
		if (x0 > rx0 && x0 < rx1)
			continue;
		float L = (0.06f + 0.05f * h1) * (1.0f - 0.5f * winter);
		float lean = 2.8f * gust_at(s, x0) + 1.6f * flut_at(s, x0, i * 2.3f);
		for (int fr = 0; fr < 3; fr++) {
			float side = fr == 0 ? -1.0f : (fr == 1 ? 1.0f : 0.3f);
			float a0 = -US_PI * 0.5f + side * (0.45f + 0.2f * h0);
			float pts[2 * 9];
			float px = x0, py = 1.0f;
			for (int q = 0; q < 9; q++) {
				float f = q / 8.0f;
				float an = a0 + side * 1.1f * f * f + lean * f * f * 1.5f;
				if (q) {
					px += cosf(an) * L / 8.0f;
					py += sinf(an) * L / 8.0f;
				}
				pts[2 * q] = px;
				pts[2 * q + 1] = py;
				if (q > 0 && q < 8 && !crisp) { /* leaflets either side, shrinking toward the tip */
					float ll = L * 0.11f * (1.0f - 0.8f * f);
					float nx = -sinf(an), ny = cosf(an);
					wline(c, px, py, px + (nx + cosf(an) * 0.6f) * ll, py + (ny + sinf(an) * 0.6f) * ll, 0.001f, rimv * 0.75f, fm);
					wline(c, px, py, px + (-nx + cosf(an) * 0.6f) * ll, py + (-ny + sinf(an) * 0.6f) * ll, 0.001f, rimv * 0.75f, fm);
				}
			}
			if (crisp)
				us_polyline(c, pts, 9, 0.001f, rimv, fm);
			else
				wpoly(c, pts, 9, 0.0012f, rimv, fm);
		}
	}
}

/* fireflies and glow-worms over the valley floor and the spur: night and the low-mids light them, the flow
 * brightens them; each drifts about its own patch on the music clock and pulses on its own slow rhythm */
static void fireflies(st_t *s, us_canvas *c, float A, float dens, float dayk, float winter)
{
	float glow = us_sat((1.0f - dayk) * 0.7f + 0.6f * s->lm_env + 0.35f * s->ffl) * (1.0f - 0.85f * winter);
	if (glow < 0.03f)
		return;
	int n = (int)(NFLY * (0.4f + 0.6f * dens));
	for (int i = 0; i < n; i++) {
		float ph = s->fly_ph[i];
		float x = (s->fly_u[i] + 0.035f * us_noise2(ph, s->fdrift * 0.12f)) * A;
		float y = s->fly_y[i] + 0.02f * us_noise2(ph + 9.0f, s->fdrift * 0.1f);
		float p = 0.5f + 0.5f * sinf(s->t * (0.7f + 0.6f * hash1(i, 81.0f)) + ph);
		p = p * p * (3.0f - 2.0f * p);
		float mk = 1.0f - 0.5f * mist_at(s, x, y, A);
		float v = glow * (0.25f + 0.75f * p) * mk;
		if (v < 0.03f)
			continue;
		if (c->crisp) {
			us_point(c, x, y, 0.003f, us_sat(v * 1.2f), US_MAT_LIGHT);
		} else {
			us_disc(c, x, y, 0.0055f, v * 0.14f, US_MAT_LIGHT);
			us_disc(c, x, y, 0.0017f, us_sat(v), US_MAT_LIGHT);
		}
	}
}

/* ------------------------------------------------------------------ frame */

static void frame(void *sp, const us_ctx *ctx, us_canvas *c)
{
	st_t *s = sp;
	const us_audio *a = ctx->a;
	us_world *w = ctx->w;
	us_rng *r = &s->rng;
	float dt = ctx->dt, rdt = ctx->real_dt, A = ctx->aspect;
	float dens = ctx->p->density;
	float t = (float)ctx->t;
	int crisp = ctx->crisp;
	float spring = us_world_season_w(w, 0), summer = us_world_season_w(w, 1);
	float autumn = us_world_season_w(w, 2), winter = us_world_season_w(w, 3);
	float day = w->daylight;
	float dayk = us_smooth(0.05f, 0.6f, day);
	float kick = us_sat(a->kick), snare = us_sat(a->snare);
	/* the flow: the engine's springs (they idle near 0.06 in silence) */
	float gu = us_sat((a->gust - 0.06f) * 1.06f), ri = us_sat((a->ripple - 0.06f) * 1.06f);
	float shm = us_sat((a->shimmer - 0.06f) * 1.5f), fl = us_sat((a->flow - 0.06f) * 1.06f);
	s->t = t;
	s->fdrift = (float)fmod(a->drift, 10000.0);
	s->fgu = gu;
	s->fri = ri;
	s->fshm = shm;
	s->ffl = fl;
	s->fbow = 0.3f * gu * (0.75f + 0.25f * a->gust_dir);
	s->frat = 0.1f * ri;
	{
		/* the hit fronts: amplitude eases in over ~0.2 s and out over ~1.2 s while the front crosses */
		for (int k = 0; k < 2; k++) {
			s->gf_age[k] += rdt;
			s->gf_x[k] += s->gf_dir[k] * 1.5f * rdt;
			s->gf_amp[k] = s->gf_str[k] * 0.32f * us_smooth(0.0f, 0.2f, s->gf_age[k]) * us_smooth(2.0f, 0.5f, s->gf_age[k]);
			s->sf_age[k] += rdt;
			s->sf_x[k] += s->sf_dir[k] * 2.0f * rdt;
			s->sf_amp[k] = s->sf_str[k] * 0.3f * us_smooth(0.0f, 0.12f, s->sf_age[k]) * us_smooth(1.4f, 0.3f, s->sf_age[k]);
		}
	}

	/* ---- envelopes ---- */
	s->lvl = us_approach(s->lvl, us_sat(a->level), a->level > s->lvl ? 0.25f : 0.6f, rdt);
	s->warm = us_approach(s->warm, us_sat(0.6f * a->swell + 0.6f * s->lvl), 1.5f, rdt);
	s->sub_env = us_approach(s->sub_env, a->sub, a->sub > s->sub_env ? 0.12f : 0.4f, rdt);
	s->lm_env = us_approach(s->lm_env, a->lowmid, 0.6f, rdt);
	s->air_env = us_approach(s->air_env, a->air, 0.3f, rdt);
	s->drift = us_approach(s->drift, 0.6f * w->wind + 0.8f * a->width, 3.0f, rdt);
	for (int i = 0; i < US_NBANDS; i++) {
		float bv = a->bands[i];
		s->bandv[i] = us_approach(s->bandv[i], bv, bv > s->bandv[i] ? 0.15f : 0.4f, rdt);
	}
	s->kick_cool -= rdt;
	s->snare_cool -= rdt;
	/* gust: the fall swells and a bank of mist rolls out from its foot (both ride the spring, no jolt) */
	s->surge = gu;
	s->kage += rdt;
	/* a kick hit sends a wave of mist rolling out from the fall's foot: it swells in, spreads and thins */
	{
		float wt = s->flash * expf(-s->kage / 1.1f);
		s->billow_w = us_approach(s->billow_w, wt, 0.15f, rdt); /* continuous: a new hit only raises its target */
	}
	s->billow = gu + 0.9f * s->billow_w;
	if (a->kick_hit && s->kick_cool <= 0) {
		/* a hit only throws things: spray off the plunge pool and a billow of mist that then rolls out */
		s->flash = us_sat(0.4f * s->flash * expf(-s->kage / 1.1f) + 0.6f + 0.4f * kick); /* the wave's strength */
		int q = s->gf_age[0] > s->gf_age[1] ? 0 : 1;
		if (s->gf_age[q] >= 2.0f) { /* only a slot whose front has died away: none is ever cut off */
		s->gf_age[q] = 0.0f;
		s->gf_str[q] = 0.6f + 0.4f * kick;
		s->gf_dir[q] = a->gust_dir >= 0 ? 1.0f : -1.0f; /* the front rolls the way the wind leans */
		s->gf_x[q] = s->gf_dir[q] > 0 ? -0.3f : A + 0.3f;
		}
		s->kage = 0.0f;
		puff(s, U_FALL + us_randr(r, -0.01f, 0.01f), Y_POOL - 0.012f, 0.045f, 0.75f + 0.35f * kick);
		for (int k = 0; k < 22; k++) { /* spray thrown up and out */
			part_t *p = spawn(s);
			p->kind = 1;
			p->x = U_FALL * A + us_randr(r, -0.01f, 0.01f);
			p->y = Y_POOL - 0.004f;
			p->vx = us_randr(r, -0.15f, 0.15f);
			p->vy = us_randr(r, -0.18f, -0.05f);
			p->life = us_randr(r, 0.5f, 1.0f);
			p->mat = US_MAT_WATER;
		}
		s->kick_cool = 0.1f;
		if (a->sub > 0.5f) {
			s->ring_i = (s->ring_i + 1) % 3;
			s->ring_t[s->ring_i] = 0.0f;
		}
	}
	for (int i = 0; i < 3; i++)
		s->ring_t[i] += rdt;
	/* bamboo: the wind's steady lean (the gust front is added per stalk) */
	s->bsw = us_approach(s->bsw, 0.05f * w->wind + 0.03f * sinf(t * 0.6f), 1.0f, rdt);
	/* ripple: the needles and leaves flutter, the mist streams; a snare hit shakes needles loose and lifts cranes */
	s->shake = ri;
	/* a snare hit is a flaw of wind down the valley: the mist streams faster for a moment (eased in and out) */
	s->sflash = us_approach(s->sflash, expf(-s->snare_age / 0.5f), 0.12f, rdt);
	s->snare_age += rdt;
	s->gust = 0.5f * ri + 0.5f * gu + 1.6f * s->sflash;
	if (a->snare_hit && s->snare_cool <= 0) {
		s->snare_cool = 0.12f;
		s->snare_age = 0.0f;
		int q = s->sf_age[0] > s->sf_age[1] ? 0 : 1;
		if (s->sf_age[q] >= 1.4f) {
		s->sf_age[q] = 0.0f;
		s->sf_str[q] = 0.6f + 0.4f * snare;
		s->sf_dir[q] = a->gust_dir >= 0 ? 1.0f : -1.0f;
		s->sf_x[q] = s->sf_dir[q] > 0 ? -0.3f : A + 0.3f;
		}
		int nn = 34 + (int)(16 * snare);
		for (int k = 0; k < nn; k++) {
			const pine_t *pn = &s->pine[k % 5 == 4 ? 1 + (k / 5) % 3 : 0];
			int pi = (int)(us_rand(r) * pn->npad) % (pn->npad > 0 ? pn->npad : 1);
			const float *pd = &pn->pad[pi * 3];
			part_t *p = spawn(s);
			p->kind = 0;
			p->x = pn->u * A + pn->flip * pd[0] * pn->sc + us_randr(r, -1, 1) * pd[2] * pn->sc;
			p->y = pn->y + pd[1] * pn->sc + us_randr(r, -0.3f, 0.2f) * pd[2] * pn->sc;
			float ba = us_rand(r) * US_TAU, bs = us_randr(r, 0.04f, 0.14f);
			p->vx = cosf(ba) * bs + 0.03f;
			p->vy = sinf(ba) * bs * 0.7f - 0.01f;
			p->life = us_randr(r, 0.8f, 1.6f);
			p->ang = us_rand(r) * US_TAU;
			p->spin = us_randr(r, -3, 3);
			p->len = us_randr(r, 0.006f, 0.011f);
			p->mat = autumn > 0.5f ? US_MAT_BLOOM : US_MAT_LEAF;
		}
		/* and a flurry of leaves is torn off the bamboo */
		for (int k = 0; k < 14 + (int)(10 * snare); k++) {
			part_t *p = spawn(s);
			p->kind = 2;
			p->x = us_randr(r, 0.84f, 0.98f) * A;
			p->y = us_randr(r, 0.38f, 0.62f);
			p->vx = us_randr(r, -0.02f, 0.1f);
			p->vy = us_randr(r, -0.06f, 0.0f);
			p->life = us_randr(r, 1.5f, 3.0f);
			p->ang = us_rand(r) * US_TAU;
			p->spin = us_randr(r, -4, 4);
			p->len = us_randr(r, 0.006f, 0.01f);
			p->mat = winter > 0.6f ? US_MAT_ACCENT : (autumn > 0.5f ? US_MAT_EARTH : US_MAT_LEAF);
		}
		/* one standing crane lifts off; or one rises out of the mist on the valley floor */
		int launched = 0;
		for (int i = 0; i < MAX_CRANE && !launched; i++) {
			crane_t *k = &s->cr[i];
			if (k->state == 1) {
				k->state = 2;
				k->dir = k->x * A < 0.9f ? -1.0f : 1.0f;
				if (us_rand(r) < 0.35f)
					k->dir = -k->dir;
				k->vx = k->dir * us_randr(r, 0.03f, 0.05f);
				k->vy = -us_randr(r, 0.03f, 0.05f);
				k->rate = 6.0f;
				k->t = 1.0f;
				launched++;
			}
		}
		if (!launched && us_rand(r) < 0.6f)
			for (int i = 0; i < MAX_CRANE; i++) {
				crane_t *k = &s->cr[i];
				if (k->state)
					continue;
				k->state = 2;
				k->x = us_randr(r, 0.3f, 0.66f);
				k->y = us_randr(r, 0.64f, 0.74f);
				k->dir = us_rand(r) < 0.5f ? -1.0f : 1.0f;
				k->vx = k->dir * us_randr(r, 0.04f, 0.06f);
				k->vy = -us_randr(r, 0.03f, 0.05f);
				k->rate = 6.0f;
				k->t = 0.0f; /* fades up out of the mist */
				k->ph = 0;
				break;
			}
	}
	/* shimmer: glints twinkle (each on its own slow cycle, so none pops) */
	s->glint = shm;
	s->hat_seedf = 0.0f;

	/* ---- light ---- */
	float G = (0.76f + 0.44f * s->lvl) * (0.84f + 0.16f * dayk);
	float lg[NL];
	lg[0] = G * (0.55f + 0.75f * s->lvl + 0.25f * s->warm);
	lg[1] = G * (0.85f + 0.2f * s->lvl);
	lg[2] = G;
	lg[3] = G * 1.02f;

	/* ---- mist: bands that drift and breathe; loudness thins and lifts them ---- */
	s->mistT += dt * (0.05f + 0.05f * s->drift) + rdt * (0.04f + 0.35f * s->gust);
	/* the gust's mist bank: rolls out along the valley floor from the fall's foot as the low end pushes */
	float bamp = 0.7f * s->billow;
	/* pixel: the mist's dither pattern crawls with the ripple and heaves with the gust */
	s->dthx = fmodf(s->dthx + rdt * 3.0f * ri, 4.0f);
	s->dthy = fmodf(s->dthy + rdt * 2.0f * gu, 4.0f);
	float brad = 0.14f + 0.35f * gu + 0.4f * s->billow_w;
	{
		float md = (1.05f + 0.6f * w->moisture) * (1.0f - (crisp ? 0.15f : 0.38f) * s->lvl) * (1.0f - 0.2f * summer);
		float lift = 0.035f * a->swell + 0.02f * s->lvl;
		static const float BY[4] = {0.31f, 0.545f, 0.675f, 0.80f}, BH[4] = {0.028f, 0.045f, 0.035f, 0.05f},
				   BD[4] = {0.55f, 0.95f, 1.0f, 0.55f}, BS[4] = {0.8f, 1.0f, 1.2f, 0.7f};
		float br[4];
		for (int b = 0; b < 4; b++)
			br[b] = 0.86f + 0.14f * sinf(t * (US_TAU / 11.0f) + b * 1.9f);
		/* each band wanders in height, swells and thins, and breaks into separate banks along its length */
		float byc[4][MW], bth[4][MW], bam[4][MW];
		for (int b = 0; b < 4; b++)
			for (int i = 0; i < MW; i++) {
				float x = (i + 0.5f) / MW * A;
				byc[b][i] = BY[b] - lift * (b == 3 ? 0.5f : 1.0f) + 0.035f * us_noise2(x * 0.8f + s->mistT * 0.25f, b * 4.0f);
				bth[b][i] = BH[b] * (crisp ? 0.7f : 1.0f) * (0.55f + 0.9f * us_smooth(-0.5f, 0.7f, us_noise2(x * 1.3f - s->mistT * 0.4f, b * 7.0f + 1.0f)));
				bam[b][i] = us_smooth(-0.5f, 0.3f, us_noise2(x * 0.9f - s->mistT * BS[b] * 0.6f, b * 9.0f + 2.0f));
			}
		int mstep = crisp ? 2 : 1; /* pixel canvases: every other column, filled in below */
		for (int j = 0; j < MH; j++) {
			float y = (j + 0.5f) / MH;
			for (int i = 0; i < MW; i += mstep) {
				float x = (i + 0.5f) / MW * A;
				float m = 0;
				for (int b = 0; b < 4; b++) {
					float d = (y - byc[b][i]) / bth[b][i];
					if (d * d > 9.0f || bam[b][i] < 0.01f)
						continue;
					float wsp = us_fbm2(x * 1.5f - s->mistT * BS[b] * 2.0f, y * (crisp ? 6.0f : 13.0f) + b * 5.1f + s->mistT * 0.2f, 2);
					float sh = us_smooth(-0.4f, 0.6f, wsp);
					m += BD[b] * (crisp && b == 3 ? 0.5f : 1.0f) * br[b] * bam[b][i] * expf(-d * d) * (0.25f + 0.85f * sh);
				}
				m *= md;
				/* gust: the fall's thunder pushes a bank of mist out along the valley floor, its billows rolling */
				if (bamp > 0.01f) {
					float dx = (x - U_FALL * A) / brad;
					float dy = (y - (Y_POOL + 0.005f)) / 0.045f;
					m += bamp * expf(-dx * dx - dy * dy) *
					     (0.5f + 0.6f * us_smooth(-0.3f, 0.5f, us_noise2(x * 4.0f - s->fdrift * 1.5f, y * 12.0f + s->fdrift * 0.5f)));
				}
				s->mist[j * MW + i] = m;
			}
		}
		if (mstep == 2)
			for (int j = 0; j < MH; j++)
				for (int i = 1; i < MW; i += 2)
					s->mist[j * MW + i] = i + 1 < MW ? 0.5f * (s->mist[j * MW + i - 1] + s->mist[j * MW + i + 1]) : s->mist[j * MW + i - 1];
		/* billows from the waterfall's foot */
		for (int k = 0; k < MAX_PUFF; k++) {
			puff_t *p = &s->pf[k];
			if (p->life <= 0)
				continue;
			p->life -= rdt / 2.2f;
			p->r += rdt * (0.02f + 0.12f * p->life * p->life * p->life); /* bursts out, then slows */
			p->y -= rdt * 0.008f;
			p->x += rdt * 0.004f * (0.5f + s->drift);
			float px = p->x * A, R = p->r;
			int i0 = (int)((px - 3 * R) / A * MW), i1 = (int)((px + 3 * R) / A * MW) + 1;
			int j0 = (int)((p->y - 1.4f * R) * MH), j1 = (int)((p->y + 1.4f * R) * MH) + 1;
			float amp = p->amp * us_sat(p->life) * us_smooth(1.0f, 0.82f, p->life); /* swells in over ~0.4 s */
			for (int j = j0 < 0 ? 0 : j0; j <= j1 && j < MH; j++)
				for (int i = i0 < 0 ? 0 : i0; i <= i1 && i < MW; i++) {
					float dx = ((i + 0.5f) / MW * A - px) / (2.2f * R), dy = ((j + 0.5f) / MH - p->y) / (0.8f * R);
					s->mist[j * MW + i] += amp * expf(-(dx * dx + dy * dy));
				}
		}
		/* the fall's own constant haze at its foot */
		{
			float px = U_FALL * A;
			float amp = 0.1f + 0.1f * (0.5f + w->water_level) * (1.0f - 0.6f * winter);
			for (int j = (int)((Y_POOL - 0.06f) * MH); j <= (int)((Y_POOL + 0.03f) * MH) && j < MH; j++)
				for (int i = (int)((px - 0.07f) / A * MW); i <= (int)((px + 0.07f) / A * MW) + 1 && i < MW; i++) {
					if (i < 0 || j < 0)
						continue;
					float dx = ((i + 0.5f) / MW * A - px) / 0.06f, dy = ((j + 0.5f) / MH - Y_POOL + 0.012f) / 0.018f;
					s->mist[j * MW + i] += amp * expf(-(dx * dx + dy * dy)) * (0.8f + 0.2f * sinf(t * 1.3f + i));
				}
		}
		for (int i = 0; i < MW * MH; i++)
			s->mist[i] = 1.0f - expf(-1.4f * s->mist[i]); /* soft-saturate: no flat plateaus */
	}

	/* ---- the wash grid ---- */
	int gw, gh;
	if (crisp) {
		gw = c->w < GWM ? c->w : GWM;
		gh = c->h < GHM ? c->h : GHM;
	} else {
		gw = (c->w + 2) / 3;
		gh = (c->h + 2) / 3;
		if (gw > GWM) gw = GWM;
		if (gh > GHM) gh = GHM;
	}
	if (gw < 2) gw = 2;
	if (gh < 2) gh = 2;
	if (gw != s->gw || gh != s->gh || fabsf(A - s->gA) > 1e-4f)
		build_grid(s, gw, gh, A, crisp);
	{
		/* pixel: the mist stays, lit by the loudness (its quantised bands would otherwise darken a loud frame) */
		float mv = (crisp ? 0.14f : 0.2f) + (crisp ? 0.08f : 0.06f) * dayk + (crisp ? 0.22f : 0.03f) * s->lvl;
		float wv = crisp ? 0.30f + 0.08f * dayk : 0.07f + 0.03f * dayk;
		float snowk = winter * (crisp ? 0.75f : 0.5f) * (0.8f + 0.3f * s->lvl);
		float skyv[GHM];
		for (int gy = 0; gy < gh; gy++) {
			float y = (gy + 0.5f) / gh;
			skyv[gy] = crisp ? (0.22f + 0.4f * y) * dayk : 0.0f;
			if (skyv[gy] < 0.12f)
				skyv[gy] = 0.0f;
		}
		/* sample the mist grid per wash cell (bilinear) */
		for (int gy = 0; gy < gh; gy++) {
			float y = (gy + 0.5f) / gh;
			float fy = y * MH - 0.5f;
			int iy = (int)floorf(fy);
			float ty = fy - iy;
			int y0 = iy < 0 ? 0 : iy >= MH ? MH - 1 : iy, y1 = iy + 1 >= MH ? MH - 1 : (iy + 1 < 0 ? 0 : iy + 1);
			float rmax = 0.0f;
			for (int gx = 0; gx < gw; gx++) {
				int i = gy * gw + gx;
				float fx = (gx + 0.5f) / gw * MW - 0.5f;
				int ix = (int)floorf(fx);
				float tx = fx - ix;
				int x0 = ix < 0 ? 0 : ix >= MW ? MW - 1 : ix, x1 = ix + 1 >= MW ? MW - 1 : (ix + 1 < 0 ? 0 : ix + 1);
				float ma = us_lerp(us_lerp(s->mist[y0 * MW + x0], s->mist[y0 * MW + x1], tx),
						   us_lerp(s->mist[y1 * MW + x0], s->mist[y1 * MW + x1], tx), ty);
				int L = s->lay[i];
				float vm = 0, vs = 0;
				uint8_t m = US_MAT_EARTH;
				if (L < NL) {
					vm = s->st[i] * lg[L];
					if (crisp) { /* pixel: firmer masses whose feet dissolve in an ordered dither */
						static const uint8_t BAYL[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
						vm = vm * (1.1f + 0.4f * s->lvl) + ((BAYL[(gy & 3) * 4 + (gx & 3)] + 0.5f) / 16.0f - 0.5f) * 0.12f;
						if (L == 3 && vm < 0.2f)
							vm = 0.2f;
						if (s->face[i]) { /* the fall's cliff: a solid dark slab, its wet channel darker still */
							vm = s->face[i] == 2 ? 0.0f : STEP1;
							ma *= 0.2f;
						}
						if (vm < 0)
							vm = 0;
					}
					vs = s->snow[i] * snowk * (L == 0 ? lg[0] / G : 1.0f);
				}
				if (s->water[i]) {
					float wvv = wv * s->water[i] / 255.0f;
					if (wvv > vm) {
						vm = wvv;
						m = US_MAT_WATER;
					}
				}
				if (vs > vm) {
					vm = vs;
					m = US_MAT_ACCENT;
				}
				if (L < NL) /* the mist lies behind the near cliffs, and only partly over the cliff of the fall */
					ma *= L == 3 ? 0.15f : 1.0f;
				float hide = 1.0f - 0.88f * ma;
				float v1 = vm * hide, v2 = ma * mv;
				if (crisp) { /* pixel: resolve the cell here (drawn 1:1); mist edges are ordered-dithered */
					static const uint8_t BAY[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
					int dgx = gx + (int)s->dthx, dgy = gy + (int)s->dthy;
					float th = (BAY[(dgy & 3) * 4 + (dgx & 3)] + 0.5f) / 16.0f;
					float v;
					/* translucent mist: at most every other pixel, its density graded by the mist's thickness,
					 * so the peaks show through and the edges fade over several pixels */
					float cover = 0.5f * us_smooth(0.1f, 0.8f, ma);
					if (th < cover) {
						v = mv * (0.75f + 0.25f * us_smooth(0.5f, 0.9f, ma));
						if (vm > v)
							v = vm;
						m = US_MAT_ACCENT;
					} else
						v = vm;
					if (L == 255 && m != US_MAT_ACCENT && skyv[gy] > v) {
						v = skyv[gy];
						m = US_MAT_WATER;
					}
					v1 = v;
					v2 = 0;
				}
				s->fv[i] = v1;
				s->fq[i] = v2;
				s->fm[i] = m;
				if (v1 + v2 > rmax)
					rmax = v1 + v2;
			}
			s->rowmax[gy] = rmax;
		}
		/* upsample onto the canvas (bilinear in ink, 1:1 / nearest in pixel) */
		int W = c->w < MAXCOL ? c->w : MAXCOL;
		for (int px = 0; px < W; px++) {
			float fx = (px + 0.5f) / c->w * gw - 0.5f;
			int ix = (int)floorf(fx);
			s->ctx_[px] = fx - ix;
			s->cx0[px] = ix < 0 ? 0 : ix >= gw ? gw - 1 : ix;
			s->cx1[px] = ix + 1 < 0 ? 0 : ix + 1 >= gw ? gw - 1 : ix + 1;
		}
		s->hrow[0] = s->hrow[1] = -1;
		for (int py = 0; py < c->h; py++) {
			float fy = (py + 0.5f) / c->h * gh - 0.5f;
			int iy = (int)floorf(fy);
			float ty = fy - iy;
			int y0 = iy < 0 ? 0 : iy >= gh ? gh - 1 : iy, y1 = iy + 1 < 0 ? 0 : iy + 1 >= gh ? gh - 1 : iy + 1;
			if (s->rowmax[y0] < 0.003f && s->rowmax[y1] < 0.003f)
				continue; /* empty sky */
			uint8_t *ink = c->ink + (size_t)py * c->w, *mat = c->mat + (size_t)py * c->w;
			if (crisp) {
				int yy = ty < 0.5f ? y0 : y1;
				const float *r0 = s->fv + yy * gw;
				const uint8_t *m0 = s->fm + yy * gw;
				for (int px = 0; px < W; px++) {
					int nx = s->ctx_[px] < 0.5f ? s->cx0[px] : s->cx1[px];
					int iv = (int)(r0[nx] * 255.0f + 0.5f);
					if (iv > 255) iv = 255;
					if (iv > ink[px]) {
						ink[px] = (uint8_t)iv;
						mat[px] = m0[nx];
					}
				}
				continue;
			}
			/* expand the two wash rows to canvas width once (cached), then blend vertically */
			int sl[2];
			sl[0] = s->hrow[0] == y0 ? 0 : s->hrow[1] == y0 ? 1 : -1;
			sl[1] = s->hrow[0] == y1 ? 0 : s->hrow[1] == y1 ? 1 : -1;
			if (sl[0] < 0) {
				sl[0] = sl[1] == 0 ? 1 : 0;
				expand_row(s, y0, sl[0], gw, W);
			}
			if (sl[1] < 0) {
				sl[1] = sl[0] == 0 ? 1 : 0;
				expand_row(s, y1, sl[1], gw, W);
			}
			const float *restrict v0 = s->hv[sl[0]], *restrict v1 = s->hv[sl[1]], *restrict q0 = s->hq[sl[0]],
				    *restrict q1 = s->hq[sl[1]];
			const uint8_t *mm = s->hm[ty < 0.5f ? sl[0] : sl[1]];
			float ty1 = 1.0f - ty;
			for (int px = 0; px < W; px++) {
				/* land and mist upsampled separately: the material follows the smooth boundary */
				float vl = v0[px] * ty1 + v1[px] * ty;
				float vq = q0[px] * ty1 + q1[px] * ty;
				int iv = (int)(vl + vq + 0.5f);
				if (iv > 255) iv = 255;
				if (iv > ink[px]) {
					ink[px] = (uint8_t)iv;
					mat[px] = vq > vl ? US_MAT_ACCENT : mm[px];
				}
			}
		}
	}

	/* ---- sky: sun or moon, stars ---- */
	{
		float sx = 0.2f * A, sy = 0.15f, sr = 0.034f;
		float mk = 1.0f - 0.85f * mist_at(s, sx, sy, A);
		float sv = (0.45f + 0.35f * s->warm) * mk;
		if (dayk < 0.5f) { /* moon: a pale ring with a soft fill */
			us_disc(c, sx, sy, sr, (crisp ? 0.4f : 0.1f) * mk, US_MAT_LIGHT);
			if (!crisp)
				for (int k = 0; k < 64; k++) {
					float a0 = US_TAU * k / 64, a1 = US_TAU * (k + 1) / 64;
					wline(c, sx + cosf(a0) * sr, sy + sinf(a0) * sr, sx + cosf(a1) * sr, sy + sinf(a1) * sr, 0.0012f, sv, US_MAT_LIGHT);
				}
			else
				us_ring(c, sx, sy, sr, 0.004f, sv, US_MAT_LIGHT);
		} else { /* sun: a red-gold disc, a halo that warms with loudness */
			us_disc(c, sx, sy, sr * 0.8f, (crisp ? 0.75f : 0.3f) * mk * (0.8f + 0.3f * s->warm), US_MAT_BLOOM);
			if (!crisp)
				for (int k = 0; k < 48; k++) {
					float a0 = US_TAU * k / 48, a1 = US_TAU * (k + 1) / 48, rr = sr * 0.8f;
					wline(c, sx + cosf(a0) * rr, sy + sinf(a0) * rr, sx + cosf(a1) * rr, sy + sinf(a1) * rr, 0.0012f, sv, US_MAT_BLOOM);
				}
		}
		/* halo rings: loudness warms the light */
		float hv = (0.06f + 0.22f * s->warm) * mk;
		for (int k = 1; k <= 3; k++) {
			float rr = sr * (1.0f + 0.45f * k + 0.08f * s->warm);
			if (crisp) {
				if (k == 1 && s->warm > 0.25f)
					us_ring(c, sx, sy, rr, 0.003f, hv * 1.4f, US_MAT_LIGHT);
			} else {
				int n = 72;
				for (int q = 0; q < n; q++) {
					if (((q + k * 5) % 9) < 3) /* broken rings, like brushed haloes */
						continue;
					float a0 = US_TAU * q / n, a1 = US_TAU * (q + 1) / n;
					wline(c, sx + cosf(a0) * rr, sy + sinf(a0) * rr, sx + cosf(a1) * rr, sy + sinf(a1) * rr, 0.001f,
					      hv * (1.0f - 0.25f * k), US_MAT_LIGHT);
				}
			}
		}
		float stv = 1.0f - us_smooth(0.05f, 0.35f, day);
		if (stv > 0.01f) {
			int ns = (int)(MAX_STAR * (0.4f + 0.6f * dens));
			for (int i = 0; i < ns; i++) {
				float x = s->star[3 * i] * A, y = s->star[3 * i + 1];
				float u = s->star[3 * i];
				if (y > ridge_at(s, 0, u) - 0.01f || y > ridge_at(s, 1, u) - 0.01f)
					continue;
				float tw = 0.7f + 0.3f * us_noise2(i * 1.7f, t * 1.5f);
				us_point(c, x, y, 0.0011f, stv * s->star[3 * i + 2] * tw * 0.55f * (1.0f - mist_at(s, x, y, A)), US_MAT_LIGHT);
			}
		}
	}

	/* ---- crest lines, texture strokes, moss dots, far pines ---- */
	{
		static const float CW[NL] = {0.0009f, 0.0012f, 0.0014f, 0.0018f};
		static const float CV[NL] = {0.26f, 0.5f, 0.6f, 0.7f};
		for (int l = 0; l < NL; l++) {
			int step = crisp ? 2 : 1;
			float cv = CV[l] * lg[l] * (crisp ? 1.25f : 1.0f);
			for (int i = 0; i + step < RN; i += step) {
				float u0 = i / (float)(RN - 1), u1 = (i + step) / (float)(RN - 1);
				float y0 = s->ridge[l][i], y1 = s->ridge[l][i + step];
				if (y0 > 0.995f && y1 > 0.995f)
					continue;
				if (y0 > s->occ[l][i] - 0.002f || y1 > s->occ[l][i + step] - 0.002f)
					continue;
				float x0 = u0 * A, x1 = u1 * A;
				float mk = 1.0f - 0.9f * mist_at(s, x0, y0, A);
				/* warm light catches the high crests when it's loud */
				float hi = us_smooth(0.36f, 0.12f, y0);
				float warm = s->warm * hi * (l < 2 ? 1.0f : 0.5f);
				uint8_t m = warm > 0.45f ? US_MAT_LIGHT : US_MAT_EARTH;
				float v = cv * mk * (1.0f + 0.5f * warm);
				if (winter > 0.3f && l < 3 && hi > 0.1f)
					m = US_MAT_ACCENT, v *= 1.1f + 0.4f * winter;
				if (crisp)
					us_line(c, x0, y0, x1, y1, 0.001f, us_sat(v), m);
				else
					wline(c, x0, y0, x1, y1, CW[l], v, m);
			}
		}
		/* inner folds (cached at create): nested contours on each tall face, so it reads as stacked rock */
		for (int f = 0; f < s->nfold; f++) {
			int l = s->fold_l[f];
			const float *fu = s->fold_u[f], *fy = s->fold_y[f], *fk = s->fold_k[f];
			for (int i = 1; i < FOLD_N; i++) {
				if (fk[i] <= 0 || fk[i - 1] <= 0)
					continue;
				float x0 = fu[i - 1] * A, x1 = fu[i] * A;
				float mk = 1.0f - 0.9f * mist_at(s, x1, fy[i], A);
				float v = CV[l] * 0.62f * lg[l] * mk * fk[i];
				if (crisp)
					us_line(c, x0, fy[i - 1], x1, fy[i], 0.001f, us_sat(v * 1.1f), US_MAT_EARTH);
				else
					wline(c, x0, fy[i - 1], x1, fy[i], 0.0011f, v, US_MAT_EARTH);
			}
		}
		if (!crisp) {
			int nc = (int)(s->ncun * (0.4f + 0.6f * dens));
			for (int i = 0; i < nc; i++) {
				const cun_t *k = &s->cun[i];
				float u = k->u, y = ridge_at(s, k->l, u) + 0.003f;
				if (y > occ_at(s, k->l, u) - 0.004f)
					continue;
				float sl = ridge_at(s, k->l, u + 0.006f) - ridge_at(s, k->l, u - 0.006f);
				float dir = sl > 0 ? 1.0f : -1.0f; /* fall away down the slope */
				float steep = us_clampf(fabsf(sl) * 30.0f, 0.1f, 1.0f);
				float L = k->len;
				float pts[8];
				for (int q = 0; q < 4; q++) {
					float f = q / 3.0f;
					pts[2 * q] = u * A - dir * L * (0.15f + 0.45f * (1.0f - steep)) * f + k->bend * L * 0.25f * f * f;
					pts[2 * q + 1] = y + L * f;
				}
				float ey = pts[7], ex = pts[6];
				if (ey > occ_at(s, k->l, ex / A) - 0.002f)
					continue;
				float mk = 1.0f - 0.9f * mist_at(s, pts[2], pts[3], A);
				wpoly(c, pts, 4, 0.0011f, 0.42f * k->v * lg[k->l] * mk * (0.8f + 0.1f * k->l), US_MAT_EARTH);
			}
		}
		/* ledges: a jutting lip with the shadow under it, axe-cut strokes down the riser, a pine on some */
		for (int i = 0; i < s->nledge; i++) {
			int l = s->ledge_l[i], dir = s->ledge_d[i];
			float u = s->ledge_u[i], y = ridge_at(s, l, u);
			if (y > occ_at(s, l, u) - 0.004f)
				continue;
			float x = u * A, sc = l == 0 ? 0.5f : l == 1 ? 0.8f : 1.0f;
			float mk = 1.0f - 0.9f * mist_at(s, x, y + 0.01f, A);
			float v = CV[l] * lg[l] * mk;
			if (v < 0.03f)
				continue;
			float hk = hash1(i, 13.0f), hk2 = hash1(i, 17.0f);
			/* the lip juts a little past the riser; its underside is a dark cut back into the rock */
			float lx = x + dir * 0.004f * sc;
			stroke(c, x - dir * 0.006f * sc, y, lx, y + 0.002f * sc, crisp ? 0.001f : 0.0014f, us_sat(v * 1.05f), US_MAT_EARTH);
			stroke(c, lx, y + 0.003f * sc, x - dir * (0.012f + 0.016f * hk) * sc, y + (0.006f + 0.004f * hk2) * sc, crisp ? 0.001f : 0.0013f,
			       v * (crisp ? 0.9f : 0.8f), US_MAT_EARTH);
			if (!crisp) {
				int nc = 2 + (int)(3 * hk2 * (0.4f + 0.6f * dens));
				for (int q = 0; q < nc; q++) {
					float sx = x - dir * (0.002f + 0.006f * q) * sc, sy = y + 0.006f * sc;
					float L = (0.018f + 0.03f * hash1(i * 7 + q, 3.0f)) * sc;
					float ex = sx + dir * L * 0.25f, ey = sy + L;
					if (ey > occ_at(s, l, ex / A) - 0.003f)
						continue;
					wline(c, sx, sy, ex, ey, 0.001f, v * 0.5f * (1.0f - 0.2f * q), US_MAT_EARTH);
				}
			}
			if (l >= 1 && hk < 0.35f + 0.25f * dens) { /* a small pine clinging to the shelf */
				float ph = (0.012f + 0.01f * hk2) * sc, px = x - dir * 0.005f * sc;
				float pv = v * 1.05f * (1.0f + 0.15f * summer);
				stroke(c, px, y, px + dir * ph * 0.25f, y - ph, 0.0011f, pv, US_MAT_STEM);
				for (int q = 0; q < 3; q++) {
					float py = y - ph * (0.4f + 0.25f * q), pw = ph * (0.5f - 0.12f * q);
					float cx = px + dir * ph * 0.25f * (0.4f + 0.25f * q) + dir * pw * 0.35f;
					stroke(c, cx - pw, py + pw * 0.12f, cx + pw, py, 0.0011f, pv, winter > 0.6f && q == 2 ? US_MAT_ACCENT : US_MAT_LEAF);
				}
			}
		}
		int nd = (int)(s->ndot * (0.35f + 0.65f * dens));
		float dotm = autumn > 0.55f ? 0 : 1; /* autumn: some dots turn to maple red */
		for (int i = 0; i < nd; i++) {
			const dot_t *d = &s->dot[i];
			float y = ridge_at(s, d->l, d->u) + d->dy;
			if (y > occ_at(s, d->l, d->u) - 0.003f)
				continue;
			float x = d->u * A;
			float mk = 1.0f - 0.9f * mist_at(s, x, y, A);
			uint8_t m = US_MAT_LEAF;
			if (!dotm && (i % 3) == 0)
				m = US_MAT_BLOOM;
			if (winter > 0.6f && (i % 2) == 0)
				m = US_MAT_ACCENT;
			float v = (0.42f + 0.12f * d->l) * lg[d->l] * mk * (1.0f + 0.2f * summer);
			if (crisp)
				us_point(c, x, y, 0.003f, v * 1.2f, m);
			else
				us_disc(c, x, y, d->r, v, m);
		}
		int nf = (int)(s->nfp * (0.4f + 0.6f * dens));
		for (int i = 0; i < nf; i++) {
			const fpine_t *f = &s->fp[i];
			float x = f->u * A, y = ridge_at(s, f->l, f->u) + 0.003f;
			if (y > occ_at(s, f->l, f->u) - 0.002f)
				continue;
			float mk = 1.0f - 0.9f * mist_at(s, x, y - f->h * 0.5f, A);
			float v = (0.45f + 0.1f * f->l) * lg[f->l] * mk;
			stroke(c, x, y, x + 0.002f, y - f->h, 0.0011f, v, US_MAT_STEM);
			for (int q = 0; q < 3; q++) {
				float py = y - f->h * (0.45f + 0.25f * q), pw = f->h * (0.42f - 0.1f * q);
				stroke(c, x - pw, py + pw * 0.15f, x + pw, py, 0.0011f, v, US_MAT_LEAF);
			}
		}
	}

	/* ---- the waterfall ---- */
	float vol = (0.6f + 0.6f * w->water_level) * (1.0f - 0.55f * winter);
	{
		float xw = U_FALL * A, yt = ridge_at(s, 2, U_FALL) + 0.004f, yb = Y_POOL;
		s->fallT += dt * (0.7f + 0.9f * s->surge);
		/* the strands fade in and out one by one as the gust swells the fall (none pops) */
		float nsf = 3.0f + 3.0f * vol + 5.0f * s->surge;
		if (nsf > 11.0f) nsf = 11.0f;
		int ns = 11;
		float half = 0.002f + 0.0022f * vol + 0.005f * s->surge;
		float fv0 = (0.65f + 0.25f * s->lvl) * (0.8f + 0.2f * dayk) + 0.45f * s->surge;
		for (int k = 0; k < ns; k++) {
			/* strands from the middle outward: 5 4 6 3 7 ... */
			int rank = k == 5 ? 0 : (k < 5 ? 2 * (5 - k) - 1 : 2 * (k - 5));
			float vis = us_sat(nsf - rank);
			if (vis <= 0.0f)
				continue;
			float fv = fv0 * vis;
			float off = ((k + 0.5f) / 11.0f * 2.0f - 1.0f) * half * (0.55f + 0.45f * us_sat(nsf / 8.0f));
			float hk = hash1(k, 3.3f);
			float pts[2 * 25];
			int np = 0;
			for (int q = 0; q <= 24; q++) {
				float f = q / 24.0f;
				float y = yt + (yb + 0.005f - yt) * f;
				/* the water arcs out over the lip, then drops straight and spreads at the foot */
				float x = xw + off * (1.0f + 1.6f * f * f) + 0.004f * (1.0f - f) * (1.0f - f) * 0.0f +
					  0.0012f * sinf(f * 18.0f + hk * 6.0f + t * 2.0f);
				pts[2 * np] = x;
				pts[2 * np + 1] = y;
				np++;
			}
			float mk = 1.0f - 0.5f * mist_at(s, xw, (yt + yb) * 0.5f, A);
			if (crisp)
				us_polyline(c, pts, np, 0.001f, us_sat(fv * 0.75f) * mk, US_MAT_WATER);
			else
				wpoly(c, pts, np, 0.0011f, fv * (0.45f + 0.25f * hk) * mk, US_MAT_WATER);
			/* bright dashes running down the strand */
			int nd = 4;
			for (int d = 0; d < nd; d++) {
				float f0 = fmodf(s->fallT * (0.8f + 0.4f * hk) + d / (float)nd + hk, 1.0f);
				float f1 = f0 + 0.06f + 0.06f * s->surge;
				if (f1 > 1.0f)
					f1 = 1.0f;
				/* the dash slides continuously down the strand (sampled at its own ends, not snapped to the
				 * strand's vertices) and fades in at the lip and out at the foot */
				float dp[2 * 4];
				for (int q = 0; q < 4; q++) {
					float f = f0 + (f1 - f0) * q / 3.0f;
					dp[2 * q] = xw + off * (1.0f + 1.6f * f * f) + 0.0012f * sinf(f * 18.0f + hk * 6.0f + t * 2.0f);
					dp[2 * q + 1] = yt + (yb + 0.005f - yt) * f;
				}
				float dv = us_sat(fv * 1.15f + 0.6f * s->glint) * mk * us_smooth(0.0f, 0.1f, f0) * us_smooth(1.0f, 0.9f, f0);
				if (crisp)
					us_polyline(c, dp, 4, 0.001f, dv, US_MAT_WATER);
				else
					wpoly(c, dp, 4, 0.0013f, dv, US_MAT_WATER);
			}
		}
		/* the rock lip the water pours over (jutting, with its shadow), and the gorge walls down to the pool */
		{
			float lv = 0.8f * G * (1.0f - 0.4f * mist_at(s, xw, yt, A));
			float lp[] = {xw - 0.03f, yt + 0.012f, xw - 0.016f, yt + 0.002f, xw - 0.006f, yt - 0.003f, xw + 0.007f, yt - 0.002f,
				      xw + 0.018f, yt + 0.001f, xw + 0.034f, yt + 0.01f};
			if (crisp)
				us_polyline(c, lp, 6, 0.001f, lv, US_MAT_EARTH);
			else
				wpoly(c, lp, 6, 0.0018f, lv, US_MAT_EARTH);
			stroke(c, xw - 0.012f, yt + 0.005f, xw + 0.012f, yt + 0.006f, crisp ? 0.001f : 0.0014f, lv * 0.8f, US_MAT_EARTH);
			for (int side = -1; side <= 1; side += 2) {
				float px = 0, py = 0;
				for (int q = 0; q <= 14; q++) {
					float f = q / 14.0f, y = yt + 0.004f + (yb - yt - 0.004f) * f;
					float x = xw + side * (0.009f + 0.008f * f + 0.003f * us_noise2(f * 9.0f, side * 3.0f)) +
						  0.002f * us_noise2(f * 23.0f, side * 5.0f);
					float mk = 1.0f - 0.7f * mist_at(s, x, y, A);
					if (q)
						stroke(c, px, py, x, y, crisp ? 0.001f : 0.0016f, lv * 0.85f * mk * (1.0f - 0.3f * f), US_MAT_EARTH);
					/* short axe-cut strokes off the walls */
					if (!crisp && (q & 1))
						wline(c, x, y, x + side * 0.012f, y + 0.012f, 0.001f, lv * 0.4f * mk, US_MAT_EARTH);
					px = x;
					py = y;
				}
			}
			/* the landing: white water boiling up in the pool */
			for (int k = 0; k < 7; k++) {
				float a = (k - 3) / 3.0f, hh = 0.006f + 0.006f * (1.0f - fabsf(a)) + 0.012f * s->surge;
				float bx = xw + a * (half + 0.006f);
				stroke(c, bx, yb + 0.004f, bx + a * 0.004f + 0.0015f * sinf(t * 7.0f + k), yb + 0.004f - hh, 0.0011f,
				       us_sat(fv0 * 0.7f + 0.3f * s->surge), US_MAT_WATER);
			}
		}
		/* winter: icicles hang at the lip */
		if (winter > 0.2f)
			for (int k = 0; k < 7; k++) {
				float x = xw + (k - 3) * 0.004f;
				float l = 0.012f + 0.02f * hash1(k, 9.0f);
				stroke(c, x, yt, x, yt + l * winter, 0.0011f, 0.55f * winter, US_MAT_ACCENT);
			}
		/* plunge pool: an ellipse of ripples; sub thumps send rings out */
		for (int k = 0; k < 3; k++) {
			float rr = 0.012f + 0.009f * k + 0.004f * sinf(t * 1.5f + k);
			float pv = (0.28f - 0.06f * k) * G + 0.2f * s->surge;
			for (int q = 0; q < 24; q++) {
				if ((q + k * 3) % 6 == 0)
					continue;
				float a0 = US_TAU * q / 24, a1 = US_TAU * (q + 1) / 24;
				stroke(c, xw + cosf(a0) * rr * 1.8f, yb + 0.006f + sinf(a0) * rr * 0.35f, xw + cosf(a1) * rr * 1.8f,
				       yb + 0.006f + sinf(a1) * rr * 0.35f, 0.001f, pv, US_MAT_WATER);
			}
		}
		for (int k = 0; k < 3; k++) {
			float ag = s->ring_t[k];
			if (ag > 1.5f)
				continue;
			float rr = 0.012f + 0.05f * ag;
			float pv = 0.5f * (1.0f - ag / 1.5f) * us_smooth(0.0f, 0.2f, ag);
			for (int q = 0; q < 32; q++) {
				float a0 = US_TAU * q / 32, a1 = US_TAU * (q + 1) / 32;
				stroke(c, xw + cosf(a0) * rr * 1.9f, yb + 0.008f + sinf(a0) * rr * 0.3f, xw + cosf(a1) * rr * 1.9f,
				       yb + 0.008f + sinf(a1) * rr * 0.3f, 0.001f, pv, US_MAT_WATER);
			}
		}
		/* shimmer: spray glints around the foot, each twinkling on its own cycle (it moves on while dark) */
		if (s->glint > 0.02f) {
			int ng = 32 + (int)(20 * dens);
			float gv = us_sat(s->glint * 1.2f);
			for (int k = 0; k < ng; k++) {
				float tw, cyc = twinkle(k, t, 1.8f, &tw);
				if (tw < 0.02f)
					continue;
				float h1 = hash1(k, cyc), h2 = hash1(k + 101, cyc), h3 = hash1(k + 202, cyc);
				float gx = xw + (h1 - 0.5f) * 0.09f, gy = yb - 0.05f * h2 * h2 + 0.006f;
				sparkle(c, gx, gy, (0.004f + 0.006f * h3) * (0.6f + 0.4f * gv), gv * tw * (0.7f + 0.3f * h3), US_MAT_WATER);
			}
			/* and the river glitters down its length */
			int nrg = 36 + (int)(24 * dens + 14 * s->air_env);
			for (int k = 0; k < nrg; k++) {
				float tw, cyc = twinkle(k + 300, t, 1.5f, &tw);
				if (tw < 0.02f)
					continue;
				float h1 = hash1(k + 300, cyc), h2 = hash1(k + 400, cyc), h3 = hash1(k + 500, cyc);
				float u, y, hw;
				river_at(s, 0.08f + 0.9f * h1, &u, &y, &hw);
				float x = u * A + (h2 * 2.0f - 1.0f) * hw * 0.8f;
				if (y > 0.995f || y > ridge_at(s, 3, x / A) - 0.002f)
					continue;
				sparkle(c, x, y, (0.0035f + 0.005f * h3) * (0.5f + h1), gv * tw * (0.7f + 0.3f * h3), US_MAT_WATER);
			}
		}
		us_world_add(w, &w->moisture, 0.0015f * vol * (0.4f + s->surge), dt);
	}

	/* ---- the river ---- */
	{
		/* banks */
		for (int side = -1; side <= 1; side += 2) {
			float px = 0, py = 0;
			for (int i = 0; i < NRIV; i++) {
				float u = s->riv[i * 3], y = s->riv[i * 3 + 1], hw = s->riv[i * 3 + 2];
				float x = u * A + side * hw * 1.05f;
				if (i > 0 && y < ridge_at(s, 3, x / A) - 0.002f && py < ridge_at(s, 3, px / A) - 0.002f) {
					float mk = 1.0f - 0.8f * mist_at(s, x, y, A);
					float v = (0.3f + 0.25f * (i / (float)NRIV)) * G * mk;
					stroke(c, px, py, x, y, 0.0012f, v, US_MAT_EARTH);
				}
				px = x;
				py = y;
			}
		}
		/* ripple marks: drift toward the viewer, each lit by its own band (far = highs, near = lows) */
		int nr = (int)(MAX_RIP * (0.45f + 0.55f * dens));
		float spd = 0.02f + 0.03f * vol + 0.03f * s->lvl;
		for (int i = 0; i < nr; i++) {
			rip_t *p = &s->rp[i];
			p->t += dt * spd * (0.6f + 0.8f * p->t);
			if (p->t > 1.0f) {
				p->t -= 1.0f;
				p->s = us_randr(r, -0.75f, 0.75f);
			}
			float u, y, hw;
			river_at(s, p->t, &u, &y, &hw);
			if (y > 0.998f)
				continue;
			int bi = 2 + (int)((1.0f - p->t) * 26.0f);
			if (bi > 29) bi = 29;
			float bk = us_sat(s->bandv[bi] * 1.2f);
			float x = u * A + p->s * hw;
			float len = hw * p->len * (0.6f + 0.6f * bk);
			float mk = 1.0f - 0.85f * mist_at(s, x, y, A);
			float fade = us_smooth(0.0f, 0.06f, p->t) * us_smooth(1.0f, 0.9f, p->t);
			float v = (0.2f + 0.45f * bk + 0.15f * s->lvl) * G * mk * fade;
			if (y > ridge_at(s, 3, x / A) - 0.002f)
				continue;
			stroke(c, x - len, y, x + len, y + 0.0015f * sinf(p->ph * 9.0f + t), 0.0011f, v, US_MAT_WATER);
		}
		/* reflection of the waterfall's light under the pool */
		(void)0;
	}

	/* ---- lush: forest crowns along the mid and spur crests (the far range keeps its tiny pines) ---- */
	forest(s, c, 1, A, dens, G, lg[1], winter, autumn, summer);
	forest(s, c, 2, A, dens, G, lg[2], winter, autumn, summer);

	/* ---- the flowering / maple tree on the tip of the spur (season's colour) ---- */
	{
		float xt = (U_PAV + 0.004f) * A, yt = ridge_at(s, 2, U_PAV + 0.004f) + 0.004f;
		float mk = 1.0f - 0.8f * mist_at(s, xt, yt - 0.03f, A);
		float v = 0.55f * G * mk;
		float bl[6][4] = {{0, 0, 0.004f, -0.03f},       {0.004f, -0.03f, 0.016f, -0.048f}, {0.004f, -0.03f, -0.008f, -0.05f},
				  {0.002f, -0.018f, 0.018f, -0.024f}, {0.016f, -0.048f, 0.022f, -0.06f}, {-0.008f, -0.05f, -0.004f, -0.062f}};
		float tl = 0.8f * gust_at(s, xt) + 0.5f * flut_at(s, xt, 3.0f); /* the crown leans with the gust */
		for (int k = 0; k < 6; k++)
			bl[k][0] += tl * bl[k][1] * bl[k][1] * 20.0f, bl[k][2] += tl * bl[k][3] * bl[k][3] * 20.0f;
		for (int k = 0; k < 6; k++)
			stroke(c, xt + bl[k][0], yt + bl[k][1], xt + bl[k][2], yt + bl[k][3], k ? 0.0011f : 0.0016f, v, US_MAT_STEM);
		float bloom = spring + autumn * 1.1f + summer * 0.8f;
		uint8_t bm = summer > 0.5f ? US_MAT_LEAF : US_MAT_BLOOM;
		int nb = (int)(34 * (0.5f + 0.5f * dens) * us_sat(bloom));
		for (int k = 0; k < nb; k++) {
			int e = 1 + k % 5;
			float f = hash1(k, 4.4f);
			float bx = xt + us_lerp(bl[e][0], bl[e][2], f) + (hash1(k, 5.5f) - 0.5f) * 0.012f;
			float by = yt + us_lerp(bl[e][1], bl[e][3], f) + (hash1(k, 6.6f) - 0.5f) * 0.01f;
			float bv = v * 1.3f * (0.7f + 0.3f * hash1(k, 7.7f)) * (1.0f + 0.3f * s->warm);
			us_point(c, bx, by, crisp ? 0.003f : 0.0019f, us_sat(bv), bm);
		}
		/* falling petals (spring) / leaves (autumn) drift off on the wind */
		float fallr = (spring * 0.8f + autumn * 1.5f) * (0.3f + 0.7f * s->drift + 0.5f * s->lvl);
		if (us_rand(r) < fallr * dt * 3.0f) {
			part_t *p = spawn(s);
			p->kind = 2;
			p->x = xt + us_randr(r, -0.015f, 0.02f);
			p->y = yt - us_randr(r, 0.03f, 0.06f);
			p->vx = us_randr(r, 0.01f, 0.04f);
			p->vy = us_randr(r, 0.005f, 0.015f);
			p->life = us_randr(r, 3.0f, 6.0f);
			p->ang = us_rand(r) * US_TAU;
			p->spin = us_randr(r, -3, 3);
			p->len = 0.003f;
			p->mat = US_MAT_BLOOM;
		}
	}

	/* ---- pines ---- */
	{
		for (int i = 0; i < NPINE; i++) {
			const pine_t *p = &s->pine[i];
			float x = p->u * A, y = p->y - 0.6f * p->sc;
			float mk = 1.0f - 0.85f * mist_at(s, x, y, A);
			float v = (i == 0 ? 0.72f : 0.6f) * G;
			float lean = 2.5f * gust_at(s, x) + 0.4f * flut_at(s, x, i * 1.3f);
			draw_pine(c, p, A, v, lean, 0.7f * s->shake, t, winter, mk, i);
			/* shimmer: dew on the needle pads twinkles */
			if (s->glint > 0.02f)
				for (int k = 0; k < p->npad; k++) {
					const float *pd = &p->pad[k * 3];
					for (int q = 0; q < 3; q++) {
						int id = k * 8 + q + i * 64 + 900;
						float tw, cyc = twinkle(id, t, 1.4f, &tw);
						float h1 = hash1(id, cyc), h2 = hash1(id + 31, cyc);
						if (h1 > 0.6f || tw < 0.02f)
							continue;
						float gx = p->u * A + p->flip * pd[0] * p->sc + (h2 - 0.5f) * 2.4f * pd[2] * p->sc + 0.22f * lean * p->sc * pd[1] * pd[1];
						float gy = p->y + pd[1] * p->sc - h1 * 0.6f * pd[2] * p->sc;
						sparkle(c, gx, gy, 0.005f, us_sat(s->glint * tw) * mk, US_MAT_LIGHT);
					}
				}
		}
	}

	/* ---- cranes ---- */
	{
		int want = 2 + (int)(3.0f * w->flock + 1.5f * dens);
		int stand = 0, active = 0;
		for (int i = 0; i < MAX_CRANE; i++) {
			if (s->cr[i].state == 1) stand++;
			if (s->cr[i].state) active++;
		}
		if (!s->inited) { /* start with a few in the shallows */
			for (int i = 0; i < want && i < MAX_CRANE; i++) {
				crane_t *k = &s->cr[i];
				k->state = 1;
				place_crane_stand(s, k);
				k->dir = us_rand(r) < 0.5f ? -1.0f : 1.0f;
			}
			s->inited = 1;
		}
		/* now and then one glides in to land; one crosses the sky */
		s->land_t -= dt;
		s->cross_t -= dt;
		if (s->land_t <= 0 && stand < want) {
			for (int i = 0; i < MAX_CRANE; i++)
				if (!s->cr[i].state) {
					crane_t *k = &s->cr[i];
					k->state = 3;
					place_crane_stand(s, k);
					k->tgt_x = k->x;
					k->tgt_y = k->y;
					k->dir = us_rand(r) < 0.5f ? -1.0f : 1.0f;
					k->x = k->tgt_x - k->dir * 0.35f;
					k->y = k->tgt_y - 0.3f;
					k->rate = 2.5f;
					k->t = 0.0f;
					break;
				}
			s->land_t = us_randr(r, 5.0f, 11.0f);
		}
		if (s->cross_t <= 0) {
			for (int i = 0; i < MAX_CRANE; i++)
				if (!s->cr[i].state) {
					crane_t *k = &s->cr[i];
					k->state = 4;
					k->dir = us_rand(r) < 0.6f ? -1.0f : 1.0f;
					k->x = k->dir < 0 ? 1.04f : -0.04f;
					k->y = us_randr(r, 0.12f, 0.3f);
					k->vx = k->dir * us_randr(r, 0.025f, 0.035f);
					k->vy = us_randr(r, -0.003f, 0.003f);
					k->rate = 1.8f;
					k->t = 1.0f;
					break;
				}
			s->cross_t = us_randr(r, 9.0f, 20.0f) * (1.2f - 0.5f * w->flock);
		}
		(void)active;
		for (int i = 0; i < MAX_CRANE; i++) {
			crane_t *k = &s->cr[i];
			if (!k->state)
				continue;
			float sz = 0.034f * k->sc;
			if (k->state == 1) {
				/* standing: preen now and then */
				k->t += dt;
				float bow = us_smooth(0.3f, 0.7f, 0.5f + 0.5f * sinf(k->t * 0.35f + k->ph * 3.0f)) * 0.9f;
				float x = k->x * A;
				float mk = 1.0f - 0.7f * mist_at(s, x, k->y - 0.02f, A);
				draw_crane_stand(c, x, k->y, sz, k->ph, k->dir, us_sat(0.85f * G * (1.0f + 0.3f * s->warm) * (1.0f + 0.25f * fl)), mk,
						 bow * (1.0f - 0.7f * ri)); /* the ripple: heads lift, alert */
				/* reflection: a faint broken stroke below */
				stroke(c, x - 0.006f, k->y + 0.004f, x + 0.006f, k->y + 0.004f, 0.001f, 0.25f * G * mk, US_MAT_WATER);
				continue;
			}
			if (k->state == 3) {
				/* gliding in: ease toward the landing spot, legs down */
				float dx = k->tgt_x - k->x, dy = k->tgt_y - k->y;
				k->x += dx * us_sat(dt * 0.45f) + k->dir * 0.002f * dt;
				k->y += dy * us_sat(dt * 0.45f);
				k->ph += dt * k->rate * (0.3f + 0.7f * us_smooth(0.0f, 0.05f, fabsf(dy)));
				k->t += dt;
				if (fabsf(dx) * A < 0.004f && fabsf(dy) < 0.004f) {
					k->state = 1;
					k->x = k->tgt_x;
					k->y = k->tgt_y;
					k->t = 0;
					continue;
				}
			} else {
				/* flying: the ripple quickens the wingbeat, the gust carries them faster; launched birds climb then level */
				k->t += dt;
				k->ph += dt * k->rate * (1.0f + 1.2f * ri);
				k->x += k->vx * dt * (1.0f + 0.5f * gu) / A * 1.78f;
				k->y += k->vy * dt * (1.0f + 0.5f * gu);
				if (k->state == 2) {
					k->vy = us_approach(k->vy, -0.012f, 2.5f, dt);
					k->vx = us_approach(k->vx, k->dir * 0.1f, 2.0f, dt);
					k->rate = us_approach(k->rate, 1.6f, 0.8f, dt); /* then glide on slow, deep beats */
				}
				k->y += 0.0015f * sinf(k->ph * 0.5f) * dt;
				if (k->x < -0.08f || k->x > 1.08f || k->y < -0.06f) {
					k->state = 0;
					continue;
				}
			}
			float x = k->x * A;
			float mk = 1.0f - 0.4f * mist_at(s, x, k->y, A);
			float persp = k->state == 4 ? 0.8f : 1.0f;
			float fade = us_smooth(0.0f, 0.8f, k->t); /* risen out of the mist / glided in from far off */
			draw_crane_fly(c, x, k->y, sz * persp * 1.2f, k->ph, k->dir, us_sat((0.85f + 0.2f * fl) * G * (1.0f + 0.3f * s->warm)) * fade,
				       mk);
		}
	}

	/* ---- bamboo grove on the right bank ---- */
	{
		int nb = (int)(s->nbb * (0.5f + 0.5f * dens));
		for (int i = 0; i < nb; i++) {
			const bamboo_t *b = &s->bb[i];
			float x0 = b->u * A, y0 = ridge_at(s, 3, b->u) + 0.03f;
			/* the wind's lean, the gust front rolling through the grove, the ripple's flutter */
			float sway = s->bsw * (0.7f + 0.6f * hash1(i, 2.2f)) + 0.012f * sinf(t * 0.9f + b->ph) + b->lean +
				     1.3f * gust_at(s, x0) * (0.8f + 0.4f * hash1(i, 2.7f)) + 0.6f * flut_at(s, x0, b->ph);
			int n = b->nodes;
			float px = x0, py = y0;
			float v = (0.55f + 0.2f * hash1(i, 1.1f)) * G;
			for (int q = 1; q <= n; q++) {
				float f = q / (float)n;
				float bend = sway * powf(f, 1.6f);
				float x = x0 + sinf(bend) * b->h * f, y = y0 - cosf(bend) * b->h * f;
				if (crisp)
					us_line(c, px, py, x, y, 0.001f, v * 0.8f, US_MAT_STEM);
				else
					wline(c, px, py, x, y, 0.0022f - 0.001f * f, v * 0.85f, US_MAT_STEM);
				/* node tick */
				stroke(c, x - 0.003f, y, x + 0.003f, y, 0.001f, v, US_MAT_STEM);
				/* leaves from the upper nodes: slender, drooping, swaying more */
				if (f > 0.4f) {
					int nl = 2 + (q + i) % 3;
					for (int L = 0; L < nl; L++) {
						float side = ((L + q + i) & 1) ? 1.0f : -1.0f;
						float ang = (side > 0 ? 0.35f : US_PI - 0.35f) + side * 0.25f * L + 0.6f * sway + 0.1f * sinf(t * 1.3f + q + L) +
								    0.35f * s->shake * sinf(t * 6.5f + q * 0.9f + L * 1.3f + i * 0.7f); /* ripple: leaves flutter */
						float ll = 0.02f + 0.01f * hash1(q * 7 + L, (float)i);
						uint8_t lm = US_MAT_LEAF;
						if (winter > 0.6f && (L & 1))
							lm = US_MAT_ACCENT;
						petal(c, x, y, ang, ll, ll * 0.14f, v * (0.85f + 0.15f * summer), lm);
						/* shimmer: dew twinkles at the leaf tips */
						if (s->glint > 0.02f) {
							int id = i * 64 + q * 8 + L + 2000;
							float tw, cyc = twinkle(id, t, 1.3f, &tw);
							if (tw > 0.02f && hash1(id, cyc) < 0.4f + 0.25f * s->air_env)
								sparkle(c, x + cosf(ang) * ll, y + sinf(ang) * ll, 0.006f, us_sat(s->glint * tw), US_MAT_LIGHT);
						}
					}
				}
				px = x;
				py = y;
			}
		}
		/* grasses + rocks along the near bank */
		for (int k = 0; k < 9; k++) {
			float u = 0.75f + 0.03f * k, y = ridge_at(s, 3, u) + 0.004f;
			float x = u * A;
			float gl = 0.012f + 0.01f * hash1(k, 8.0f);
			float ln = (s->bsw + 1.5f * gust_at(s, x) + flut_at(s, x, k)) * 0.03f;
			stroke(c, x, y, x - 0.004f + ln, y - gl, 0.001f, 0.4f * G, US_MAT_LEAF);
			stroke(c, x + 0.002f, y, x + 0.006f + ln, y - gl * 0.7f, 0.001f, 0.35f * G, US_MAT_LEAF);
		}
	}

	/* ---- lush: reeds on the near banks, scrub on the near cliffs, the foreground understorey, fireflies ---- */
	reeds(s, c, A, dens, G, winter, autumn);
	scrub(s, c, A, dens, G, winter, autumn);
	understorey(s, c, A, dens, G, winter, autumn);
	fireflies(s, c, A, dens, dayk, winter);

	/* ---- particles: needles, spray, petals / leaves, snow ---- */
	{
		/* winter: snow drifts down */
		float snowr = winter * (40.0f + 60.0f * dens) * (0.6f + 0.4f * s->lvl);
		int nsn = (int)(snowr * dt + us_rand(r));
		for (int k = 0; k < nsn && winter > 0.3f; k++) {
			part_t *p = spawn(s);
			p->kind = 3;
			p->x = us_rand(r) * A;
			p->y = -0.01f;
			p->vx = us_randr(r, -0.01f, 0.01f) + 0.02f * s->drift;
			p->vy = us_randr(r, 0.03f, 0.06f);
			p->life = 30.0f;
			p->mat = US_MAT_ACCENT;
		}
		for (int i = 0; i < MAX_PART; i++) {
			part_t *p = &s->pt[i];
			if (p->life <= 0)
				continue;
			p->life -= dt;
			p->age += dt;
			float fin = us_smooth(0.0f, 0.12f, p->age); /* everything thrown eases into view */
			if (p->kind == 1) { /* spray: thrown up, falls back */
				p->vy += 0.35f * dt;
				p->x += p->vx * dt;
				p->y += p->vy * dt;
				p->life -= dt * 0.8f;
				us_point(c, p->x, p->y, crisp ? 0.003f : 0.0014f, us_sat(p->life * 1.2f) * 0.8f * fin, US_MAT_WATER);
				continue;
			}
			if (p->kind == 3) {
				p->x += (p->vx + 0.006f * sinf(t + i)) * dt;
				p->y += p->vy * dt;
				if (p->y > 1.01f)
					p->life = 0;
				us_point(c, p->x, p->y, crisp ? 0.003f : 0.0015f, 0.6f * (1.0f - 0.6f * mist_at(s, p->x, p->y, A)), US_MAT_ACCENT);
				continue;
			}
			/* needles / petals / leaves: flutter down on the wind (a burst of needles slows quickly) */
			float drag = p->kind == 0 ? 0.18f : 1.2f;
			p->vy = us_approach(p->vy, 0.035f, drag, dt);
			p->vx = us_approach(p->vx, 0.03f * s->drift + 0.01f + 0.35f * s->fbow, drag * 1.2f, dt); /* carried on the gust */
			p->x += (p->vx + 0.01f * sinf(t * 2.0f + i)) * dt;
			p->y += p->vy * dt;
			p->ang += p->spin * dt;
			if (p->y > 1.02f)
				p->life = 0;
			float v = us_sat(p->life * 1.5f) * (p->kind == 0 ? 0.85f : 0.75f) * fin;
			float ca = cosf(p->ang) * p->len, sa = sinf(p->ang) * p->len;
			if (p->kind == 2 && !crisp)
				petal(c, p->x - ca * 0.5f, p->y - sa * 0.5f, p->ang, p->len * 1.2f, p->len * 0.45f, v, p->mat);
			else
				stroke(c, p->x - ca, p->y - sa, p->x + ca, p->y + sa, 0.0011f, v, p->mat);
		}
	}
}

const us_scene_vt us_scene_valley = {"valley", "Misty Valley", 0.0f, create, destroy, frame};
