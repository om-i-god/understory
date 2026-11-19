/* Understory scene: Rain — rain over a wet meadow at eye level; snow in winter.
 *
 * Back to front: drifting rain clouds (soft in Ink, posterised tone bands in Pixel) with a pale break where the
 * light comes through, a far ridge with fog banks along it, a treeline of conifers and round-headed trees along
 * the horizon, a lush hedgerow across the middle distance, then the meadow running toward us in perspective: a
 * brook meandering down to our feet between reed beds and mossy banks, a weeping willow leaning over it, stones
 * at its edges, grass in tussocks, wildflowers in drifts along the banks and round the puddles that nod when
 * drops strike them, rushes at the puddles' edges, and puddles holding the pale sky. Every drop has a depth:
 * far drops are short faint hairlines that vanish just under the horizon, near drops are long bright streaks that
 * fall the whole height of the frame. Where a drop lands in a puddle or the brook it opens a ripple ring (two
 * crests, flattened by perspective, clipped by the water); on open ground it throws up a little crown of
 * droplets. The puddles grow and merge as the world gets wetter and shrink as it dries.
 * Winter turns the drops into slow flakes that whiten the meadow, freeze the puddles, cap the trees and
 * build a drift along the foreground that buries the grass.
 *
 * Living detail: a crow on a mossy boulder by the brook, a frog on the lip of the near puddle, an orb web strung
 * between two rushes beaded with rain, drops gathering on the willow's strand tips and dripping off, mist lying
 * along the horizon. Foxgloves and ferns at the front corners, a blackbird working the turf (it hops, cocks its
 * head, stabs and hauls up a worm), a snail gliding over a flat stone with a silver trail, and mushrooms pushing
 * up at the stones' feet as the meadow gets wet (more in autumn).
 * Pixel: the meadow is laid in swathes of lusher grass and dark sodden hollows in perspective, with a wet
 * sheen at the horizon and a dark hedgerow.
 *
 * Audio: the music moves through the meadow as weather, never as a jolt (core flow signals):
 *        gust (kick + low end) -> the rain slants harder and its streaks lengthen; the grass, reeds, ferns,
 *                 foxgloves and the willow's curtain bow under it in a front that rolls across the field;
 *        ripple (snare + mids) -> the grass and reed tips shiver, the willow strands flutter;
 *        shimmer (hats + air) -> the drizzle glints, wet stones, the web, the beads and the snail's trail shine;
 *        level -> steady rain, a heavier, lighter sky and brighter water; swell -> the break in the clouds
 *        opens and its pale light lies on the puddles; sub -> the horizon mist; centroid -> light in the
 *        clouds; width -> the slant; low mids -> the frog's throat sac; bands 10..19 -> slow triple-crest
 *        rings, one puddle per band, so a melody rings across the field; hat bands 24..29 shake spray off the
 *        reed heads along the brook; level -> the brook runs faster.
 *        The hits only spawn things whose own motion is natural: a kick lets a sheet of heavy near rain go
 *        and a heavy drop into the near puddle (rings open on the others); a snare throws crowns of spray off
 *        the meadow and pocks the puddles, startles the frog in, the snail's horns, the blackbird off; a hat
 *        shakes the fattest bead off the willow; the first beat after a lull startles the crow into a loop.
 *        Silence keeps a light drizzle / a few flakes, a breathing frog, drifting mist.
 * Density: 0 = a sparse drizzle even at the loudest, 1 = a downpour.
 * World: reads season (snow), wind, moisture (puddle size), daylight; writes moisture + water_level.
 */
#include "../core/us_scene.h"
#include "../core/us_math.h"
#include <stdlib.h>
#include <string.h>

#define MAX_DROPS 2000
#define MAX_SPL 420
#define MAX_RINGS 240
#define MAX_PUD 10
#define MAX_TREES 46
#define MAX_TUFT 640
#define MAX_FLW 110   /* meadow flowers */
#define NREEDB 8      /* reed beds along the brook whose heads throw spray (hat bands) */
#define MAX_BEAD 48   /* raindrops beading on the willow's strand tips */
#define NWSTR 90      /* willow strands */
#define MAX_BLADES 110
#define NDRIFT 160
#define MAX_CROWN 128 /* snare: crowns of spray thrown up off the meadow */
#define MAX_GLINT 160 /* hats: drizzle catching the light */
#define NSTONE 14     /* stones along the track and by the puddles */
#define CFW 96
#define CFH 26
#define HZ 0.47f      /* horizon */
#define CLOUD_Y HZ    /* clouds (and a mist band) fill the sky down to the horizon */
#define SKY_WMAX 4096
#define NFOX 5        /* foxglove spikes at the front corners */
#define GND_MAX (640 * 400) /* pixel meadow tone cache */
#define US_MAT_SNOW US_MAT_ACCENT /* cream-white at the bright end of most palettes */

typedef struct {
	float u, y, z;   /* u = x / aspect; z = nearness 0 far .. 1 at the bottom edge */
	float vy, land, ph;
	float wx, wy, wr; /* where a flake was drawn last frame (wiped so flakes do not smear into comets) */
	uint8_t snow;
} drop_t;

typedef struct {
	float u, y, vx, vy, life, z;
} spl_t;

typedef struct {
	float u, y, rmax, age, life, z, flat;
	uint8_t kind; /* 0 raindrop, 1 a note (slow triple crest), 2 a heavy drop (big crown + jet) */
} ring_t;

typedef struct {
	float u, z, size, ph; /* a hollow in the ground where water collects */
} pud_t;

typedef struct {
	float u, z, age, life, size; /* a crown of spray off the ground (snare) */
} crown_t;

typedef struct {
	float u, y, z, life; /* a drizzle droplet catching the light (hats) */
} glint_t;

typedef struct {
	float u, h, lean;
	uint8_t kind; /* 0 conifer, 1 round-headed */
} tree_t;

typedef struct {
	float u, z, h, ph, nod, nodv;
	uint8_t kind; /* 0 buttercup, 1 campion, 2 ox-eye daisy */
} flw_t;

typedef struct {
	float u, z, h, side, nod, nv; /* a foxglove spike; side: which way its bells hang */
} fox_t;

typedef struct {
	int st, worm; /* 0 standing, 1 hopping, 2 stabbing for a worm, 3 flying to a new patch */
	float u, z, d, t, wait, cool, flick, ft, u0, u1, z0, z1;
} bbird_t;

typedef struct {
	int strand;   /* which willow strand it hangs from */
	float size;
} bead_t;

typedef struct {
	us_rng rng;
	int inited;
	flw_t fw[MAX_FLW];
	bead_t bd[MAX_BEAD];
	int nbd;
	float bead_acc, track_u0, track_u1, track_bend, bank_side; /* the brook's course; the willow + boulder bank */
	float wsx[NWSTR], wsy[NWSTR]; /* where each willow strand ended last frame (its tip: beads hang there) */
	float so; /* seed offset for terrain noise */
	drop_t d[MAX_DROPS];
	int nd;
	spl_t sp[MAX_SPL];
	int nsp;
	ring_t rg[MAX_RINGS];
	int nrg;
	pud_t pd[MAX_PUD];
	tree_t tr[MAX_TREES];
	float tu[MAX_TUFT], tz[MAX_TUFT];
	float bx[MAX_BLADES], bh[MAX_BLADES], bp[MAX_BLADES];
	float drift[NDRIFT];
	float cloud[CFW * CFH];
	float spawn_acc, rain_amt, wind_s, gust_t, cloud_t, snowfrac, snow_cov, heavy, wet, freeze;
	/* per-frame puddle geometry */
	float px[MAX_PUD], py[MAX_PUD], prx[MAX_PUD], pry[MAX_PUD];
	int npud;
	uint16_t sky_x[SKY_WMAX], sky_t[SKY_WMAX]; /* sky_blit column cache */
	uint16_t ridge_row[SKY_WMAX];              /* pixel clouds stop at the ridge */
	/* musical envelopes (real time) */
	float kprev, kgs, swell_s, cent_s, width_s, sub_s, lm_s, air_s, since_beat;
	/* this frame's flow: gust / ripple / shimmer (0..1 above idle), the gust lean, the ripple flutter, the clock */
	float gu, ri, sh, bow, rat, mclock;
	float bavg[US_NBANDS], bcool[US_NBANDS], pacc[MAX_PUD];
	float crown[NREEDB], crown_acc[NREEDB];
	float riv_t, mist_t;
	/* spawns: kick = a sheet of heavy rain + rings on every puddle; snare = crowns of spray off the meadow;
	 * shimmer = drizzle glinting in the air */
	crown_t cw[MAX_CROWN];
	int ncw;
	glint_t gl[MAX_GLINT];
	int ngl;
	float lvl_s, kfast, reed_rr, shiv, glint_acc;
	float stu[NSTONE], stz[NSTONE], sts[NSTONE];
	/* a crow on a mossy boulder: shuffles its wings, is startled into a loop by the drop */
	float crow_flap, crow_ft, crow_fly, crow_cool, crow_wing, crow_fdir;
	/* a frog at the near puddle: throat sac sings the low mids, leaps in on snare hits */
	int frog_st;
	float frog_t, frog_cool, frog_side, frog_th;
	/* more life, on its own random stream (so the rain's own randomness is unchanged) */
	us_rng lrng;
	fox_t fx[NFOX];
	float fox_glint;
	int fox_gb;
	float sn_u, sn_x, sn_d, sn_e, sn_et, sn_ph, sn_gl; /* the snail on its stone */
	bbird_t bb;
	uint8_t gnd[GND_MAX]; /* pixel meadow: tone class per pixel (static pattern, cached per canvas size) */
	int gnd_w, gnd_h;
} st_t;

static void *create(uint32_t seed)
{
	st_t *s = calloc(1, sizeof(*s));
	us_rng_seed(&s->rng, seed ^ 0x7261696eu);
	us_rng_seed(&s->lrng, seed ^ 0x6c696665u);
	s->so = us_rand(&s->rng) * 50.0f;
	return s;
}

static void destroy(void *p) { free(p); }

/* ---- fast hairlines (see river.c): Wu-style 1px AA in ink, Bresenham when crisp ---- */
static void hl(us_canvas *c, float ax, float ay, float bx, float by, float v, uint8_t mat)
{
	if (c->crisp) {
		us_line(c, ax, ay, bx, by, 0.001f, v, mat);
		return;
	}
	float x0 = ax * c->s - 0.5f, y0 = ay * c->s - 0.5f, x1 = bx * c->s - 0.5f, y1 = by * c->s - 0.5f;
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
	float g = dx != 0.0f ? (y1 - y0) / (x1 - x0) : 0.0f;
	float vv = v * sqrtf(1.0f + g * g) * 0.92f;
	int W = steep ? c->h : c->w, H = steep ? c->w : c->h;
	int i0 = (int)floorf(x0 + 0.5f), i1 = (int)floorf(x1 + 0.5f);
	if (i0 < 0) i0 = 0;
	if (i1 > W - 1) i1 = W - 1;
	if (i1 < i0) {
		if (x1 - x0 < 1.0f && i1 + 1 == i0)
			i1 = i0;
		else
			return;
	}
	for (int i = i0; i <= i1; i++) {
		float y = y0 + g * (i - x0);
		int j = (int)floorf(y);
		float f = y - j;
		if (j < -1 || j >= H)
			continue;
		float e = vv;
		if (i == i0 && i == i1)
			e *= us_clampf(x1 - x0, 0.3f, 1.0f);
		if (steep) {
			us_put(c, j, i, e * (1.0f - f), mat);
			us_put(c, j + 1, i, e * f, mat);
		} else {
			us_put(c, i, j, e * (1.0f - f), mat);
			us_put(c, i, j + 1, e * f, mat);
		}
	}
}

static void hpoly(us_canvas *c, const float *xy, int n, float v, uint8_t mat)
{
	for (int i = 0; i + 1 < n; i++)
		hl(c, xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], v, mat);
}

/* ellipse outline; only the arc between a0..a1 (radians) when partial */
static void ellipse(us_canvas *c, float x, float y, float rx, float ry, float a0, float a1, float v, uint8_t mat)
{
	float pts[2 * 33];
	int n = rx * c->s < 5.0f ? 8 : (rx * c->s < 20.0f ? 16 : 32);
	n = (int)(n * (a1 - a0) / US_TAU + 0.99f);
	if (n < 3)
		n = 3;
	for (int i = 0; i <= n; i++) {
		float a = a0 + (a1 - a0) * i / n;
		pts[2 * i] = x + cosf(a) * rx;
		pts[2 * i + 1] = y + sinf(a) * ry;
	}
	hpoly(c, pts, n + 1, v, mat);
}

/* bilinear blit of the low-res cloud field over the full width, rows 0..y1 (normalized). Row-separable
 * with a per-column cache and 8.8 fixed point: several times cheaper than the generic us_field over a
 * region this large (see pond.c's field_blit). */
static void sky_blit(us_canvas *c, const float *f, int fw, int fh, float gain, uint8_t mat, float y1n, uint16_t *bx,
		     uint16_t *bt)
{
	int tmp[CFW + 1];
	int H = (int)(y1n * c->s);
	if (H > c->h)
		H = c->h;
	int W = c->w < SKY_WMAX ? c->w : SKY_WMAX;
	float kx = (float)fw / c->w, ky = (float)fh / (y1n * c->s);
	for (int i = 0; i < W; i++) {
		float fx = (i + 0.5f) * kx - 0.5f;
		if (fx < 0)
			fx = 0;
		int ix = (int)fx;
		float tx = fx - ix;
		if (ix >= fw - 1) {
			ix = fw - 1;
			tx = 0;
		}
		bx[i] = (uint16_t)ix;
		bt[i] = (uint16_t)(tx * 256.0f + 0.5f);
	}
	for (int j = 0; j < H; j++) {
		float fy = (j + 0.5f) * ky - 0.5f;
		int iy = (int)floorf(fy);
		float ty = fy - iy;
		int y0 = iy < 0 ? 0 : (iy >= fh ? fh - 1 : iy), yb = iy + 1 >= fh ? fh - 1 : (iy + 1 < 0 ? 0 : iy + 1);
		const float *r0 = f + y0 * fw, *r1 = f + yb * fw;
		int any = 0;
		for (int i = 0; i < fw; i++) {
			tmp[i] = (int)((r0[i] + (r1[i] - r0[i]) * ty) * gain * 255.0f * 256.0f);
			any |= tmp[i] > 0;
		}
		if (!any)
			continue;
		tmp[fw] = tmp[fw - 1];
		uint8_t *ink = c->ink + (size_t)j * c->w, *mt = c->mat + (size_t)j * c->w;
		for (int i = 0; i < W; i++) {
			int ix = bx[i], a0 = tmp[ix];
			int iv = (a0 + (((tmp[ix + 1] - a0) * bt[i]) >> 8)) >> 8;
			if (iv > 255)
				iv = 255;
			if (iv > ink[i]) {
				ink[i] = (uint8_t)iv;
				mt[i] = mat;
			}
		}
	}
}

/* pixel styles: a silhouette darker than what is behind it (the MAX blend can only brighten), so write it */
static void fill_dark(us_canvas *c, const float *xy, int n, uint8_t ink, uint8_t mat)
{
	float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
	for (int i = 0; i < n; i++) {
		x0 = fminf(x0, xy[2 * i]);
		x1 = fmaxf(x1, xy[2 * i]);
		y0 = fminf(y0, xy[2 * i + 1]);
		y1 = fmaxf(y1, xy[2 * i + 1]);
	}
	int px0 = (int)floorf(x0 * c->s), px1 = (int)ceilf(x1 * c->s), py0 = (int)floorf(y0 * c->s), py1 = (int)ceilf(y1 * c->s);
	for (int py = py0 < 0 ? 0 : py0; py <= py1 && py < c->h; py++)
		for (int px = px0 < 0 ? 0 : px0; px <= px1 && px < c->w; px++) {
			float X = (px + 0.5f) / c->s, Y = (py + 0.5f) / c->s;
			int in = 0;
			for (int i = 0, j = n - 1; i < n; j = i++) {
				float yi = xy[2 * i + 1], yj = xy[2 * j + 1];
				if ((yi > Y) != (yj > Y) && X < xy[2 * j] + (xy[2 * i] - xy[2 * j]) * (Y - yj) / (yi - yj))
					in = !in;
			}
			if (in) {
				size_t o = (size_t)py * c->w + px;
				c->ink[o] = ink;
				c->mat[o] = mat;
			}
		}
}

/* pixel styles: an overwriting disc (a silhouette darker than the field behind it) */
static void dark_disc(us_canvas *c, float x, float y, float r, uint8_t ink, uint8_t mat)
{
	int x0 = (int)floorf((x - r) * c->s), x1 = (int)ceilf((x + r) * c->s);
	int y0 = (int)floorf((y - r) * c->s), y1 = (int)ceilf((y + r) * c->s);
	float r2 = r * r * c->s * c->s;
	for (int py = y0 < 0 ? 0 : y0; py <= y1 && py < c->h; py++)
		for (int px = x0 < 0 ? 0 : x0; px <= x1 && px < c->w; px++) {
			float dx = px + 0.5f - x * c->s, dy = py + 0.5f - y * c->s;
			if (dx * dx + dy * dy <= r2) {
				c->ink[(size_t)py * c->w + px] = ink;
				c->mat[(size_t)py * c->w + px] = mat;
			}
		}
}

static void dark_line(us_canvas *c, float ax, float ay, float bx, float by, uint8_t ink, uint8_t mat)
{
	float dx = (bx - ax) * c->s, dy = (by - ay) * c->s;
	int n = (int)ceilf(fmaxf(fabsf(dx), fabsf(dy))) + 1;
	for (int i = 0; i <= n; i++) {
		int px = (int)(ax * c->s + dx * i / n), py = (int)(ay * c->s + dy * i / n);
		if ((unsigned)px < (unsigned)c->w && (unsigned)py < (unsigned)c->h) {
			c->ink[(size_t)py * c->w + px] = ink;
			c->mat[(size_t)py * c->w + px] = mat;
		}
	}
}

/* ---- lush growth: dark-filled masses with a fine lit rim (Ink), solid silhouettes (Pixel) ---- */

/* an overwriting span-filled polygon (darker than what is behind it), one span per crossing pair per row */
static void fill_span(us_canvas *c, const float *xy, int n, float v, uint8_t mat)
{
	if (n < 3 || n > 48)
		return;
	float y0 = 1e9f, y1 = -1e9f;
	for (int i = 0; i < n; i++) {
		y0 = fminf(y0, xy[2 * i + 1]);
		y1 = fmaxf(y1, xy[2 * i + 1]);
	}
	int j0 = (int)floorf(y0 * c->s), j1 = (int)ceilf(y1 * c->s);
	if (j0 < 0)
		j0 = 0;
	if (j1 > c->h - 1)
		j1 = c->h - 1;
	uint8_t iv = (uint8_t)(us_sat(v) * 255.0f + 0.5f);
	for (int j = j0; j <= j1; j++) {
		float yc = (j + 0.5f) / c->s, xs[48];
		int k = 0;
		for (int i = 0; i < n; i++) {
			int i2 = i + 1 == n ? 0 : i + 1;
			float ay = xy[2 * i + 1], by = xy[2 * i2 + 1];
			if ((ay <= yc) != (by <= yc))
				xs[k++] = (xy[2 * i] + (yc - ay) * (xy[2 * i2] - xy[2 * i]) / (by - ay)) * c->s;
		}
		for (int a = 1; a < k; a++)
			for (int b = a; b > 0 && xs[b - 1] > xs[b]; b--) {
				float tq = xs[b];
				xs[b] = xs[b - 1];
				xs[b - 1] = tq;
			}
		uint8_t *ink = c->ink + (size_t)j * c->w, *mt = c->mat + (size_t)j * c->w;
		for (int q = 0; q + 1 < k; q += 2) {
			int i0 = (int)ceilf(xs[q] - 0.5f), i1 = (int)floorf(xs[q + 1] - 0.5f);
			if (i0 < 0)
				i0 = 0;
			if (i1 > c->w - 1)
				i1 = c->w - 1;
			if (i1 < i0)
				continue;
			memset(ink + i0, iv, (size_t)(i1 - i0 + 1));
			memset(mt + i0, mat, (size_t)(i1 - i0 + 1));
		}
	}
}

/* an overwriting disc, one span per row */
static void fill_disc(us_canvas *c, float x, float y, float r, float v, uint8_t mat)
{
	float rr = r * c->s, cx = x * c->s, cy = y * c->s;
	if (!(rr > 0) || rr > 4096)
		return;
	uint8_t iv = (uint8_t)(us_sat(v) * 255.0f + 0.5f);
	int j0 = (int)floorf(cy - rr), j1 = (int)ceilf(cy + rr);
	if (j0 < 0)
		j0 = 0;
	if (j1 > c->h - 1)
		j1 = c->h - 1;
	for (int j = j0; j <= j1; j++) {
		float dy = j + 0.5f - cy, q2 = rr * rr - dy * dy;
		if (q2 <= 0)
			continue;
		float hw = sqrtf(q2);
		int a = (int)ceilf(cx - hw - 0.5f), b = (int)floorf(cx + hw - 0.5f);
		if (a < 0)
			a = 0;
		if (b > c->w - 1)
			b = c->w - 1;
		if (a > b)
			continue;
		memset(c->ink + (size_t)j * c->w + a, iv, (size_t)(b - a + 1));
		memset(c->mat + (size_t)j * c->w + a, mat, (size_t)(b - a + 1));
	}
}

static uint32_t hsh(uint32_t x)
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}
static float hf(uint32_t x) { return (float)(hsh(x) & 0xffffff) / 16777216.0f; }

/* the gust lean at x: a front that rolls across the meadow with the music clock (a travelling wave) */
static float gust_at(const st_t *st, float x)
{
	return st->bow * (0.55f + 0.45f * sinf(x * 5.0f - st->mclock * 4.0f));
}

/* how far a plant at x leans: the wind's own wander, the gust front, the ripple's flutter */
static float sway_at(const st_t *st, float x, float k)
{
	return us_noise2(x * 2.0f - st->gust_t * 0.6f, k) * (0.03f + 0.16f * st->wind_s) + gust_at(st, x) + 0.3f * st->rat;
}

/* a clump of reeds or rushes: a fan of long blades, filled dark, the outline lit; under rain on the gust they
 * bow (the tips drop as well as lean) */
static void reed_clump(st_t *st, us_canvas *c, float x, float yb, float h, float spread, int nb, uint32_t seed,
		       float fillv, float rimv, uint8_t fm, int heads)
{
	if (nb > 18)
		nb = 18;
	float pts[2 * 40];
	int n = 0;
	pts[2 * n] = x - spread, pts[2 * n + 1] = yb + 0.002f, n++;
	float sw = sway_at(st, x, (seed & 1023) * 0.01f);
	float bowd = 0.6f * fabsf(gust_at(st, x)) * (0.4f + st->rain_amt);
	float hx[18], hy[18];
	for (int b = 0; b < nb; b++) {
		uint32_t hh = hsh(seed + b * 977u);
		float f = (b + 0.5f) / nb;
		float bx = x + (f - 0.5f) * 2.0f * spread;
		float bh = h * (0.55f + 0.45f * hf(hh)) * (1.0f - 0.5f * fabsf(f - 0.5f));
		float lean = (f - 0.5f) * 0.7f + 1.4f * sw + (hf(hh + 1) - 0.5f) * 0.25f + 0.6f * st->rat * sinf(b * 2.1f + st->mclock * 5.0f);
		float tx = bx + lean * bh, ty = yb - bh * (1.0f - bowd * (0.5f + 0.5f * hf(hh + 3)));
		if (b > 0)
			pts[2 * n] = bx - spread / nb, pts[2 * n + 1] = yb - bh * (0.12f + 0.15f * hf(hh + 2)), n++;
		pts[2 * n] = tx, pts[2 * n + 1] = ty, n++;
		hx[b] = tx, hy[b] = ty;
	}
	pts[2 * n] = x + spread, pts[2 * n + 1] = yb + 0.002f, n++;
	fill_span(c, pts, n, fillv, fm);
	hpoly(c, pts, n, rimv, US_MAT_LEAF);
	if (heads) /* a few rush seed-heads near the tips */
		for (int b = 1; b < nb; b += 4) {
			float hr = 0.0012f + 0.012f * h;
			us_point(c, hx[b], hy[b] + hr, c->crisp ? 0.0015f : hr * 0.3f, rimv * 1.2f, US_MAT_STEM);
		}
}

/* a fern: arching fronds from a crown, each a leafy outline filled dark, rimmed, with a lit midrib */
static void fern(st_t *st, us_canvas *c, float x, float yb, float sz, uint32_t seed, float fillv, float rimv, uint8_t fm)
{
	int nf = 5 + (int)(3 * hf(seed));
	for (int fi = 0; fi < nf; fi++) {
		uint32_t h = hsh(seed + fi * 7919u);
		float f = nf > 1 ? (float)fi / (nf - 1) : 0.5f;
		float ang = -US_PI * (0.8f - 0.6f * f) + (hf(h) - 0.5f) * 0.2f;
		float L = sz * (0.75f + 0.35f * hf(h + 1)) * (1.0f - 0.25f * fabsf(f - 0.5f));
		float sw = sway_at(st, x + cosf(ang) * L * 0.5f, (seed & 255) * 0.03f + fi);
		float bowd = 0.5f * fabsf(gust_at(st, x)) * (0.4f + st->rain_amt);
		enum { NP = 11 };
		float rx[NP + 1], ry[NP + 1], nx[NP + 1], ny[NP + 1];
		float side = cosf(ang) > 0 ? 1.0f : -1.0f;
		for (int k = 0; k <= NP; k++) {
			float u = (float)k / NP;
			float a2 = ang + side * (1.1f + bowd) * u * u + 1.2f * sw * u + 0.2f * st->rat * u * sinf(fi * 1.7f + st->mclock * 4.0f);
			float dx = cosf(a2), dy = sinf(a2);
			if (k == 0)
				rx[0] = x, ry[0] = yb;
			else
				rx[k] = rx[k - 1] + dx * L / NP, ry[k] = ry[k - 1] + dy * L / NP;
			nx[k] = -dy, ny[k] = dx;
		}
		float pts[2 * 48];
		int n = 0;
		pts[2 * n] = rx[0], pts[2 * n + 1] = ry[0], n++;
		for (int k = 1; k < NP; k++) {
			float u = (float)k / NP, pl = L * 0.14f * sinf(US_PI * (0.1f + 0.9f * u)) * (1.0f - 0.35f * u);
			pts[2 * n] = rx[k], pts[2 * n + 1] = ry[k], n++;
			pts[2 * n] = rx[k] - nx[k] * pl + ny[k] * pl * 0.5f, pts[2 * n + 1] = ry[k] - ny[k] * pl - nx[k] * pl * 0.5f, n++;
		}
		pts[2 * n] = rx[NP], pts[2 * n + 1] = ry[NP], n++;
		for (int k = NP - 1; k >= 1; k--) {
			float u = (float)k / NP, pl = L * 0.14f * sinf(US_PI * (0.1f + 0.9f * u)) * (1.0f - 0.35f * u);
			pts[2 * n] = rx[k] + nx[k] * pl + ny[k] * pl * 0.5f, pts[2 * n + 1] = ry[k] + ny[k] * pl - nx[k] * pl * 0.5f, n++;
			pts[2 * n] = rx[k], pts[2 * n + 1] = ry[k], n++;
		}
		for (int k = 1; k < NP; k++) { /* filled pinna by pinna: each quad spans only its own rows */
			int il = 2 * k, ir = n - 2 * k;
			float q[8] = {rx[k - 1], ry[k - 1], pts[2 * il], pts[2 * il + 1], rx[k + 1], ry[k + 1], pts[2 * ir], pts[2 * ir + 1]};
			fill_span(c, q, 4, fillv, fm);
		}
		float rv = rimv * (0.85f + 0.3f * st->sh * sinf(fi * 2.3f + st->mclock * 3.0f));
		float mid[2 * (NP + 1)];
		for (int k = 0; k <= NP; k++)
			mid[2 * k] = rx[k], mid[2 * k + 1] = ry[k];
		if (!c->crisp)
			hpoly(c, pts, n, rv * 0.6f, US_MAT_LEAF);
		hpoly(c, mid, NP + 1, rv, US_MAT_LEAF);
	}
}

/* a band of tussocky grass along the bottom edge: clumps of pointed blades, filled dark, the tips rimmed */
static void sward_front(st_t *st, us_canvas *c, float A, float y0, float hgt, int ntip, float fillv, float rimv, int fill_ok,
			uint32_t seed)
{
	enum { CH = 9 };
	float bowd = 0.6f * (0.4f + st->rain_amt);
	for (int c0 = 0; c0 < ntip; c0 += CH) {
		int c1 = c0 + CH < ntip ? c0 + CH : ntip;
		float pts[2 * 40], rim[2 * 24];
		int n = 0, nr = 0;
		for (int k = c0; k <= c1; k++) {
			uint32_t h = hsh((uint32_t)k * 2654435761u + seed);
			float u = (float)k / ntip, gx = u * A;
			float clump = 0.5f + 0.5f * us_noise2(u * 14.0f, 7.7f + (seed & 15));
			float notch = hgt * (0.1f + 0.35f * clump * hf(h + 9));
			pts[2 * n] = gx, pts[2 * n + 1] = y0 - notch, n++;
			rim[2 * nr] = gx, rim[2 * nr + 1] = y0 - notch, nr++;
			if (k == c1)
				break;
			float um = (k + 0.25f + 0.5f * hf(h)) / ntip, tx = um * A;
			float th = hgt * (0.3f + 1.1f * clump) * (0.55f + 0.6f * hf(h + 3));
			float g = gust_at(st, tx);
			float lean = sway_at(st, tx, 40.0f + hf(h + 1) * 9.0f) * 1.6f + 3.0f * st->rat + (hf(h + 4) - 0.5f) * 0.5f;
			pts[2 * n] = tx + lean * th, pts[2 * n + 1] = y0 - th * (1.0f - bowd * fabsf(g)), n++;
			rim[2 * nr] = pts[2 * n - 2], rim[2 * nr + 1] = pts[2 * n - 1], nr++;
		}
		for (int k = c1; k >= c0 && n < 40; k -= 2)
			pts[2 * n] = (float)k / ntip * A, pts[2 * n + 1] = 1.01f, n++;
		if (n < 40 && ((c1 - c0) & 1))
			pts[2 * n] = (float)c0 / ntip * A, pts[2 * n + 1] = 1.01f, n++;
		if (fill_ok)
			fill_span(c, pts, n, fillv, US_MAT_LEAF);
		hpoly(c, rim, nr, rimv * (0.85f + 0.3f * st->sh * sinf(c0 * 1.7f + st->mclock * 3.0f)), US_MAT_LEAF);
	}
}

/* ---- landscape ---- */
static float ridge_y(const st_t *st, float u) { return HZ - 0.06f - 0.05f * us_fbm2(u * 2.2f + st->so, 1.3f, 3); }
static float ground_y(float z) { return HZ + (1.0f - HZ) * z; }
static float drift_at(const st_t *st, float u)
{
	float f = us_clampf(u, 0, 1) * (NDRIFT - 1);
	int i = (int)f;
	if (i >= NDRIFT - 1)
		return st->drift[NDRIFT - 1];
	return us_lerp(st->drift[i], st->drift[i + 1], f - i);
}

/* the brook: it meanders from the horizon down to our feet (x in normalized units). track_w is the width of
 * the low ground it runs through (the banks, reed beds and flowers keep to it); brook_hw its water's half-width */
static float track_x(const st_t *st, float A, float z)
{
	/* meanders laid out on the ground (a lateral swing per metre of distance), so perspective tightens them
	 * toward the horizon */
	float d = 1.0f / (z + 0.08f);
	return A * (us_lerp(st->track_u1, st->track_u0, z) + 0.5f * st->track_bend * sinf(US_PI * z)) +
	       z * (0.2f * sinf(2.1f * d + st->so) + 0.07f * sinf(5.3f * d + 1.7f * st->so));
}
static float track_w(float z) { return 0.46f * z; }
/* the water's half-width: it narrows over riffles and widens into slow pools */
static float brook_hw(float z) { return (0.004f + 0.065f * z) * (0.85f + 0.4f * us_noise2(z * 7.0f, 3.7f)); }

/* 4x4 Bayer matrix for dithered pixel clouds */
static const uint8_t bayer4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

static void init_scene(st_t *st, const us_ctx *ctx)
{
	us_rng *r = &st->rng;
	float winter = us_world_winter(ctx->w);
	/* memory: open onto whatever snow the season has laid down, and puddles as wet as the world is */
	st->snow_cov = us_smooth(0.5f, 0.95f, winter) * 0.85f;
	for (int i = 0; i < NDRIFT; i++)
		st->drift[i] = st->snow_cov * 0.07f * (0.7f + 0.3f * us_noise2(i * 0.09f, 4.0f + st->so));
	st->snowfrac = us_smooth(0.35f, 0.65f, winter);
	st->freeze = us_smooth(0.6f, 0.9f, winter);
	st->rain_amt = us_sat(0.15f + ctx->w->moisture * 0.4f);
	st->wet = us_sat(ctx->w->moisture);
	/* treeline: groves of conifers and round-headed trees along the horizon */
	float grove[4] = {us_randr(r, 0.02f, 0.22f), us_randr(r, 0.3f, 0.48f), us_randr(r, 0.55f, 0.75f), us_randr(r, 0.8f, 0.98f)};
	for (int i = 0; i < MAX_TREES; i++) {
		tree_t *t = &st->tr[i];
		float gc = grove[i % 4];
		int lone = i % 5 == 4;
		t->u = lone ? us_rand(r) : us_clampf(gc + us_randn(r) * 0.05f, 0.0f, 1.0f);
		t->kind = us_rand(r) < 0.3f;
		t->h = us_randr(r, 0.035f, 0.1f) * (lone ? 0.7f : 1.0f) * (t->kind ? 0.8f : 1.0f);
		t->lean = us_randr(r, -0.04f, 0.04f);
	}
	/* puddles: spread across the meadow, more toward the front */
	float A = ctx->aspect;
	for (int i = 0; i < MAX_PUD; i++) {
		pud_t *p = &st->pd[i];
		p->size = us_randr(r, 0.6f, 1.15f);
		p->ph = us_rand(r) * 10.0f;
		/* keep hollows apart even at their wettest, so rims never cross */
		for (int tries = 0; tries < 40; tries++) {
			float gu = 0.23f + 0.618034f * (i + tries * 0.37f);
			p->u = 0.06f + 0.88f * (gu - floorf(gu));
			p->z = us_randr(r, 0.12f, 0.92f);
			float rx = (0.045f + 0.25f * p->z) * p->size * 1.3f, ry = rx * (0.08f + 0.26f * p->z);
			int ok = 1;
			for (int k = 0; k < i && ok; k++) {
				const pud_t *q = &st->pd[k];
				float qrx = (0.045f + 0.25f * q->z) * q->size * 1.3f, qry = qrx * (0.08f + 0.26f * q->z);
				float dx = fabsf(p->u - q->u) * A, dy = fabsf(ground_y(p->z) - ground_y(q->z));
				if (dx < (rx + qrx) * 1.05f && dy < (ry + qry) * 1.4f)
					ok = 0;
			}
			if (ok)
				break;
		}
	}
	/* grass grows in tussocks and swathes, not an even scatter: keep a spot mostly where the noise is high */
	for (int i = 0; i < MAX_TUFT; i++) {
		for (int tries = 0; tries < 12; tries++) {
			st->tu[i] = us_rand(r);
			st->tz[i] = us_rand(r);
			float zz = 0.02f + 0.98f * powf(st->tz[i], 1.35f);
			float n = us_fbm2(st->tu[i] * 7.0f * A, zz * 9.0f + st->so, 2);
			if (n > 0.05f || us_rand(r) < 0.12f)
				break;
		}
	}
	st->track_u0 = us_randr(r, 0.28f, 0.72f);
	st->track_u1 = us_randr(r, 0.4f, 0.6f);
	st->track_bend = us_randr(r, -0.12f, 0.12f);
	st->bank_side = us_rand(r) < 0.5f ? -1.0f : 1.0f;
	st->frog_side = us_rand(r) < 0.5f ? -1.0f : 1.0f;
	st->crow_cool = 6.0f;
	/* wildflowers in drifts: along the open verge of the track, round the near puddles, and a few patches;
	 * each drift is mostly one kind */
	float cu[6], cz[6];
	uint8_t ck[6];
	for (int k = 0; k < 6; k++) {
		const pud_t *p = &st->pd[(k * 3 + 1) % MAX_PUD];
		cz[k] = k < 3 ? us_clampf(p->z + us_randr(r, -0.04f, 0.06f), 0.15f, 0.95f) : us_randr(r, 0.25f, 0.95f);
		cu[k] = k < 3 ? p->u + (us_rand(r) < 0.5f ? -1.0f : 1.0f) * (0.06f + 0.2f * cz[k]) : us_rand(r);
		ck[k] = (uint8_t)(us_rand(r) * 3.0f);
	}
	for (int i = 0; i < MAX_FLW; i++) {
		flw_t *f = &st->fw[i];
		int grp = i % 10;
		if (grp < 4) { /* along the brook's banks, the side away from the willow */
			f->z = 0.12f + 0.86f * sqrtf(us_rand(r));
			f->u = (track_x(st, A, f->z) - st->bank_side * track_w(f->z) * us_randr(r, 0.3f, 0.7f)) / A;
			f->kind = (uint8_t)(us_rand(r) < 0.6f ? 2 : us_rand(r) * 3.0f);
		} else if (grp < 9) {
			int k = (int)(us_rand(r) * 6.0f) % 6;
			f->z = us_clampf(cz[k] + us_randn(r) * 0.05f, 0.1f, 0.99f);
			f->u = cu[k] + us_randn(r) * (0.02f + 0.05f * f->z);
			f->kind = us_rand(r) < 0.8f ? ck[k] : (uint8_t)(us_rand(r) * 3.0f);
		} else {
			f->z = 0.12f + 0.86f * sqrtf(us_rand(r));
			f->u = us_rand(r);
			f->kind = (uint8_t)(us_rand(r) * 3.0f);
		}
		if (f->kind > 2)
			f->kind = 2;
		f->h = us_randr(r, 0.55f, 1.0f);
		f->ph = us_rand(r) * US_TAU;
		f->nod = f->nodv = 0;
	}
	/* stones: at the brook's edges, and lying at the rims of the hollows */
	for (int i = 0; i < NSTONE; i++) {
		if (i < 8) {
			float z = 0.15f + 0.85f * us_rand(r);
			float sd = us_rand(r) < 0.5f ? -1.0f : 1.0f;
			st->stz[i] = z;
			st->stu[i] = (track_x(st, A, z) + sd * (brook_hw(z) + 0.006f * z) * us_randr(r, 1.0f, 1.3f)) / A;
		} else {
			const pud_t *p = &st->pd[i % MAX_PUD];
			st->stz[i] = us_clampf(p->z + 0.02f, 0.1f, 1.0f);
			st->stu[i] = p->u + (us_rand(r) < 0.5f ? -1.0f : 1.0f) * (0.045f + 0.25f * p->z) * p->size * 1.35f / A;
		}
		st->sts[i] = us_randr(r, 0.6f, 1.3f);
	}
	/* foxgloves at the front corners, the snail's stone on the roomier side of the track, the blackbird */
	{
		us_rng *lr = &st->lrng;
		for (int k = 0; k < NFOX; k++) {
			fox_t *f = &st->fx[k];
			int left = (k & 1) == 0;
			f->u = left ? us_randr(lr, 0.015f, 0.15f) : us_randr(lr, 0.85f, 0.985f);
			f->z = us_randr(lr, 0.9f, 1.0f);
			f->h = us_randr(lr, 0.19f, 0.29f);
			f->side = left ? 1.0f : -1.0f;
			f->nod = f->nv = 0.0f;
		}
		float tu = track_x(st, A, 0.72f) / A;
		/* the roomier side of the track, clear of every hollow even at its wettest */
		float best = -1e9f;
		for (int tries = 0; tries < 24; tries++) {
			float u = tu < 0.5f ? us_randr(lr, 0.6f, 0.92f) : us_randr(lr, 0.08f, 0.4f);
			float room = 1e9f;
			for (int k = 0; k < MAX_PUD; k++) {
				const pud_t *p = &st->pd[k];
				float rx = (0.045f + 0.25f * p->z) * p->size * 1.3f, ry = rx * (0.08f + 0.26f * p->z);
				float dx = fabsf(u - p->u) * A - rx - 0.07f, dy = fabsf(ground_y(0.72f) - ground_y(p->z)) - ry - 0.03f;
				float d = fmaxf(dx, dy);
				if (d < room)
					room = d;
			}
			float dt0 = fabsf(u * A - track_x(st, A, 0.72f)) - track_w(0.72f) * 0.7f - 0.07f;
			if (dt0 < room)
				room = dt0;
			if (room > best) {
				best = room;
				st->sn_u = u;
			}
		}
		st->sn_x = 0.0f;
		st->sn_d = us_rand(lr) < 0.5f ? -1.0f : 1.0f;
		st->sn_e = st->sn_et = 1.0f;
		st->bb.u = us_randr(lr, 0.3f, 0.7f);
		st->bb.z = us_randr(lr, 0.5f, 0.7f);
		st->bb.d = us_rand(lr) < 0.5f ? -1.0f : 1.0f;
		st->bb.wait = 1.0f;
	}
	for (int i = 0; i < MAX_BLADES; i++) {
		st->bx[i] = us_rand(r);
		st->bh[i] = us_randr(r, 0.25f, 1.0f);
		st->bp[i] = us_rand(r) * 20.0f;
	}
	st->inited = 1;
}

static void spawn_drop(st_t *st, float A, float slant, float sheet_t, int top)
{
	if (st->nd >= MAX_DROPS)
		return;
	us_rng *r = &st->rng;
	drop_t *d = &st->d[st->nd];
	d->snow = us_rand(r) < st->snowfrac;
	/* nearness: uniform in distance, biased a little toward the front */
	float dist = 1.0f + 22.0f * powf(us_rand(r), 1.6f);
	d->z = 1.0f / dist;
	d->ph = us_rand(r) * US_TAU;
	/* sheets of heavier rain sweep across with the gusts: thin out the gaps between them */
	float x = 0;
	for (int k = 0; k < 4; k++) {
		x = us_randr(r, -slant * (d->snow ? 0.4f : 1.0f) - 0.02f, A + 0.02f);
		float sh = 0.5f + 0.5f * us_noise2(x * 1.3f - sheet_t, st->so + 2.0f);
		if (us_rand(r) < 0.35f + 0.65f * sh)
			break;
	}
	d->u = x / A;
	d->wr = 0;
	d->land = ground_y(d->z);
	d->y = top ? us_randr(r, -0.12f, -0.01f) : us_randr(r, -0.05f, d->land);
	if (d->snow)
		d->vy = (0.04f + 0.11f * d->z) * us_randr(r, 0.8f, 1.2f);
	else
		d->vy = (0.55f + 1.6f * d->z) * us_randr(r, 0.9f, 1.1f) * (1.0f + 0.35f * st->heavy);
	st->nd++;
}

static ring_t *add_ring(st_t *st, float u, float y, float z, float rmax)
{
	if (st->nrg >= MAX_RINGS || rmax < 0.002f)
		return NULL;
	ring_t *g = &st->rg[st->nrg++];
	g->kind = 0;
	g->u = u;
	g->y = y;
	g->z = z;
	g->rmax = rmax;
	g->flat = 0.1f + 0.3f * z;
	g->age = 0;
	g->life = 0.7f + 0.9f * z;
	return g;
}

/* a ring somewhere inside puddle k (kind 1 = a note, 2 = a heavy drop), never past its rim */
static void pud_ring(st_t *st, int k, float A, float size, uint8_t kind)
{
	us_rng *r = &st->rng;
	float ang = us_rand(r) * US_TAU, rad = 0.55f * sqrtf(us_rand(r));
	float x = st->px[k] + cosf(ang) * rad * st->prx[k], y = st->py[k] + sinf(ang) * rad * st->pry[k];
	float z = st->pd[k].z;
	ring_t *g = add_ring(st, x / A, y, z, fminf((1.0f - rad) * st->prx[k], st->prx[k] * size));
	if (!g)
		return;
	g->kind = kind;
	if (kind == 1)
		g->life = 1.3f + 0.9f * z;
	else if (kind == 3)
		g->life = 0.8f + 0.5f * z;
	else if (kind == 4) { /* a snare dimple: quick, with its little crown */
		g->life = 0.3f + 0.25f * z;
		g->kind = 0;
	}
	else if (kind == 2) {
		g->life = 1.1f + 0.9f * z;
		if (st->nsp < MAX_SPL - 6)
			for (int i = 0; i < 5; i++) {
				spl_t *s = &st->sp[st->nsp++];
				s->u = x / A;
				s->y = y;
				s->z = z;
				s->vx = us_randr(r, -0.25f, 0.25f) * z;
				s->vy = -us_randr(r, 0.3f, 0.5f) * z;
				s->life = 1.0f;
			}
	}
}

static void splash(st_t *st, float u, float y, float z, float vx, int n)
{
	us_rng *r = &st->rng;
	for (int k = 0; k < n && st->nsp < MAX_SPL; k++) {
		spl_t *s = &st->sp[st->nsp++];
		s->u = u;
		s->y = y;
		s->z = z;
		s->vx = us_randr(r, -0.16f, 0.16f) * z + vx * 0.08f;
		s->vy = -us_randr(r, 0.12f, 0.32f) * z;
		s->life = 1.0f;
	}
}

/* ---- life in the wet meadow: foxgloves, a snail on a flat stone, a blackbird working the turf, mushrooms ---- */

/* the snail's flat stone, near the front, on the side away from the frog's puddle */
static void slab_geom(const st_t *st, float A, float *x, float *y, float *hw, float *hh)
{
	float z = 0.72f;
	*x = st->sn_u * A;
	*y = ground_y(z);
	*hw = 0.065f;
	*hh = 0.024f;
}

/* top surface of the slab at x (flat in the middle, rounding off at the ends) */
static float slab_top(float sx, float sy, float hw, float hh, float x)
{
	float q = (x - sx) / hw;
	q = q * q;
	return sy - hh * (q < 1.0f ? sqrtf(sqrtf(1.0f - q * q)) : 0.0f);
}

static void draw_slab(us_canvas *c, float sx, float sy, float hw, float hh, float v, float hv, uint8_t m)
{
	float pts[2 * 25];
	for (int i = 0; i <= 24; i++) {
		float x = sx - hw + 2.0f * hw * i / 24.0f;
		pts[2 * i] = x;
		pts[2 * i + 1] = slab_top(sx, sy, hw, hh, x);
	}
	if (c->crisp) {
		for (int i = 0; i < 24; i++) {
			us_tri(c, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], pts[2 * i], sy, v, m);
			us_tri(c, pts[2 * i + 2], pts[2 * i + 3], pts[2 * i + 2], sy, pts[2 * i], sy, v, m);
		}
		us_line(c, sx - hw * 0.6f, slab_top(sx, sy, hw, hh, sx) + 0.6f / c->s, sx + hw * 0.4f, slab_top(sx, sy, hw, hh, sx) + 0.6f / c->s,
			0.001f, hv, US_MAT_WATER);
	} else {
		hpoly(c, pts, 25, v, m);
		hl(c, sx - hw, sy, sx + hw, sy, v * 0.6f, m);
		/* a crack and the wet sheen along the top */
		hl(c, sx + hw * 0.2f, sy - hh * 0.95f, sx + hw * 0.32f, sy - hh * 0.35f, v * 0.5f, m);
		hl(c, sx - hw * 0.55f, sy - hh * 0.88f, sx + hw * 0.1f, sy - hh * 0.95f, hv, US_MAT_WATER);
	}
}

/* foxgloves: one-sided spikes of hanging bells at the front corners; they nod on the kick, shiver on the
 * snare, a drop glints on a bell lip with each hat. Bells in spring/summer, seed pods in autumn, gone in snow */
static void draw_foxgloves(st_t *st, const us_ctx *ctx, us_canvas *c, float A, float snowy, float gust, float dt)
{
	us_world *w = ctx->w;
	float sp = us_world_season_w(w, 0), su = us_world_season_w(w, 1), au = us_world_season_w(w, 2);
	float show = 1.0f - us_smooth(0.2f, 0.5f, snowy);
	if (show < 0.05f)
		return;
	float bloom = us_sat(0.8f * sp + 1.2f * su + 0.3f * au);
	int pods = au > 0.55f;
	int crisp = c->crisp;
	float t = (float)ctx->t;
	int n = 3 + (int)(ctx->p->density * (NFOX - 3) + 0.5f);
	for (int k = 0; k < n && k < NFOX; k++) {
		fox_t *f = &st->fx[k];
		float x = f->u * A, by = ground_y(f->z);
		float H = f->h * show;
		/* a damped spring: the wind leans it and the gust bows it right over, the ripple shivers it */
		float tgt = (0.06f + 0.5f * st->wind_s * (0.5f + gust)) * (0.7f + 0.3f * us_noise2(t * 0.3f, k * 2.1f)) +
			    2.2f * gust_at(st, x) * (0.8f + 0.4f * f->h / 0.25f);
		f->nv += (60.0f * (tgt - f->nod) - 14.0f * f->nv) * dt;
		f->nod += f->nv * dt;
		float shv = 0.03f * st->shiv * sinf(t * 9.0f + k * 3.0f);
		/* stem */
		float pts[2 * 13];
		for (int i = 0; i <= 12; i++) {
			float q = i / 12.0f;
			pts[2 * i] = x + (f->nod + shv) * H * q * q;
			pts[2 * i + 1] = by - H * q * (1.0f - 0.15f * f->nod * f->nod);
		}
		float sv = 0.32f;
		if (crisp)
			us_polyline(c, pts, 13, 0.0012f, sv, US_MAT_STEM);
		else
			hpoly(c, pts, 13, sv, US_MAT_STEM);
		/* a rosette of broad leaves at the foot */
		for (int l = 0; l < 4; l++) {
			float la = (l - 1.5f) * 0.55f + (f->side > 0 ? 0.15f : -0.15f);
			float ll = H * (0.22f + 0.05f * (l & 1));
			float ex = x + sinf(la) * ll * 1.4f, ey = by - cosf(la) * ll * 0.45f;
			float mx = x + sinf(la) * ll * 0.7f, my = by - cosf(la) * ll * 0.45f - ll * 0.08f;
			float nx = -(ey - by) * 0.12f, ny = (ex - x) * 0.12f;
			if (crisp) {
				us_tri(c, x, by, mx + nx, my + ny, ex, ey, 0.3f, US_MAT_LEAF);
				us_tri(c, x, by, mx - nx, my - ny, ex, ey, 0.3f, US_MAT_LEAF);
			} else {
				float lp[8] = {x, by, mx + nx, my + ny, ex, ey, mx - nx, my - ny};
				hpoly(c, lp, 4, 0.3f, US_MAT_LEAF);
				hl(c, mx - nx, my - ny, x, by, 0.3f, US_MAT_LEAF);
				hl(c, x, by, ex, ey, 0.16f, US_MAT_LEAF);
			}
		}
		/* bells: biggest low on the spike, smaller up to the buds at the tip; all hang to one side */
		const int NB = 10;
		for (int b = 0; b < NB; b++) {
			float q = 0.4f + 0.52f * b / (NB - 1);
			int iq = (int)(q * 12.0f);
			float fr = q * 12.0f - iq;
			float ax = us_lerp(pts[2 * iq], pts[2 * iq + 2], fr), ay = us_lerp(pts[2 * iq + 1], pts[2 * iq + 3], fr);
			float sd = (b % 3 == 2) ? -f->side * 0.4f : f->side; /* nearly all hang to one side */
			float sz = H * (0.15f - 0.085f * (q - 0.4f) / 0.52f);
			float g = (b * 0.618034f + k * 0.31f);
			g -= floorf(g);
			if (b >= NB - 2 || g > bloom + 0.15f) { /* buds */
				us_point(c, ax + sd * sz * 0.3f, ay + sz * 0.15f, crisp ? 0.0015f : sz * 0.18f, 0.45f, pods ? US_MAT_STEM : US_MAT_BLOOM);
				continue;
			}
			float ang = sd * (1.0f + 0.25f * g) - 0.5f * (f->nod + shv) * f->side * sd; /* hanging out and down */
			float dx = sinf(ang), dy = cosf(ang);
			float mx = ax + dx * sz, my = ay + dy * sz;
			uint8_t bm = pods ? US_MAT_STEM : US_MAT_BLOOM;
			float bv = pods ? 0.38f : 0.5f + 0.2f * (1.0f - g);
			/* the ripple shakes water off the bell mouths */
			if (st->shiv > 0.15f && !pods) {
				float jx = mx + dx * sz * (0.3f + 0.5f * (1.0f - st->shiv)), jy = my + dy * sz * (0.3f + 0.9f * (1.0f - st->shiv));
				us_point(c, jx, jy, crisp ? 0.002f : 0.0016f, us_sat(0.4f + 0.6f * st->shiv), US_MAT_WATER);
			}
			if (crisp) {
				us_line(c, ax, ay, mx, my, fmaxf(sz * 0.6f, 0.002f), bv, bm);
				continue;
			}
			if (pods) {
				ellipse(c, ax + dx * sz * 0.5f, ay + dy * sz * 0.5f, sz * 0.22f, sz * 0.38f, 0, US_TAU, bv, bm);
				continue;
			}
			/* a drooping tube: it leaves the stem on a short stalk, curves down and opens in a lipped mouth;
			 * a dim fill gives it body, the outline its shape */
			float bp[2 * 15];
			float px0 = ax + dx * sz * 0.18f, py0 = ay + dy * sz * 0.18f; /* the stalk */
			float cxq = px0, cyq = py0, cang = ang;
			for (int e = 0; e <= 6; e++) {
				float q2 = e / 6.0f;
				if (e > 0) {
					cang = ang * (1.0f - 0.55f * q2);
					cxq += sinf(cang) * sz * 0.85f / 6.0f;
					cyq += cosf(cang) * sz * 0.85f / 6.0f;
				}
				float nx = cosf(cang), ny = -sinf(cang);
				float wq = sz * (e == 0 ? 0.07f : 0.13f + 0.09f * q2) * (e == 6 ? 1.2f : 1.0f);
				bp[2 * e] = cxq + nx * wq;
				bp[2 * e + 1] = cyq + ny * wq;
				bp[2 * (13 - e)] = cxq - nx * wq + (e == 6 ? sinf(cang) * sz * 0.08f : 0.0f);
				bp[2 * (13 - e) + 1] = cyq - ny * wq + (e == 6 ? cosf(cang) * sz * 0.08f : 0.0f);
			}
			bp[2 * 14] = bp[0];
			bp[2 * 14 + 1] = bp[1];
			for (int e = 0; e < 6; e++) {
				us_tri(c, bp[2 * e], bp[2 * e + 1], bp[2 * e + 2], bp[2 * e + 3], bp[2 * (13 - e)], bp[2 * (13 - e) + 1], bv * 0.3f, bm);
				us_tri(c, bp[2 * e + 2], bp[2 * e + 3], bp[2 * (12 - e)], bp[2 * (12 - e) + 1], bp[2 * (13 - e)], bp[2 * (13 - e) + 1], bv * 0.3f, bm);
			}
			hl(c, ax, ay, px0, py0, sv, US_MAT_STEM);
			hpoly(c, bp, 15, bv, bm);
			mx = cxq;
			my = cyq;
			us_point(c, us_lerp(ax, mx, 0.75f), us_lerp(ay, my, 0.75f), 0.0008f, bv * 0.8f, US_MAT_LIGHT);
		}
		/* shimmer: a raindrop on a bell lip catches the light */
		if (!pods && st->fox_glint > 0.05f) {
			int b = (st->fox_gb + k * 5) % (NB - 3);
			if (b % 3 == 2)
				b = (b + 1) % (NB - 3);
			float q = 0.4f + 0.52f * b / (NB - 1);
			int iq = (int)(q * 12.0f);
			float sz = H * (0.15f - 0.085f * (q - 0.4f) / 0.52f);
			float sd = f->side;
			float ang = sd * 1.1f - 0.5f * f->nod;
			float gx = pts[2 * iq] + sinf(ang) * sz * 1.1f, gy = pts[2 * iq + 1] + cosf(ang) * sz * 1.1f;
			us_point(c, gx, gy, crisp ? 0.0015f : 0.0016f, us_sat(0.5f + 0.5f * st->fox_glint), US_MAT_WATER);
		}
	}
}

/* the snail: glides across its stone with its horns out; the snare makes it pull them in (and stop), they
 * creep out again in a lull; its silver trail glints with the shimmer */
static void snail_step(st_t *st, const us_audio *a, float A, float dt, float rdt)
{
	float sx, sy, hw, hh;
	slab_geom(st, A, &sx, &sy, &hw, &hh);
	/* a snare makes it pull its horns in (smoothly); they creep out again */
	if (a->snare_hit)
		st->sn_et = fminf(st->sn_et, 0.05f + 0.4f * (1.0f - us_sat(a->snare)));
	st->sn_et = us_approach(st->sn_et, 1.0f, 1.6f, dt);
	st->sn_e = us_approach(st->sn_e, st->sn_et, st->sn_et < st->sn_e ? 0.12f : 0.6f, dt);
	float sp = 0.0045f * us_smooth(0.6f, 1.0f, st->sn_e) * (0.4f + 0.6f * us_sat(st->wet * 1.5f));
	st->sn_x += st->sn_d * sp * dt;
	if (st->sn_x > hw * 0.75f && st->sn_d > 0)
		st->sn_d = -1.0f;
	if (st->sn_x < -hw * 0.75f && st->sn_d < 0)
		st->sn_d = 1.0f;
	st->sn_ph += dt * sp * 900.0f;
	st->sn_gl = us_approach(st->sn_gl, us_sat((a->shimmer - 0.06f) * 1.2f), 0.12f, rdt);
	(void)sy;
	(void)hh;
}

static void draw_snail(st_t *st, us_canvas *c, float A, float t)
{
	float sx, sy, hw, hh;
	slab_geom(st, A, &sx, &sy, &hw, &hh);
	float L = 0.044f, d = st->sn_d, e = st->sn_e;
	float x = sx + st->sn_x;
	float y = slab_top(sx, sy, hw, hh, x);
	int crisp = c->crisp;
	/* the trail behind it: a silver line that glints */
	float tv = 0.12f + 0.15f * st->wet + 0.6f * st->sn_gl;
	float tx0 = x - d * L * 0.45f, tx1 = sx - d * hw * 0.85f;
	if ((tx1 - tx0) * d < 0.0f) {
		if (crisp)
			us_line(c, tx0, slab_top(sx, sy, hw, hh, tx0), tx1, slab_top(sx, sy, hw, hh, tx1), 0.001f, us_sat(tv), US_MAT_WATER);
		else
			for (int i = 0; i < 8; i++) {
				float a0 = us_lerp(tx0, tx1, i / 8.0f), a1 = us_lerp(tx0, tx1, (i + 1) / 8.0f);
				hl(c, a0, slab_top(sx, sy, hw, hh, a0) - 0.0006f, a1, slab_top(sx, sy, hw, hh, a1) - 0.0006f, us_sat(tv * (1.0f - i / 9.0f)), US_MAT_WATER);
			}
	}
	/* the foot: a long low body, the head pulled in when startled; it ripples as it glides */
	float hx = 0.18f + 0.3f * e;
	float rip = 0.01f * sinf(st->sn_ph);
	float bodyv = 0.42f, shellv = 0.6f;
	float bp[2 * 7] = {-0.48f, 0.0f, -0.2f, -0.06f - rip, 0.1f, -0.08f + rip, hx, -0.12f - 0.06f * e, hx + 0.05f, -0.03f, 0.1f, 0.0f, -0.48f, 0.0f};
	float P[14];
	for (int i = 0; i < 7; i++) {
		P[2 * i] = x + d * bp[2 * i] * L;
		P[2 * i + 1] = y + bp[2 * i + 1] * L;
	}
	if (crisp) {
		us_line(c, P[0], P[1], P[6], P[7], 0.003f, bodyv, US_MAT_STEM);
	} else {
		hpoly(c, P, 7, bodyv, US_MAT_STEM);
	}
	/* horns: the long upper pair carry the eyes, the short lower pair feel the ground */
	if (e > 0.12f) {
		float bx = x + d * hx * L, by = y - (0.12f + 0.06f * e) * L;
		for (int k = 0; k < 2; k++) {
			float sw = 0.04f * sinf(t * 1.3f + k * 2.0f);
			float ex = bx + d * (0.1f + 0.08f * k + sw) * L * e, ey = by - (0.32f - 0.04f * k) * L * e;
			if (crisp)
				us_put(c, (int)(ex * c->s), (int)(ey * c->s), bodyv + 0.2f, US_MAT_STEM);
			else {
				hl(c, bx, by, ex, ey, bodyv, US_MAT_STEM);
				us_point(c, ex, ey, 0.0012f, bodyv + 0.25f, US_MAT_STEM);
			}
		}
		if (!crisp)
			hl(c, bx + d * 0.04f * L, by + 0.07f * L, bx + d * 0.16f * L * e, by + 0.12f * L, bodyv * 0.8f, US_MAT_STEM);
	}
	/* the shell: a coiled whorl riding on its back */
	float cx = x - d * 0.06f * L, cy = y - 0.3f * L, R = 0.27f * L;
	if (crisp) {
		us_disc(c, cx, cy, R, shellv * 0.75f, US_MAT_EARTH);
		us_put(c, (int)(cx * c->s), (int)(cy * c->s), shellv, US_MAT_ACCENT);
		us_put(c, (int)((cx - R * 0.4f) * c->s), (int)((cy - R * 0.6f) * c->s), us_sat(0.4f + 0.6f * st->sn_gl), US_MAT_WATER);
	} else {
		float sp[2 * 41];
		for (int i = 0; i <= 40; i++) {
			float th = i / 40.0f * 3.2f * US_PI;
			float r = R * (1.0f - 0.82f * i / 40.0f);
			sp[2 * i] = cx + d * cosf(th + 1.4f) * r;
			sp[2 * i + 1] = cy + sinf(th + 1.4f) * r * 0.95f + (i < 4 ? 0.0f : 0.0f);
		}
		hpoly(c, sp, 41, shellv, US_MAT_ACCENT);
		hl(c, cx - d * R * 0.95f, cy + R * 0.3f, cx - d * R * 0.6f, y - 0.04f * L, shellv * 0.6f, US_MAT_ACCENT);
		/* wet highlight on the whorl */
		ellipse(c, cx - d * R * 0.3f, cy - R * 0.45f, R * 0.35f, R * 0.18f, US_PI * 1.1f, US_PI * 1.7f, us_sat(0.35f + 0.6f * st->sn_gl), US_MAT_WATER);
	}
}

/* is (x, z) in a puddle or on the track? */
static int bb_bad(const st_t *st, float A, float u, float z)
{
	float x = u * A, y = ground_y(z);
	if (fabsf(x - track_x(st, A, z)) < brook_hw(z) * 2.2f + 0.02f)
		return 1;
	for (int k = 0; k < st->npud; k++) {
		float qx = (x - st->px[k]) / (st->prx[k] * 1.3f + 0.01f), qy = (y - st->py[k]) / (st->pry[k] * 1.6f + 0.006f);
		if (qx * qx + qy * qy < 1.0f)
			return 1;
	}
	return 0;
}

/* the blackbird: hops across the turf (a hop on the kick), stops, cocks its head, stabs and hauls up a worm;
 * a snare (or the crow taking off) sends it scolding low across the meadow to a new patch */
static void blackbird_step(st_t *st, const us_audio *a, float A, float dt)
{
	us_rng *r = &st->lrng;
	bbird_t *b = &st->bb;
	b->t += dt;
	b->cool -= dt;
	b->ft = us_approach(b->ft, 0.0f, 0.25f, dt);
	if (a->snare_hit && b->st != 3)
		b->ft = 1.0f; /* the snare makes it cock its tail up */
	b->flick = us_approach(b->flick, b->ft, b->ft > b->flick ? 0.06f : 0.2f, dt);
	if (b->st != 3 && b->cool <= 0.0f && ((a->snare_hit && us_rand(r) < 0.22f) || (st->crow_fly > 0.0f && st->crow_fly < 0.05f))) {
		/* off to another patch */
		b->st = 3;
		b->t = 0;
		b->u0 = b->u;
		b->z0 = b->z;
		for (int tries = 0; tries < 12; tries++) {
			b->u1 = us_clampf(b->u + us_randr(r, -0.35f, 0.35f), 0.2f, 0.8f);
			b->z1 = us_randr(r, 0.42f, 0.78f);
			if (!bb_bad(st, A, b->u1, b->z1))
				break;
		}
		b->d = b->u1 > b->u ? 1.0f : -1.0f;
		b->cool = 3.0f;
		return;
	}
	switch (b->st) {
	case 0: /* standing: listening, looking about */
		if (a->kick_hit && b->t > 0.25f && us_rand(r) < 0.55f) {
			float nu = b->u + b->d * 0.012f * b->z / A * 1.78f;
			if (nu < 0.18f || nu > 0.82f || bb_bad(st, A, nu, b->z))
				b->d = -b->d;
			else {
				b->st = 1;
				b->t = 0;
				b->u0 = b->u;
				b->u1 = nu;
			}
		} else if (b->t > b->wait) {
			float p = us_rand(r);
			b->t = 0;
			if (p < 0.4f) {
				b->st = 2; /* stab for a worm */
				b->worm = us_rand(r) < 0.6f;
			} else if (p < 0.6f)
				b->d = -b->d;
			b->wait = us_randr(r, 0.8f, 2.6f);
		}
		break;
	case 1: /* a hop */
		if (b->t >= 0.16f) {
			b->u = b->u1;
			b->st = 0;
			b->t = 0;
			b->flick = 1.0f;
		} else
			b->u = us_lerp(b->u0, b->u1, b->t / 0.16f);
		break;
	case 2: /* stab .. tug .. haul up .. swallow */
		if (b->t > (b->worm ? 2.6f : 0.5f)) {
			b->st = 0;
			b->t = 0;
			b->flick = 1.0f;
		}
		break;
	default: { /* flying low to the new patch */
		float q = us_sat(b->t / 1.3f);
		b->u = us_lerp(b->u0, b->u1, us_smooth(0.0f, 1.0f, q));
		b->z = us_lerp(b->z0, b->z1, us_smooth(0.0f, 1.0f, q));
		if (q >= 1.0f) {
			b->st = 0;
			b->t = 0;
			b->flick = 1.0f;
			b->wait = us_randr(r, 1.0f, 2.5f);
		}
	}
	}
}

static void draw_blackbird(st_t *st, us_canvas *c, float A, float t)
{
	bbird_t *b = &st->bb;
	float z = b->z, L = 0.1f * z;
	float x = b->u * A, y = ground_y(z);
	float d = b->d;
	int crisp = c->crisp;
	float lift = 0.0f, tilt = 0.0f, pull = 0.0f;
	int fly = b->st == 3;
	if (b->st == 1)
		lift = 0.018f * z * sinf(US_PI * b->t / 0.16f);
	if (fly)
		lift = (0.05f + 0.03f * z) * sinf(US_PI * us_sat(b->t / 1.3f));
	if (b->st == 2) {
		float tt = b->t;
		/* stab down, then (with a worm) tug back in jerks, then lift the head with it */
		tilt = tt < 0.12f ? tt / 0.12f : (b->worm ? (tt < 1.6f ? 1.0f - 0.45f * us_smooth(0.12f, 1.6f, tt) + 0.12f * sinf(tt * 22.0f) * (tt < 1.4f) : us_smooth(2.1f, 1.6f, tt) * 0.55f) : us_smooth(0.5f, 0.2f, tt));
		pull = b->worm ? us_smooth(0.3f, 1.5f, tt) : 0.0f;
	} else if (b->st == 0)
		tilt = 0.08f * sinf(t * 0.9f + b->u * 20.0f); /* cocks its head, listening */
	float ang = tilt * 0.95f;
	float ca = cosf(ang), sa = sinf(ang);
	/* profile, x forward, y up (pivot at the feet); tail cocked, flicked up on landing */
	float fl = 0.14f * b->flick;
	static const float bp[] = {-0.64f, -0.6f, -0.3f, -0.38f, -0.06f, -0.46f, 0.14f, -0.5f, 0.24f, -0.56f, 0.33f, -0.52f,
				   0.31f, -0.43f, 0.24f, -0.3f, 0.04f, -0.17f, -0.2f, -0.21f, -0.6f, -0.52f};
	float P[2 * 12];
	int np = 11;
	for (int i = 0; i < np; i++) {
		float px = bp[2 * i], py = bp[2 * i + 1];
		if (i == 0 || i == 10)
			py -= fl * (i == 0 ? 1.0f : 0.8f);
		if (fly && (i == 0 || i == 10))
			py = i == 0 ? -0.46f : -0.4f; /* tail streams out level behind */
		/* rotate forward about the feet for the stab */
		float rx = px * ca + py * sa, ry = -px * sa + py * ca;
		P[2 * i] = x + d * rx * L;
		P[2 * i + 1] = y - lift + ry * L;
	}
	P[2 * np] = P[0];
	P[2 * np + 1] = P[1];
	/* bill: from the forehead, forward */
	float bx0 = P[2 * 5], by0 = P[2 * 5 + 1];
	float bdx = d * (0.17f * ca + 0.02f * sa) * L, bdy = (-0.17f * sa + 0.02f * ca) * L;
	float bx1 = bx0 + bdx, by1 = by0 + bdy;
	float v = 0.55f;
	if (crisp) {
		fill_dark(c, P, np, 12, US_MAT_BG);
		dark_line(c, bx0, by0, bx1, by1, 200, US_MAT_LIGHT);
		if (!fly) {
			dark_line(c, x, y - 0.18f * L, x, y, 60, US_MAT_STEM);
		}
	} else {
		/* a dark bird: the outline dim, the golden bill and eye-ring bright */
		hpoly(c, P, np + 1, v * 0.7f, US_MAT_ACCENT);
		hl(c, bx0, by0, bx1, by1, 0.9f, US_MAT_LIGHT);
		hl(c, bx0, by0 + 0.035f * L, bx1, by1 + 0.01f * L, 0.7f, US_MAT_LIGHT);
		/* eye ring */
		float ex = x + d * (0.22f * ca - 0.49f * sa) * L, ey = y - lift + (-0.22f * sa - 0.49f * ca) * L;
		ellipse(c, ex, ey, 0.03f * L, 0.03f * L, 0, US_TAU, 0.8f, US_MAT_LIGHT);
		/* folded wing line */
		float w0x = x + d * (0.12f * ca - 0.4f * sa) * L, w0y = y - lift + (-0.12f * sa - 0.4f * ca) * L;
		float w1x = x + d * (-0.36f * ca - 0.3f * sa) * L, w1y = y - lift + (0.36f * sa - 0.3f * ca) * L;
		if (!fly)
			hl(c, w0x, w0y, w1x, w1y, v * 0.6f, US_MAT_ACCENT);
		if (!fly) {
			hl(c, x + d * 0.04f * L, y - lift - 0.18f * L, x + d * 0.06f * L, y - lift, v * 0.8f, US_MAT_STEM);
			hl(c, x - d * 0.05f * L, y - lift - 0.19f * L, x - d * 0.04f * L, y - lift, v * 0.8f, US_MAT_STEM);
		}
	}
	if (fly) { /* wings beating: near and far wing, each bent at the wrist */
		float wv = sinf(b->t * 24.0f);
		float sx = x + d * 0.04f * L, sy = y - lift - 0.44f * L;
		for (int wg = 0; wg < 2; wg++) {
			float k = wg ? 0.75f : 1.0f;
			float ex = sx - d * 0.08f * L, ey = sy - 0.28f * L * wv * k;
			float tx = sx - d * 0.24f * L, ty = sy - 0.56f * L * wv * k + 0.08f * L;
			if (crisp) {
				dark_line(c, sx, sy, ex, ey, 12, US_MAT_BG);
				dark_line(c, ex, ey, tx, ty, 12, US_MAT_BG);
			} else {
				hl(c, sx, sy, ex, ey, v * 0.7f * k, US_MAT_ACCENT);
				hl(c, ex, ey, tx, ty, v * 0.7f * k, US_MAT_ACCENT);
				hl(c, tx, ty, sx - d * 0.2f * L, sy + 0.02f * L, v * 0.4f * k, US_MAT_ACCENT);
			}
		}
	}
	/* the worm, stretched between the bill and the ground, then dangling as it comes free */
	if (b->st == 2 && b->worm && b->t > 0.15f) {
		float gx = x + d * 0.42f * L, gy = y + 0.004f * z;
		float wp[2 * 7];
		int free = b->t > 1.6f;
		for (int i = 0; i <= 6; i++) {
			float q = i / 6.0f;
			float wx = free ? bx1 + d * 0.02f * L * sinf(q * 6.0f + t * 9.0f) : us_lerp(bx1, gx, q);
			float wy = free ? by1 + q * 0.28f * L : us_lerp(by1, gy, q) + (1.0f - pull) * 0.04f * L * sinf(US_PI * q);
			wp[2 * i] = wx + (free ? 0.0f : 0.004f * z * sinf(q * 9.0f + t * 14.0f) * (1.0f - pull));
			wp[2 * i + 1] = wy;
		}
		if (b->t < 2.3f) {
			if (crisp)
				us_polyline(c, wp, 7, 0.001f, 0.6f, US_MAT_BLOOM);
			else
				hpoly(c, wp, 7, 0.6f, US_MAT_BLOOM);
		}
	}
}

/* mushrooms after rain: clusters at the feet of a few stones; they push up as the meadow gets wet (more and
 * bigger in autumn), sink back as it dries; wet caps shine on the hats */
static void draw_mushrooms(st_t *st, const us_ctx *ctx, us_canvas *c, float A, float snowy)
{
	float au = us_world_season_w(ctx->w, 2);
	float g = us_smooth(0.3f, 0.85f, st->wet) * (1.0f - us_smooth(0.2f, 0.5f, snowy)) * (0.65f + 0.5f * au);
	if (g < 0.05f)
		return;
	int crisp = c->crisp;
	float hat = st->sn_gl;
	for (int k = 0; k < 4; k++) {
		int si = 1 + 2 * k; /* a stone along the track's edge */
		float z = st->stz[si], x0 = st->stu[si] * A;
		if (z < 0.3f)
			continue;
		float sr = (0.003f + 0.012f * z) * st->sts[si];
		for (int m = 0; m < 4; m++) {
			float h1 = sinf(m * 12.9898f + k * 78.233f) * 43758.5f;
			h1 -= floorf(h1);
			if (h1 > 0.35f + 0.6f * g)
				continue;
			float side = (m & 1) ? 1.0f : -1.0f;
			float x = x0 + side * (sr * 1.1f + 0.006f * z * (m + h1));
			float y = ground_y(z) + 0.004f * z * (h1 - 0.3f);
			float cr = (0.004f + 0.007f * z) * (0.6f + 0.6f * h1) * us_sat(g * 1.3f - 0.05f * m);
			float hgt = cr * (1.1f + 0.5f * h1);
			if (cr * c->s < 0.8f)
				continue;
			float lean = 0.15f * side * h1;
			float tx = x + lean * hgt, ty = y - hgt;
			float cv = 0.55f + 0.15f * h1, shine = us_sat(0.3f + 0.6f * hat * (m == 0));
			if (crisp) {
				us_line(c, x, y, tx, ty, 0.0012f, 0.45f, US_MAT_STEM);
				us_tri(c, tx - cr, ty, tx + cr, ty, tx, ty - cr * 0.85f, cv, US_MAT_ACCENT);
				us_put(c, (int)(tx * c->s), (int)((ty - cr * 0.5f) * c->s), shine + 0.2f, US_MAT_WATER);
			} else {
				hl(c, x - cr * 0.12f, y, tx - cr * 0.12f, ty, 0.4f, US_MAT_STEM);
				hl(c, x + cr * 0.12f, y, tx + cr * 0.12f, ty, 0.3f, US_MAT_STEM);
				ellipse(c, tx, ty, cr, cr * 0.75f, US_PI, US_TAU, cv, US_MAT_ACCENT);
				hl(c, tx - cr, ty, tx + cr, ty, cv * 0.7f, US_MAT_ACCENT);
				/* gills */
				hl(c, tx - cr * 0.7f, ty + cr * 0.08f, tx + cr * 0.7f, ty + cr * 0.08f, cv * 0.35f, US_MAT_ACCENT);
				ellipse(c, tx - cr * 0.25f, ty - cr * 0.45f, cr * 0.35f, cr * 0.15f, US_PI * 1.1f, US_PI * 1.7f, shine, US_MAT_WATER);
			}
		}
	}
}

/* the weeping willow on the brook's bank in the middle distance: a leaning trunk, a dome of leafy lobes and a
 * curtain of strands falling from all through it to the grass. The strands lean and bow with the gust front, a
 * slow wave runs down each one and the ripple flutters them. Bare whips in winter, snow along the dome. */
static void willow(st_t *st, us_canvas *c, float A, float t, float dens, float snowy, int crisp)
{
	float wz = 0.3f, by = ground_y(wz);
	float bx = track_x(st, A, wz) + st->bank_side * (brook_hw(wz) + 0.2f);
	if (fabsf(bx - 0.5f * A) < 0.3f) /* keep it off the middle of the view */
		bx = 0.5f * A + (bx >= 0.5f * A ? 0.3f : -0.3f);
	bx = us_clampf(bx, 0.2f * A, 0.8f * A);
	float S = 0.3f; /* overall height */
	float lean = -st->bank_side * 0.05f; /* it leans out over the water */
	float cx = bx + lean, cyt = by - S, R = S * 0.5f; /* dome top, half-width */
	float leaf = 1.0f - us_smooth(0.3f, 0.7f, snowy);
	float fillv = crisp ? 0.03f : 0.0f;
	float rimb = crisp ? 0.36f : 0.2f;
	uint8_t lm = US_MAT_LEAF;
	/* the dome's underside where strands hang from: u in 0..1 across the crown */
#define DOME_Y(u) (cyt + S * 0.22f + S * 0.2f * (2.0f * (u) - 1.0f) * (2.0f * (u) - 1.0f))
	/* trunk */
	{
		float q[10] = {bx - 0.011f, by + 0.002f, bx + 0.011f, by + 0.002f, bx + 0.005f + lean * 0.7f, cyt + S * 0.35f,
			       bx - 0.006f + lean * 0.7f, cyt + S * 0.35f, bx - 0.008f + lean * 0.2f, by - S * 0.25f};
		fill_span(c, q, 5, crisp ? 0.16f : 0.0f, US_MAT_EARTH);
		hl(c, bx + 0.011f, by, bx + 0.005f + lean * 0.7f, cyt + S * 0.35f, crisp ? 0.3f : 0.16f, US_MAT_STEM);
	}
	/* the curtain: strands fall from all over the dome, the outer ones arcing out before they drop, so the
	 * tree reads as a bell of hanging leaves; the whole bell is filled dark (it hides the rain behind it) */
	int nstr = (int)(50 + 40 * dens);
	if (nstr > NWSTR)
		nstr = NWSTR;
	enum { NK = 9 };
	static float SX[NWSTR][NK], SY[NWSTR][NK];
	for (int sI = 0; sI < NWSTR; sI++)
		st->wsy[sI] = -1.0f;
	for (int sI = 0; sI < nstr; sI++) {
		uint32_t h = hsh(sI * 104729u + 77u);
		float u = (sI + 0.5f + 0.3f * (hf(h) - 0.5f)) / nstr, e = 2.0f * u - 1.0f;
		float x0 = cx + e * R * 0.75f;
		float y0 = cyt + S * 0.06f + S * 0.3f * e * e + S * 0.1f * hf(h + 6) - S * 0.06f * e * st->bank_side;
		/* a ragged hem: strands of every length, a few sweeping the grass */
		float hem = by - S * (0.01f + 0.42f * hf(h + 1) * (0.4f + 0.6f * hf(h + 7))) -
			    S * (0.1f + 0.08f * us_noise2(e * 3.0f, 5.5f)) * e * e - S * 0.05f * (1.0f + e * st->bank_side);
		float len = hem - y0;
		float g = gust_at(st, x0);
		/* the gust sweeps the curtain, the longer strands furthest, each a little out of step */
		float sway = (1.6f + 1.4f * hf(h + 8)) * g * (0.7f + 0.3f * sinf(sI * 2.7f + st->mclock * 2.0f)) +
			     us_noise2(x0 * 4.0f - st->gust_t * 0.5f, sI * 0.37f) * (0.01f + 0.06f * st->wind_s);
		float out = e * R * 0.45f; /* the outer strands arc out before they fall */
		for (int k = 0; k < NK; k++) {
			float v = (float)k / (NK - 1);
			float wave = (0.002f + 0.006f * st->wind_s) * sinf(v * 3.0f - st->mclock * 1.8f + x0 * 9.0f) +
				     0.008f * st->ri * sinf(v * 6.0f - t * 5.0f + x0 * 23.0f);
			SX[sI][k] = x0 + out * sinf(US_PI * 0.5f * fminf(1.0f, v * 2.0f)) + sway * len * 0.6f * v * sqrtf(v) + wave * v;
			SY[sI][k] = y0 + len * v * (1.0f - 0.1f * fabsf(sway) * v);
		}
		st->wsx[sI] = SX[sI][NK - 1], st->wsy[sI] = SY[sI][NK - 1];
	}
	if (nstr >= 2 && leaf > 0.2f) {
		/* the bell's silhouette: the dome's top, down the outer right strand, along the hem, up the outer left */
		float pts[2 * 48];
		int n = 0;
		for (int k = 0; k <= 12; k++) {
			float e = -1.0f + 2.0f * k / 12.0f;
			pts[2 * n] = cx + e * R * 0.78f + gust_at(st, cx) * S * 0.05f, pts[2 * n + 1] = cyt + S * 0.3f * e * e - S * 0.06f * e * st->bank_side, n++;
		}
		for (int k = 1; k < NK; k++)
			pts[2 * n] = SX[nstr - 1][k], pts[2 * n + 1] = SY[nstr - 1][k], n++;
		for (int q = 1; q < 12; q++) {
			int sI = nstr - 1 - q * (nstr - 1) / 12;
			pts[2 * n] = SX[sI][NK - 1], pts[2 * n + 1] = SY[sI][NK - 1] - 0.004f, n++;
		}
		for (int k = NK - 1; k >= 1 && n < 48; k--)
			pts[2 * n] = SX[0][k], pts[2 * n + 1] = SY[0][k], n++;
		fill_span(c, pts, n, fillv, lm);
	}
	for (int sI = 0; sI < nstr; sI++) {
		uint32_t h = hsh(sI * 104729u + 77u);
		float edge = fabsf(2.0f * sI / (nstr - 1.0f) - 1.0f);
		float rv = rimb * (0.15f + 0.45f * hf(h + 2) * hf(h + 2) + 0.4f * edge * edge) * (0.85f + 0.4f * st->sh * sinf(sI * 1.9f + st->mclock * 3.5f));
		float pl[2 * NK];
		for (int k = 0; k < NK; k++)
			pl[2 * k] = SX[sI][k], pl[2 * k + 1] = SY[sI][k];
		if (!crisp || sI % 3 == 0) /* (a pixel canvas fills in fast: only a few strands drawn) */
			hpoly(c, pl, NK, leaf > 0.2f ? rv : rv * 0.8f, leaf > 0.2f ? lm : US_MAT_STEM);
		if (!crisp && leaf > 0.2f) /* a few slim leaves angled down off the strand */
			for (int k = 3; k < NK; k += 2) {
				float sd = (k & 2) ? 1.0f : -1.0f, ll = 0.005f;
				hl(c, pl[2 * k], pl[2 * k + 1], pl[2 * k] + sd * ll * 0.45f, pl[2 * k + 1] + ll, rv * 0.6f, lm);
			}
	}
	/* the dome: small overlapping leafy lobes, their upper edges scalloped and lit (snow-capped in winter) */
	int nl = (int)(40 + 16 * dens);
	for (int k = 0; k < nl; k++) {
		uint32_t h = hsh(k * 2654435761u + 9u);
		float u = hf(h), v = hf(h + 1);
		float r = S * (0.04f + 0.035f * hf(h + 2)) * (0.4f + 0.6f * leaf);
		float e = (2.0f * u - 1.0f) * (1.0f - 0.25f * v);
		float lx = cx + e * R * 0.78f;
		float ly = cyt + r * 0.6f + S * 0.3f * e * e + S * 0.12f * v - S * 0.06f * e * st->bank_side;
		lx += 0.5f * gust_at(st, lx) * r * 2.0f;
		if (leaf > 0.2f)
			fill_disc(c, lx, ly, r, fillv, lm);
		enum { NSC = 7 };
		float pl[2 * NSC];
		for (int j = 0; j < NSC; j++) {
			float an = US_PI * (1.2f + 0.6f * j / (NSC - 1));
			float rk = r * (1.0f + ((j & 1) ? 0.08f : -0.03f));
			pl[2 * j] = lx + cosf(an) * rk, pl[2 * j + 1] = ly + sinf(an) * rk;
		}
		hpoly(c, pl, NSC, snowy > 0.3f ? 0.5f * snowy + 0.2f : rimb * (0.35f + 0.5f * hf(h + 3)), snowy > 0.3f ? US_MAT_SNOW : lm);
	}
#undef DOME_Y
}

static void frame(void *sp, const us_ctx *ctx, us_canvas *c)
{
	st_t *st = sp;
	const us_audio *a = ctx->a;
	us_world *w = ctx->w;
	float dt = ctx->dt, A = ctx->aspect, t = (float)ctx->t;
	float dens = ctx->p->density;
	float winter = us_world_winter(w), autumn = us_world_season_w(w, 2);
	us_rng *r = &st->rng;

	if (!st->inited)
		init_scene(st, ctx);

	/* ---- the music as weather: the flow signals carry it (see the header) ----
	 * gust -> the rain slants harder, streaks lengthen, every plant bows in a rolling front; ripple -> the
	 * grass, reeds and willow shiver; shimmer -> the drizzle and every wet surface glints. Mid bands -> notes
	 * ringing in the puddles; hat bands 24..29 -> spray off the reed heads; low mids -> the frog's throat;
	 * sub -> the distant mist; swell -> the break in the clouds; centroid -> the cloud light; width -> the
	 * slant. The hits only spawn (a sheet of rain, a heavy drop, crowns of spray, a startled creature). */
	float rdt = ctx->real_dt;
	int kick_hit = a->kick_hit, snare_hit = a->snare_hit, hat_hit = a->hat_hit;
	st->kprev = a->kick;
	st->gu = us_sat((a->gust - 0.06f) * 1.06f);
	st->ri = us_sat((a->ripple - 0.06f) * 1.06f);
	st->sh = us_sat((a->shimmer - 0.06f) * 1.06f);
	st->bow = 0.17f * st->gu * (0.35f + 0.65f * a->gust_dir);
	st->rat = 0.045f * st->ri * sinf(t * 7.0f) * (0.6f + 0.4f * sinf(t * 2.3f + 1.0f));
	st->mclock = (float)fmod(a->drift, 10000.0);
	/* the gust drives the rain hard: longer, brighter near streaks while it blows */
	st->kfast = st->gu;
	st->lvl_s = us_approach(st->lvl_s, a->level, 0.35f, rdt);
	st->shiv = st->ri; /* the ripple: grass and bells shiver */
	st->kgs = st->gu;
	st->swell_s = us_approach(st->swell_s, a->swell, 1.5f, rdt);
	st->cent_s = us_approach(st->cent_s, a->centroid, 1.2f, rdt);
	st->width_s = us_approach(st->width_s, a->width, 1.0f, rdt);
	st->sub_s = us_approach(st->sub_s, a->sub, a->sub > st->sub_s ? 0.15f : 0.7f, rdt);
	st->lm_s = us_approach(st->lm_s, a->lowmid, a->lowmid > st->lm_s ? 0.08f : 0.3f, rdt);
	st->air_s = us_approach(st->air_s, a->air, a->air > st->air_s ? 0.05f : 0.4f, rdt);
	float lull = st->since_beat; /* how long the music held off before this beat */
	st->since_beat = a->beat ? 0.0f : st->since_beat + rdt;
	uint32_t btrig = 0; /* per-band rising edges */
	for (int b = 9; b < US_NBANDS; b++) {
		float v = a->bands[b];
		st->bcool[b] -= rdt;
		if (v - st->bavg[b] > 0.14f && v > 0.3f && st->bcool[b] <= 0.0f) {
			btrig |= 1u << b;
			st->bcool[b] = 0.14f;
		}
		st->bavg[b] = us_approach(st->bavg[b], v, 0.5f, rdt);
	}

	/* ---- drivers ---- */
	st->snowfrac = us_approach(st->snowfrac, us_smooth(0.35f, 0.65f, winter), 4.0f, dt);
	st->freeze = us_approach(st->freeze, us_smooth(0.6f, 0.9f, winter), 8.0f, dt);
	float wind_t = us_sat(0.25f * w->wind + 0.5f * (a->flow - 0.06f) + 0.3f * st->sh + 0.2f * a->high + 0.15f * autumn);
	st->wind_s = us_approach(st->wind_s, wind_t, 1.2f, dt);
	st->gust_t += dt * (0.2f + 0.8f * st->wind_s);
	float gust = 0.5f + 0.5f * us_noise2(st->gust_t * 0.7f, st->so);
	float slant = 0.04f + 0.6f * st->wind_s * (0.55f + 0.8f * gust) + 0.3f * st->width_s + 0.45f * st->kgs * (0.65f + 0.35f * a->gust_dir);
	st->heavy = us_approach(st->heavy, us_sat(0.7f * a->bass + 0.5f * st->gu), 0.3f, ctx->real_dt);
	float target = us_sat(0.06f + 0.85f * a->level + 0.25f * a->swell);
	st->rain_amt = us_approach(st->rain_amt, target, target > st->rain_amt ? 0.8f : 3.0f, dt);
	st->cloud_t += dt * (0.02f + 0.06f * st->wind_s);
	float liquid = 1.0f - st->snowfrac;
	/* puddles fill with the rain falling here and with how wet the world already is */
	float wet_t = us_sat(0.25f + 0.75f * w->moisture + 0.35f * st->rain_amt * liquid * (0.4f + dens));
	st->wet = us_approach(st->wet, wet_t, wet_t > st->wet ? 12.0f : 40.0f, dt);
	/* snow cover builds while it snows, melts out of winter (faster in rain) */
	st->snow_cov = us_clampf(st->snow_cov + dt * (0.03f * st->snowfrac * (0.2f + st->rain_amt) * (0.3f + dens) -
						      0.012f * (1.0f - winter) * (1.0f + 2.0f * st->rain_amt * liquid)),
				 0.0f, 1.0f);

	us_world_add(w, &w->moisture, 0.006f * st->rain_amt * (1.0f - 0.6f * st->snowfrac), dt);
	us_world_add(w, &w->water_level, 0.0025f * st->rain_amt * (1.0f - 0.8f * st->snowfrac), dt);

	/* ---- spawn: density sets the ceiling (0 = a drizzle even in a drop), level fills toward it ---- */
	float maxrate = 16.0f + 1150.0f * powf(dens, 1.5f);
	float rate = maxrate * (0.06f + 0.94f * st->rain_amt * st->rain_amt);
	rate *= 1.0f - 0.7f * st->snowfrac; /* flakes live much longer, fewer per second */
	float sheet_t = st->gust_t * 1.4f;
	st->spawn_acc += rate * dt;
	while (st->spawn_acc >= 1.0f) {
		spawn_drop(st, A, slant, sheet_t, 1);
		st->spawn_acc -= 1.0f;
	}
	/* the kick: a sheet of heavy near rain sweeps across a broad stretch of the field */
	if (kick_hit) {
		int n = (int)((16.0f + 100.0f * dens) * (0.6f + 0.4f * a->kick));
		float cx = us_randr(r, 0.2f, 0.8f) * A, hw = 0.45f * A;
		for (int i = 0; i < n && st->nd < MAX_DROPS; i++) {
			spawn_drop(st, A, slant, sheet_t, 0);
			drop_t *d = &st->d[st->nd - 1];
			d->z = us_randr(r, 0.3f, 1.0f);
			d->u = (cx + hw * us_randr(r, -1.0f, 1.0f)) / A;
			d->land = ground_y(d->z);
			d->y = us_randr(r, -0.05f, d->land - 0.05f);
			d->vy = d->snow ? (0.06f + 0.14f * d->z) : (0.9f + 1.9f * d->z);
		}
	}
	/* the snare: crowns of spray jump up all across the meadow at once */
	if (snare_hit && st->freeze < 0.5f) {
		int n = (int)((10.0f + 26.0f * dens) * (0.6f + 0.4f * a->snare));
		for (int i = 0; i < n && st->ncw < MAX_CROWN; i++) {
			crown_t *k = &st->cw[st->ncw++];
			k->z = 0.12f + 0.88f * sqrtf(us_rand(r));
			k->u = us_rand(r);
			k->age = 0;
			k->life = us_randr(r, 0.45f, 0.7f);
			k->size = us_randr(r, 0.7f, 1.3f) * (0.75f + 0.25f * a->snare);
			if (liquid > 0.5f)
				splash(st, k->u, ground_y(k->z), k->z, 0.0f, 2);
		}
	}
	/* shimmer: the drizzle catches the light, droplets glinting in and out (a hat adds a few at once) */
	st->glint_acc += rdt * (60.0f + 200.0f * dens) * st->sh * st->sh + (hat_hit ? 4.0f + 8.0f * dens : 0.0f);
	if (st->glint_acc >= 1.0f) {
		int n = (int)st->glint_acc;
		st->glint_acc -= n;
		for (int i = 0; i < n && st->ngl < MAX_GLINT; i++) {
			glint_t *g = &st->gl[st->ngl++];
			g->z = 0.15f + 0.85f * us_rand(r);
			g->u = us_rand(r);
			g->y = us_randr(r, 0.02f, ground_y(g->z));
			g->life = 1.0f;
		}
	}
	/* when the scene opens, start mid-shower instead of an empty sky */
	if (st->nd == 0)
		for (int i = 0; i < (int)(rate * (st->snowfrac > 0.5f ? 4.0f : 0.6f)); i++)
			spawn_drop(st, A, slant, sheet_t, 0);

	/* ---- flakes: wipe last frame's drawing (only snow-coloured pixels) ---- */
	for (int i = 0; i < st->nd; i++) {
		drop_t *d = &st->d[i];
		if (!d->snow || d->wr <= 0)
			continue;
		int x0 = (int)floorf((d->wx - d->wr) * c->s), x1 = (int)ceilf((d->wx + d->wr) * c->s);
		int y0 = (int)floorf((d->wy - d->wr) * c->s), y1 = (int)ceilf((d->wy + d->wr) * c->s);
		for (int py = y0 < 0 ? 0 : y0; py <= y1 && py < c->h; py++)
			for (int px = x0 < 0 ? 0 : x0; px <= x1 && px < c->w; px++) {
				size_t o = (size_t)py * c->w + px;
				if (c->mat[o] == US_MAT_SNOW) {
					c->ink[o] = 0;
					c->mat[o] = US_MAT_BG; /* else the ink bloom relights the wiped flake */
				}
			}
	}

	/* ---- a break in the clouds: it opens as the music swells, wandering slowly along the sky ---- */
	float brk_x = A * (0.5f + 0.32f * us_noise2(t * 0.012f, st->so + 21.0f)), brk_y = 0.62f;
	float brk_v = us_smooth(0.15f, 0.75f, st->swell_s) * (0.7f + 0.3f * w->daylight) * (1.0f - 0.6f * st->snowfrac);
	/* ---- clouds: a slow low-res field over the sky ---- */
	{
		float cov = 0.3f + 0.7f * st->rain_amt;
		for (int j = 0; j < CFH; j++) {
			float y = (j + 0.5f) / CFH;
			float vf = us_smooth(0.95f, 0.35f, y) * us_smooth(0.0f, 0.1f, y);
			float mist = 0.3f * us_smooth(0.7f, 1.0f, y) * (0.4f + 0.6f * st->rain_amt);
			for (int i = 0; i < CFW; i++) {
				float u = (i + 0.5f) / CFW;
				float n = us_fbm3(u * 3.0f * A - st->cloud_t * 2.0f, y * 2.4f, st->cloud_t * 0.5f + st->so, 4);
				float bdx = u * A - brk_x, bdy = y - brk_y;
				float brk = brk_v * expf(-(bdx * bdx * 9.0f + bdy * bdy * 30.0f)) * (0.75f + 0.25f * n);
				st->cloud[j * CFW + i] = us_smooth(-0.2f + 0.3f * (1 - cov), 0.6f, n) * vf + mist * (0.8f + 0.2f * n) + 0.9f * brk;
			}
		}
		/* bright music lifts the light in the clouds */
		float gain = 0.2f + 0.1f * w->daylight + 0.1f * st->cent_s + 0.1f * st->lvl_s;
		float cl = 0.75f + 0.3f * st->cent_s + 0.35f * st->lvl_s;
		if (ctx->crisp) {
			/* posterised tone bands; stops at the ridge */
			int yh = (int)(CLOUD_Y * c->s);
			int W = c->w < SKY_WMAX ? c->w : SKY_WMAX;
			for (int px = 0; px < W; px++)
				st->ridge_row[px] = (uint16_t)(ridge_y(st, (px + 0.5f) / c->w) * c->s);
			for (int py = 0; py < yh && py < c->h; py++) {
				float fy = (py + 0.5f) / (CLOUD_Y * c->s) * CFH - 0.5f;
				int j = (int)us_clampf(fy, 0, CFH - 2);
				float ty = us_clampf(fy - j, 0, 1);
				for (int px = 0; px < W; px++) {
					if (py >= st->ridge_row[px])
						continue;
					float fx = (px + 0.5f) / c->w * CFW - 0.5f;
					int i = (int)us_clampf(fx, 0, CFW - 2);
					float tx = us_clampf(fx - i, 0, 1);
					const float *q = st->cloud + j * CFW + i;
					float v = us_lerp(us_lerp(q[0], q[1], tx), us_lerp(q[CFW], q[CFW + 1], tx), ty);
					/* flat tone bands with smooth contours (pixel-art clouds, no checkerboard); a light
					 * horizontal hatch only along the band edges */
					float th = 0.5f + (((py + (px >> 2)) & 1) ? 0.12f : -0.12f);
					float lv = v * 4.0f * (cl + 0.5f * st->lvl_s); /* 0..~3 shade levels; louder = a lighter, heavier sky */
					int base = (int)lv;
					if (lv - base > th)
						base++;
					if (base > 0)
						us_put(c, px, py, 0.14f + 0.18f * (base > 3 ? 3 : base), US_MAT_BG);
				}
			}
		} else {
			sky_blit(c, st->cloud, CFW, CFH, gain, US_MAT_WATER, CLOUD_Y, st->sky_x, st->sky_t);
		}
	}

	float snowy = us_smooth(0.15f, 0.6f, st->snow_cov);

	/* ---- far ridge ---- */
	{
		const int NT = 64;
		float pts[2 * 65];
		for (int i = 0; i <= NT; i++) {
			float u = (float)i / NT;
			pts[2 * i] = u * A;
			pts[2 * i + 1] = ridge_y(st, u);
		}
if (ctx->crisp)
			for (int i = 0; i < NT; i++) {
				float x0 = pts[2 * i], x1 = pts[2 * i + 2];
				us_tri(c, x0, pts[2 * i + 1], x1, pts[2 * i + 3], x0, HZ, snowy > 0.5f ? 0.22f : 0.13f, snowy > 0.5f ? US_MAT_WATER : US_MAT_EARTH);
				us_tri(c, x1, pts[2 * i + 3], x1, HZ, x0, HZ, snowy > 0.5f ? 0.22f : 0.13f, snowy > 0.5f ? US_MAT_WATER : US_MAT_EARTH);
			}
		hpoly(c, pts, NT + 1, 0.2f + 0.25f * snowy, snowy > 0.5f ? US_MAT_SNOW : US_MAT_EARTH);
	}

	/* ---- mist lying in the distance: thickens with the swell, breathes with the sub ---- */
	st->mist_t += dt * (0.01f + 0.03f * st->wind_s);
	{
		static const float mband[3] = {HZ - 0.03f, HZ - 0.012f, HZ + 0.034f};
		float m = 0.07f + 0.13f * st->swell_s + 0.28f * st->sub_s;
		for (int j = 0; j < 3; j++) {
			float by = mband[j], mv = m * (j == 2 ? 0.75f : 1.0f);
			float drift = st->mist_t * (1.0f + 0.6f * j);
			if (ctx->crisp) {
				/* fog banks hugging the ridge against the sky (no dither): a wisp one row thick, two
				 * over its densest part, so each tapers at both ends; swells with the sub and the swell */
				if (j == 2)
					continue;
				int W = c->w < SKY_WMAX ? c->w : SKY_WMAX;
				float thr = 0.66f - 1.6f * mv;
				for (int px = 0; px < W; px++) {
					float u = (px + 0.5f) / c->w;
					float n = 0.5f + 0.5f * us_noise2(u * 3.0f * A - drift, j * 3.7f + st->so);
					if (n < thr)
						continue;
					int pr = (int)st->ridge_row[px] - 1 - 2 * j - (int)(1.2f * (0.5f + 0.5f * us_noise2(u * 2.0f + j * 5.1f, st->so + 7.0f)));
					us_put(c, px, pr, 0.75f, US_MAT_BG);
					if (n > thr + 0.14f)
						us_put(c, px, pr - 1, 0.6f, US_MAT_BG);
				}
				continue;
			}
			const int NS = 64;
			float px = 0, py = 0, pv = 0;
			for (int i = 0; i <= NS; i++) {
				float u = (float)i / NS;
				float x = u * A, y = by + 0.004f * us_noise2(u * 3.0f + drift * 0.5f, j * 1.3f);
				float v = mv * us_smooth(-0.2f, 0.6f, us_noise2(u * 2.5f * A - drift, j * 3.7f + st->so));
				if (i > 0 && v + pv > 0.02f) {
					float vv = 0.5f * (v + pv);
					hl(c, px, py, x, y, vv, US_MAT_WATER);
					hl(c, px, py + 1.3f / c->s, x, y + 1.3f / c->s, vv * 0.55f, US_MAT_WATER);
					hl(c, px, py - 1.3f / c->s, x, y - 1.3f / c->s, vv * 0.35f, US_MAT_WATER);
				}
				px = x;
				py = y;
				pv = v;
			}
		}
	}

	/* ---- the meadow: ground fill (crisp), perspective texture ---- */
	/* in snow the tufts are dry stalks poking through */
	uint8_t gm = snowy > 0.5f ? US_MAT_STEM : US_MAT_LEAF;
	if (snowy > 0.05f && !ctx->crisp) {
		/* snowfield contours: wind-shaped ridges receding in perspective */
		for (int k = 0; k < 14; k++) {
			float z = powf((k + 0.6f) / 14.0f, 1.7f);
			float pts[2 * 49];
			for (int i = 0; i <= 48; i++) {
				float u = i / 48.0f;
				pts[2 * i] = u * A;
				pts[2 * i + 1] = ground_y(z) + 0.012f * z * us_noise2(u * (3.0f + 4.0f * (1.0f - z)) + k * 3.1f, st->so);
			}
			/* drifts, not ruled lines: each ridge comes and goes along its length; blue-shadowed lee,
			 * a brighter wind-polished crest where it rises */
			float base_v = (0.08f + 0.22f * snowy) * (0.45f + 0.55f * z);
			for (int i = 0; i < 48; i++) {
				float u = (i + 0.5f) / 48.0f;
				float n = us_noise2(u * (4.0f + 6.0f * (1.0f - z)) + k * 7.3f, st->so + 11.0f);
				float m = us_smooth(-0.15f, 0.35f, n);
				if (m < 0.05f)
					continue;
				int crest = n > 0.45f;
				hl(c, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], base_v * m * (crest ? 1.6f : 1.0f),
				   crest ? US_MAT_SNOW : US_MAT_WATER);
			}
		}
	}
	if (ctx->crisp && snowy <= 0.5f && (st->gnd_w != c->w || st->gnd_h != c->h) && (size_t)c->w * c->h <= GND_MAX) {
		/* the meadow's tone pattern, computed once per canvas size */
		st->gnd_w = c->w;
		st->gnd_h = c->h;
		memset(st->gnd, 0, (size_t)c->w * c->h);
		int y0 = (int)(HZ * c->s);
		for (int py = y0; py < c->h; py++) {
			float z = ((py + 0.5f) / c->s - HZ) / (1.0f - HZ);
			float iz = 1.0f / (z + 0.05f);
			for (int px = 0; px < c->w; px++) {
				float X = ((px + 0.5f) / c->s - 0.5f * A) * iz;
				float n = us_fbm2(X * 0.9f + st->so, iz * 0.22f, 3);
				float g = us_noise2(X * 6.0f, iz * 1.6f + st->so); /* tussock texture */
				float th = (bayer4[(py & 3) * 4 + (px & 3)] + 0.5f) / 16.0f;
				float q = n + 0.25f * g + 0.1f * (th - 0.5f);
				st->gnd[(size_t)py * c->w + px] = (uint8_t)(q > 0.32f ? 2 : q > -0.18f ? 1 : 0);
			}
		}
	}
	if (ctx->crisp) {
		int y0 = (int)(HZ * c->s);
		int have_gnd = st->gnd_w == c->w && st->gnd_h == c->h;
		for (int py = y0; py < c->h; py++) {
			float z = ((py + 0.5f) / c->s - HZ) / (1.0f - HZ);
			for (int px = 0; px < c->w; px++) {
				if (snowy > 0.5f || !have_gnd) {
					if (snowy <= 0.5f) {
						us_put(c, px, py, 0.12f + 0.04f * z, US_MAT_EARTH);
						continue;
					}
					/* snowfield: dithered from a bright distance down to a shaded foreground,
					 * dark enough that the falling flakes still read against it */
					float th = (bayer4[(py & 3) * 4 + (px & 3)] + 0.5f) / 16.0f;
						float g = us_sat(1.25f - z * 1.1f) * (0.6f + 0.4f * snowy);
						if (g > th)
							us_put(c, px, py, 0.62f, US_MAT_SNOW);
						else
							us_put(c, px, py, 0.62f, US_MAT_WATER);
				} else {
					/* swathes of lusher grass and bare, muddy ground receding in perspective; a wet
					 * sheen along the horizon that holds the sky */
					int cls = st->gnd[(size_t)py * c->w + px];
					float th = (bayer4[(py & 3) * 4 + (px & 3)] + 0.5f) / 16.0f;
					float sheen = us_smooth(0.04f, 0.0f, z) * (0.2f + 0.6f * st->wet);
					if (sheen > th + 0.3f)
						us_put(c, px, py, 0.2f + 0.1f * st->lvl_s, US_MAT_WATER);
					else if (cls == 2)
						us_put(c, px, py, 0.13f, US_MAT_STEM); /* lusher grass */
					else if (cls == 1)
						us_put(c, px, py, 0.13f, US_MAT_EARTH);
					/* else: dark, sodden hollows (left as background) */
				}
			}
		}
	}
	{
		/* a pixel canvas fills in fast: fewer, dimmer tufts there */
		int nt = (int)(MAX_TUFT * (0.35f + 0.65f * dens) * (ctx->crisp ? 0.4f : 1.0f));
		float green = 1.0f - 0.6f * snowy;
		for (int i = 0; i < nt; i++) {
			float z = 0.02f + 0.98f * powf(st->tz[i], 1.35f);
			float x = st->tu[i] * A, y = ground_y(z);
			float hv = st->tu[(i * 7 + 3) % MAX_TUFT]; /* a second per-tuft random */
			float h = (0.003f + 0.03f * z * z * green) * (0.55f + 0.7f * hv);
			float sw = (0.2f + st->wind_s) * h * 0.7f * (0.6f + 0.4f * us_noise2(x * 3.0f - st->gust_t, i * 0.3f)) +
				   4.0f * h * gust_at(st, x);
			sw += 0.5f * h * st->shiv * sinf(t * 8.0f + i * 2.1f); /* the ripple shivers through it */
			float v = ctx->crisp ? 0.28f + 0.06f * z : 0.14f + 0.2f * z; /* pixel: one step above the meadow tones */
			float bend = (hv - 0.5f) * h * 0.5f;
			hl(c, x, y, x + sw + bend, y - h, v, gm);
			if (z > 0.3f && hv > 0.25f)
				hl(c, x + h * 0.25f, y, x + h * 0.25f + sw * 1.2f + h * 0.3f, y - h * 0.8f, v * 0.85f, gm);
			if (z > 0.3f && hv < 0.75f)
				hl(c, x - h * 0.25f, y, x - h * 0.25f + sw * 0.8f - h * 0.3f, y - h * 0.65f, v * 0.85f, gm);
		}
	}

	/* ---- a lush hedgerow across the meadow in the middle distance, gapped where the brook runs through ---- */
	{
		const float zh = 0.14f;
		float gx = track_x(st, A, zh), gw = brook_hw(zh) * 1.6f + 0.004f;
		float r0 = 0.0045f + 0.03f * zh;
		uint8_t hm = snowy > 0.5f ? US_MAT_STEM : US_MAT_LEAF;
		if (ctx->crisp) {
			for (float x = -0.01f; x < A + 0.01f; x += r0 * 1.15f) {
				if (fabsf(x - gx) < gw)
					continue;
				float n = us_noise2(x * 9.0f, st->so + 5.0f), n2 = us_noise2(x * 23.0f, st->so);
				if (n < -0.45f) /* field gateways and gaps */
					continue;
				float rr = r0 * (0.8f + 0.35f * n2 + 0.3f * n);
				float y = ground_y(zh) - rr * 0.6f;
				/* a dark, rounded mass with lighter leaves catching the sky along its top */
				float hr = rr * (1.3f + 0.5f * (n2 + 0.5f));
				if (snowy > 0.5f)
					us_disc(c, x, y - hr * 0.35f, hr, 0.3f, hm);
				else
					dark_disc(c, x, y - hr * 0.35f, hr, 8, US_MAT_BG);
				us_disc(c, x - hr * 0.25f, y - hr * 0.8f, hr * 0.45f, snowy > 0.5f ? 0.45f : 0.13f, hm);
			}
		} else {
			/* one dark band with a lumpy, leafy top; now and then a hedgerow tree rises out of it; the top
			 * leans with the gust front and its lit rim glints with the shimmer */
			enum { NX = 240, RUN = 40 };
			float base = ground_y(zh) + 0.004f;
			float tx[RUN + 2], ty[RUN + 2], pts[2 * (RUN + 3)];
			int n = 0;
			for (int i = 0; i <= NX; i++) {
				float x = -0.01f + (A + 0.02f) * i / NX;
				float gap = us_noise2(x * 9.0f, st->so + 5.0f);
				int on = fabsf(x - gx) >= gw && gap >= -0.45f;
				if (on) {
					float lump = 0.6f + 0.45f * us_noise2(x * 31.0f, st->so + 2.0f) + 0.25f * fabsf(sinf(x * 160.0f + st->so));
					/* a few hedgerow trees standing up out of it, each its own size */
					float tree = 0.0f;
					for (int k = 0; k < 6; k++) {
						uint32_t th = hsh(k * 7717u + 31u);
						float txk = (0.06f + 0.88f * (k + hf(th)) / 6.0f) * A, tw = 0.022f + 0.02f * hf(th + 1);
						float q = (x - txk) / tw;
						if (q * q < 1.0f && fabsf(txk - gx) > gw + tw)
							tree = fmaxf(tree, (0.7f + 0.6f * hf(th + 2)) * sqrtf(1.0f - q * q) * (0.9f + 0.1f * sinf(x * 210.0f)));
					}
					float h = r0 * (2.6f * lump * us_smooth(-0.45f, -0.3f, gap) + 4.5f * tree);
					tx[n] = x + gust_at(st, x) * h * 1.5f, ty[n] = base - 0.004f - h;
					n++;
				}
				if (n > 0 && (!on || n == RUN + 1 || i == NX)) {
					if (n >= 2) {
						int m = 0;
						for (int k = 0; k < n; k++)
							pts[2 * m] = tx[k], pts[2 * m + 1] = ty[k], m++;
						pts[2 * m] = tx[n - 1], pts[2 * m + 1] = base, m++;
						pts[2 * m] = tx[0], pts[2 * m + 1] = base, m++;
						fill_span(c, pts, m, 0.0f, hm);
						float rv = 0.26f * (0.85f + 0.3f * st->sh * sinf(tx[0] * 40.0f + st->mclock * 3.0f));
						hpoly(c, pts, n, snowy > 0.2f ? 0.3f + 0.4f * snowy : rv, snowy > 0.2f ? US_MAT_SNOW : hm);
						/* a second, dimmer layer of leaves inside the mass, so it reads as a body, not a line */
						for (int k = 0; k < n; k++)
							pts[2 * k + 1] = ty[k] + 0.45f * (base - ty[k]) + 0.002f * sinf(tx[k] * 300.0f);
						hpoly(c, pts, n, rv * 0.4f, hm);
					}
					/* carry the last point into the next run so the band stays joined */
					if (on && i < NX) {
						tx[0] = tx[n - 1], ty[0] = ty[n - 1];
						n = 1;
					} else
						n = 0;
				}
			}
		}
	}

	/* ---- the brook: it meanders down to our feet holding the pale sky, running faster the harder it rains,
	 * between low mossy banks ---- */
	{
		enum { NZ = 64, SEG = 5 };
		float wet_r = us_sat(st->wet * 1.3f - 0.1f) * (1.0f - snowy);
		st->riv_t += dt * (0.025f + 0.11f * st->rain_amt * liquid + 0.04f * st->lvl_s);
		float riv_v = (1.0f - st->freeze) * (0.45f + 0.55f * st->rain_amt);
		float bl[2 * (NZ + 1)], br[2 * (NZ + 1)];
		float bz[NZ + 1];
		for (int i = 0; i <= NZ; i++) {
			float z = 1.03f * powf((float)i / NZ, 1.3f), cx = track_x(st, A, z), hw = brook_hw(z) * (0.85f + 0.15f * wet_r);
			/* each bank wanders on its own: undercut here, a gravel spit there */
			float jl = 1.0f + 0.28f * us_noise2(z * 23.0f, 1.1f), jr = 1.0f + 0.28f * us_noise2(z * 23.0f, 8.3f);
			bz[i] = z;
			bl[2 * i] = cx - hw * jl, br[2 * i] = cx + hw * jr;
			bl[2 * i + 1] = br[2 * i + 1] = ground_y(z);
		}
		float sky = (0.08f + 0.08f * w->daylight + 0.06f * st->lvl_s + 0.04f * st->cent_s) * (1.0f - st->freeze * 0.3f);
		for (int s0 = 0; s0 < NZ; s0 += SEG) {
			int s1 = s0 + SEG < NZ ? s0 + SEG : NZ;
			float q[2 * 2 * (SEG + 1)];
			int n = 0;
			for (int i = s0; i <= s1; i++)
				q[2 * n] = bl[2 * i], q[2 * n + 1] = bl[2 * i + 1], n++;
			for (int i = s1; i >= s0; i--)
				q[2 * n] = br[2 * i], q[2 * n + 1] = br[2 * i + 1], n++;
			float zm = 0.5f * (bz[s0] + bz[s1]);
			float wv = st->freeze > 0.5f ? (ctx->crisp ? 0.62f : 0.3f) : (ctx->crisp ? 0.2f : sky * (0.75f - 0.3f * zm));
			fill_span(c, q, n, wv, st->freeze > 0.5f ? US_MAT_SNOW : US_MAT_WATER);
		}
		/* the banks: a lit lip on each side, mossy tufts along them */
		uint8_t lm = snowy > 0.5f ? US_MAT_SNOW : US_MAT_LEAF;
		if (ctx->crisp) {
			us_polyline(c, bl, NZ + 1, 0.001f, 0.32f, lm);
			us_polyline(c, br, NZ + 1, 0.001f, 0.32f, lm);
		} else {
			for (int i = 2; i < NZ; i += 2) {
				float z = bz[i], mh = 0.002f + 0.012f * z;
				for (int sd = 0; sd < 2; sd++) {
					float x = sd ? br[2 * i] : bl[2 * i], y = bl[2 * i + 1];
					float g = gust_at(st, x) * mh * 3.0f;
					float hq = sinf(i * 7.31f + sd * 3.1f) * 43758.5f;
					hq -= floorf(hq);
					if (hq < 0.5f)
						continue;
					hl(c, x, y, x + g + (sd ? 0.3f : -0.3f) * mh, y - mh * (0.6f + hq), 0.16f + 0.1f * z, lm);
				}
			}
		}
		/* reed and grass tussocks on both banks, leaning out over the water so the edge is never a clean line */
		if (snowy < 0.8f)
			for (int i = 3; i < NZ; i += 3)
				for (int sd = 0; sd < 2; sd++) {
					uint32_t h = hsh(i * 97u + sd * 13u + 555u);
					if (hf(h) < 0.25f)
						continue;
					float z = bz[i], x = sd ? br[2 * i] : bl[2 * i], y = bl[2 * i + 1] + 0.002f * z;
					float out = (sd ? -1.0f : 1.0f) * (0.2f + 0.5f * hf(h + 1)) * brook_hw(z);
					reed_clump(st, c, x + out, y, (0.012f + 0.04f * hf(h + 2)) * z + 0.003f, (0.004f + 0.01f * hf(h + 3)) * z + 0.0015f,
						   6 + (int)(6 * hf(h + 4)), h, ctx->crisp ? 0.22f : 0.0f, ctx->crisp ? 0.42f : 0.1f + 0.16f * z,
						   US_MAT_LEAF, hf(h + 5) < 0.3f);
				}

		/* water running toward us: bright slips sliding down the current */
		for (int k = 0; riv_v > 0.08f && k < 24; k++) {
			float ph = k * 0.618034f + st->riv_t * (0.8f + 0.05f * k);
			ph -= floorf(ph);
			float z = 0.08f + 0.95f * ph * ph, z2 = z - 0.02f - 0.03f * z;
			float off = ((k % 3) - 1) * 0.45f + 0.15f * sinf(k * 2.3f);
			float x0 = track_x(st, A, z) + off * brook_hw(z), y0 = ground_y(z);
			float x1 = track_x(st, A, z2) + off * brook_hw(z2), y1 = ground_y(z2);
			float v = (0.35f + 0.5f * z) * riv_v * sinf(US_PI * ph);
			if (ctx->crisp)
				us_put(c, (int)(x0 * c->s), (int)(y0 * c->s), v > 0.25f ? 0.75f : 0.5f, US_MAT_WATER);
			else
				hl(c, x1, y1, x0, y0, v, US_MAT_WATER);
		}
		/* the sky caught on its surface: trembling strokes across the current */
		if (!ctx->crisp && st->freeze < 0.5f)
			for (int i = 2; i < 2 * NZ; i += 2) {
				float z = 1.03f * (i * 0.5f + 0.25f) / NZ;
				float h1 = sinf(i * 12.9898f) * 43758.5f;
				h1 -= floorf(h1);
				float trem = 0.6f + 0.4f * sinf(t * (2.0f + 3.0f * st->rain_amt) + h1 * 20.0f);
				/* short glints lying along the current (never across it) */
				float off = (h1 - 0.5f) * 1.3f, z2 = z - 0.012f - 0.02f * z * trem;
				float x0 = track_x(st, A, z) + off * brook_hw(z), x1 = track_x(st, A, z2) + off * brook_hw(z2);
				hl(c, x0, ground_y(z), x1, ground_y(z2), (0.08f + 0.22f * z) * trem * (0.7f + 0.6f * st->lvl_s), US_MAT_WATER);
			}
	}

	/* ---- treeline along the horizon (snow-laden in winter) ---- */
	{
		int ntr = 16 + (int)(dens * (MAX_TREES - 16));
		for (int i = 0; i < ntr; i++) {
			tree_t *tr = &st->tr[i];
			float x = tr->u * A, base = HZ + 0.002f;
			float sway = 0.005f * st->wind_s * us_noise2(st->gust_t * 1.5f, i * 1.7f);
			float tx = x + tr->lean * tr->h + sway, ty = base - tr->h;
			if (tr->kind == 0) {
				hl(c, x, base, tx, ty, 0.38f, US_MAT_STEM);
				int tiers = 4 + (int)(tr->h * 55.0f);
				for (int k = 0; k < tiers; k++) {
					float f = (k + 1.0f) / (tiers + 1.0f);
					float px = us_lerp(tx, x, f), py = us_lerp(ty, base, f);
					float bw = tr->h * 0.34f * f;
					float droop = tr->h * 0.16f * (1.0f + 0.5f * snowy);
					if (ctx->crisp)
						us_tri(c, px, py - droop * 0.5f, px - bw, py + droop * 0.5f,px + bw, py + droop * 0.5f, k & 1 ? 0.45f : 0.62f, US_MAT_LEAF);
					else {
						hl(c, px, py - droop * 0.3f, px - bw, py + droop * 0.5f, 0.36f, US_MAT_LEAF);
						hl(c, px, py - droop * 0.3f, px + bw, py + droop * 0.5f, 0.36f, US_MAT_LEAF);
					}
					if (snowy > 0.1f)
						hl(c, px - bw * 0.7f, py + droop * 0.15f, px + bw * 0.7f, py + droop * 0.15f, 0.6f * snowy, US_MAT_SNOW);
				}
			} else {
				/* round-headed tree: trunk + a lumpy crown */
				float cr = tr->h * 0.42f;
				float cx = tx, cy = ty + cr;
				hl(c, x, base, cx, cy, 0.4f, US_MAT_STEM);
				if (ctx->crisp) {
us_disc(c, cx, cy, cr, 0.45f, US_MAT_LEAF);
						us_disc(c, cx - cr * 0.3f, cy - cr * 0.3f, cr * 0.5f, 0.66f, US_MAT_LEAF);
				} else {
					float pts[2 * 17];
					for (int k = 0; k <= 16; k++) {
						float aa = US_TAU * k / 16;
						float rr = cr * (1.0f + 0.12f * sinf(aa * 5.0f + i));
						pts[2 * k] = cx + cosf(aa) * rr;
						pts[2 * k + 1] = cy + sinf(aa) * rr * 0.85f;
					}
					hpoly(c, pts, 17, 0.36f, US_MAT_LEAF);
				}
				if (snowy > 0.1f)
					ellipse(c, cx, cy, cr * 0.9f, cr * 0.75f, US_PI * 1.15f, US_PI * 1.85f, 0.65f * snowy, US_MAT_SNOW);
			}
		}
	}

	/* ---- the weeping willow leaning over the brook ---- */
	willow(st, c, A, t, dens, snowy, ctx->crisp);

	/* ---- puddles: hollows that fill with the wet; frozen in deep winter ---- */
	{
		int np = 3 + (int)(dens * (MAX_PUD - 3) + 0.5f);
		st->npud = np;
		float grow = 0.25f + 1.0f * st->wet;
		for (int i = 0; i < np; i++) {
			pud_t *p = &st->pd[i];
			float x = p->u * A, y = ground_y(p->z);
			float rx = (0.045f + 0.25f * p->z) * p->size * grow;
			float ry = rx * (0.08f + 0.26f * p->z);
			st->px[i] = x;
			st->py[i] = y;
			st->prx[i] = rx;
			st->pry[i] = ry;
			if (ctx->crisp) {
				/* filled water, rim of mud */
				int y0 = (int)floorf((y - ry) * c->s), y1 = (int)ceilf((y + ry) * c->s);
				for (int py = y0; py <= y1; py++) {
					float fy = ((py + 0.5f) / c->s - y) / ry;
					if (fy * fy >= 1.0f)
						continue;
					float hw = rx * sqrtf(1.0f - fy * fy);
					int x0 = (int)floorf((x - hw) * c->s + 0.5f), x1 = (int)floorf((x + hw) * c->s - 0.5f);
					for (int px = x0; px <= x1; px++)
						if ((unsigned)px < (unsigned)c->w && (unsigned)py < (unsigned)c->h) {
							size_t o = (size_t)py * c->w + px;
							c->ink[o] = (uint8_t)(255.0f * (st->freeze > 0.5f ? 0.8f : 0.2f));
							c->mat[o] = st->freeze > 0.5f ? US_MAT_SNOW : US_MAT_WATER;
						}
				}
			} else {
				/* the water itself: it holds the pale sky (bright at the far side, darker toward us) */
				{
					int y0 = (int)floorf((y - ry) * c->s), y1 = (int)ceilf((y + ry) * c->s);
					float sky = (0.07f + 0.08f * w->daylight + 0.06f * st->lvl_s + 0.04f * st->cent_s) * (1.0f - st->freeze * 0.5f);
					for (int py = y0 < 0 ? 0 : y0; py <= y1 && py < c->h; py++) {
						float fy = ((py + 0.5f) / c->s - y) / ry;
						if (fy * fy >= 1.0f)
							continue;
						float hw = rx * sqrtf(1.0f - fy * fy);
						int x0 = (int)floorf((x - hw) * c->s + 0.5f), x1 = (int)floorf((x + hw) * c->s - 0.5f);
						if (x0 < 0)
							x0 = 0;
						if (x1 > c->w - 1)
							x1 = c->w - 1;
						float g = 0.5f - 0.5f * fy;
						int iv = (int)(255.0f * sky * (0.35f + 0.65f * g * g));
						uint8_t *ink = c->ink + (size_t)py * c->w, *mt = c->mat + (size_t)py * c->w;
						for (int px = x0; px <= x1; px++)
							if (iv > ink[px]) {
								ink[px] = (uint8_t)iv;
								mt[px] = US_MAT_WATER;
							}
					}
				}
				/* far rim only (the near rim is hidden by the lip of the hollow) + the near lip */
				ellipse(c, x, y, rx, ry, US_PI, US_TAU, 0.3f + 0.15f * st->freeze, US_MAT_WATER);
				ellipse(c, x, y, rx, ry, 0.15f, US_PI - 0.15f, 0.18f, US_MAT_EARTH);
			}
			/* sky reflected in the water: a few trembling horizontal strokes */
			int nref = 2 + (int)(p->z * 7.0f);
			float trem = (0.4f + st->rain_amt * liquid) * (1.0f - st->freeze);
			for (int k = 0; k < nref; k++) {
				float h1 = sinf(k * 12.9898f + i * 78.233f) * 43758.5f;
				h1 -= floorf(h1);
				float fy = -0.75f + 1.5f * (k + 0.5f) / nref;
				float hw = sqrtf(us_sat(1.0f - fy * fy)) * rx;
				float len = hw * (0.25f + 0.5f * h1) * (0.7f + 0.3f * sinf(t * (1.0f + 2.0f * trem) + h1 * 9.0f + p->ph));
				float off = (h1 - 0.5f) * (hw - len) * 1.6f + 0.004f * trem * us_noise2(t * 3.0f, k + i * 5.0f);
				float yy = y + fy * ry;
				float v = (0.16f + 0.2f * (1.0f - fabsf(fy))) * (1.0f + 0.8f * st->freeze);
				hl(c, x + off - len, yy, x + off + len, yy, v, US_MAT_WATER);
			}
			/* the break in the clouds caught in the water: a broken pale column under it */
			{
				float hx = brk_x;
				float lit = brk_v;
				if (fabsf(hx - x) < rx * 0.8f && lit > 0.1f) {
					float hw = rx * sqrtf(us_sat(1.0f - ((hx - x) / rx) * ((hx - x) / rx)));
					(void)hw;
					int nk = 3 + (int)(p->z * 6.0f);
					for (int k = 0; k < nk; k++) {
						float fy = -0.8f + 1.6f * (k + 0.5f) / nk;
						float wob = 0.003f * trem * us_noise2(t * 4.0f + k, i * 3.0f);
						float len = (0.002f + 0.006f * p->z) * (0.6f + 0.4f * sinf(t * 3.0f + k * 1.7f));
						float yy = y + fy * ry;
						hl(c, hx + wob - len, yy, hx + wob + len, yy, (0.55f - 0.25f * fabsf(fy)) * lit, US_MAT_LIGHT);
					}
				}
			}
			/* ice: a couple of crack lines */
			if (st->freeze > 0.3f && rx * c->s > 6.0f) {
				for (int k = 0; k < 3; k++) {
					float h1 = sinf(k * 7.13f + i * 3.7f) * 43758.5f;
					h1 -= floorf(h1);
					float a0 = h1 * US_TAU;
					float cx0 = x + cosf(a0) * rx * 0.3f, cy0 = y + sinf(a0) * ry * 0.3f;
					float cx1 = x + cosf(a0 + 2.5f) * rx * 0.85f, cy1 = y + sinf(a0 + 2.5f) * ry * 0.85f;
					hl(c, cx0, cy0, cx1, cy1, 0.8f * st->freeze, US_MAT_WATER);
				}
			}
		}
	}

	/* ---- tussocks and rush clumps all across the meadow, bigger toward us ---- */
	if (snowy < 0.7f) {
		int ntc = (int)(18 + 40 * dens);
		for (int k = 0; k < ntc; k++) {
			uint32_t h = hsh(k * 0x9e3779b9u + 4242u);
			float z = 0.1f + 0.85f * sqrtf(hf(h));
			float x = hf(h + 1) * A, y = ground_y(z);
			if (fabsf(x - track_x(st, A, z)) < brook_hw(z) * 1.3f + 0.01f)
				continue;
			int wet_spot = 0;
			for (int q = 0; q < st->npud && !wet_spot; q++) {
				float qx = (x - st->px[q]) / (st->prx[q] + 0.01f), qy = (y - st->py[q]) / (st->pry[q] + 0.006f);
				wet_spot = qx * qx + qy * qy < 1.0f;
			}
			if (wet_spot)
				continue;
			reed_clump(st, c, x, y, (0.012f + 0.045f * hf(h + 2)) * z * (1.0f - 0.5f * snowy), (0.006f + 0.012f * hf(h + 3)) * z + 0.001f,
				   7 + (int)(8 * hf(h + 4)), h, ctx->crisp ? 0.22f : 0.0f, ctx->crisp ? 0.42f : 0.1f + 0.14f * z, US_MAT_LEAF,
				   hf(h + 5) < 0.3f);
		}
	}

	/* ---- rushes and sedge at the puddles' edges ---- */
	if (snowy < 0.7f)
		for (int i = 0; i < st->npud; i++) {
			float z = st->pd[i].z;
			for (int sd = -1; sd <= 1; sd += 2) {
				uint32_t h = hsh(i * 7919u + (sd > 0 ? 11u : 5u));
				if (hf(h) < 0.25f - 0.2f * dens)
					continue;
				float x = st->px[i] + sd * st->prx[i] * (0.85f + 0.12f * hf(h + 1)), y = st->py[i] + st->pry[i] * 0.3f;
				reed_clump(st, c, x, y, (0.015f + 0.05f * z) * (0.7f + 0.5f * hf(h + 2)) * (1.0f - 0.5f * snowy),
					   0.004f + 0.012f * z, 7 + (int)(6 * hf(h + 3)), h, ctx->crisp ? 0.22f : 0.0f,
					   ctx->crisp ? 0.45f : 0.14f + 0.14f * z, US_MAT_LEAF, 0);
			}
		}

	/* ---- stones at the brook's edges and the rims of the hollows; wet tops catch the light ---- */
	for (int i = 0; i < NSTONE; i++) {
		float z = st->stz[i], x = st->stu[i] * A, y = ground_y(z);
		float sr = (0.003f + 0.012f * z) * st->sts[i];
		float sv = 0.26f + 0.14f * z, hv = us_sat(0.2f + 0.45f * st->wet * liquid + 0.35f * st->sh) * (0.5f + 0.5f * z);
		uint8_t sm = snowy > 0.5f ? US_MAT_SNOW : US_MAT_EARTH;
		if (ctx->crisp) {
			us_disc(c, x, y - sr * 0.3f, sr, 0.3f, sm);
			us_put(c, (int)((x - sr * 0.3f) * c->s), (int)((y - sr * 0.9f) * c->s), hv + 0.2f, US_MAT_WATER);
		} else {
			ellipse(c, x, y - sr * 0.2f, sr, sr * 0.62f, US_PI, US_TAU, sv, sm);
			hl(c, x - sr, y - sr * 0.2f, x + sr, y - sr * 0.2f, sv * 0.6f, sm);
			ellipse(c, x - sr * 0.15f, y - sr * 0.45f, sr * 0.45f, sr * 0.2f, US_PI * 1.1f, US_PI * 1.6f, hv, US_MAT_WATER);
		}
	}

	/* mushrooms at the stones' feet; the snail's flat stone and the snail gliding over it */
	draw_mushrooms(st, ctx, c, A, snowy);
	{
		float sx, sy, hw, hh;
		slab_geom(st, A, &sx, &sy, &hw, &hh);
		uint8_t sm = snowy > 0.5f ? US_MAT_SNOW : US_MAT_EARTH;
		draw_slab(c, sx, sy, hw, hh, ctx->crisp ? 0.26f : 0.42f, us_sat(0.15f + 0.3f * st->wet * liquid + 0.35f * st->sn_gl), sm);
		snail_step(st, a, A, dt, rdt);
		if (snowy < 0.3f && st->freeze < 0.5f)
			draw_snail(st, c, A, t);
	}

	/* the nearest puddle: the frog's, and where the heavy drops fall */
	int near_p = 0;
	for (int k = 1; k < st->npud; k++)
		if (st->pd[k].z > st->pd[near_p].z)
			near_p = k;
	if (st->freeze < 0.5f && liquid > 0.3f) {
		/* each puddle listens to its own band of the mids: the melody rings across the field like keys */
		for (int k = 0; k < st->npud && k < 10; k++) {
			int b = 10 + k;
			float bv = a->bands[b];
			st->pacc[k] += rdt * 0.4f * bv * bv * bv;
			if (((btrig >> b) & 1u) || st->pacc[k] >= 1.0f) {
				st->pacc[k] = 0.0f;
				pud_ring(st, k, A, 0.14f + 0.16f * bv, 1);
			}
		}
		/* the kick: a heavy drop lets go into the near puddle, and a big ring opens on every other one */
		if (kick_hit) {
			pud_ring(st, near_p, A, 0.5f, 2);
			for (int k = 0; k < st->npud; k++)
				if (k != near_p)
					pud_ring(st, k, A, 0.75f, 3);
		}
		/* the snare: a burst of drops pocks every puddle at once */
		if (snare_hit)
			for (int k = 0; k < st->npud; k++) {
				int n = 3 + (int)((4.0f + 8.0f * dens) * st->pd[k].z);
				for (int q = 0; q < n; q++)
					pud_ring(st, k, A, us_randr(r, 0.08f, 0.2f), 4);
			}
	}

	/* ---- ripple rings in the puddles (perspective ellipses, clipped to their puddle) ---- */
	for (int i = 0; i < st->nrg;) {
		ring_t *g = &st->rg[i];
		g->age += dt;
		float f = g->age / g->life;
		if (f >= 1.0f) {
			*g = st->rg[--st->nrg];
			continue;
		}
		float e = 1.0f - (1.0f - f) * (1.0f - f);
		float rr = g->rmax * e;
		float v = (1.0f - f) * (0.5f + 0.5f * g->z);
		float x = g->u * A;
		uint8_t m = US_MAT_WATER;
		if (g->kind == 1) {
			/* a note: three slow crests spreading one after another */
			float fv = (1.0f - f) * sqrtf(1.0f - f) * (0.25f + 0.3f * g->z);
			for (int q = 0; q < 3; q++) {
				float fq = f * 1.3f - q * 0.15f;
				if (fq <= 0.0f)
					break;
				float rq = g->rmax * (1.0f - (1.0f - us_sat(fq)) * (1.0f - us_sat(fq)));
				if (rq * c->s < 1.5f)
					continue;
				ellipse(c, x, g->y, rq, rq * g->flat, 0, US_TAU, fv * (1.0f - 0.25f * q), m);
			}
			i++;
			continue;
		}
		if (g->kind == 3) {
			/* a kick ring: a bold crest racing out with a second one behind it */
			float fv = (1.0f - f) * (0.75f + 0.25f * g->z);
			if (rr * c->s >= 1.0f)
				ellipse(c, x, g->y, rr, rr * g->flat, 0, US_TAU, fv, m);
			float r2 = rr * 0.6f;
			if (r2 * c->s >= 1.0f)
				ellipse(c, x, g->y, r2, r2 * g->flat, 0, US_TAU, fv * 0.6f, m);
			i++;
			continue;
		}
		if (g->kind == 2) {
			v = us_sat(v * 1.3f);
			if (g->age < 0.14f) { /* a full crown of spray */
				float k = 1.0f - g->age / 0.14f, hh = 0.03f * g->z * k, cr = g->rmax * 0.18f;
				for (int q = 0; q < 7; q++) {
					float aa = US_PI * (0.1f + 0.8f * q / 6.0f);
					float bx = x - cosf(aa) * cr, by = g->y + 0.3f * sinf(aa) * cr * g->flat;
					hl(c, bx, by, bx - cosf(aa) * hh * 0.5f, by - hh * (0.6f + 0.4f * sinf(aa)), 0.8f * k + 0.2f, m);
				}
			} else if (g->age < 0.45f) { /* the jet rises and falls back */
				float jh = 0.04f * g->z * sinf(US_PI * (g->age - 0.14f) / 0.31f);
				hl(c, x, g->y, x, g->y - jh, 0.7f, m);
				us_point(c, x, g->y - jh - 0.002f * g->z, 0.0012f + 0.0018f * g->z, 0.9f, m);
			}
		}
		if (ctx->crisp && rr * c->s < 1.0f)
			us_point(c, x, g->y, 0.001f, v, m);
		else
			ellipse(c, x, g->y, rr, rr * g->flat, 0, US_TAU, v, m);
		if (g->z > 0.35f && rr > 0.006f)
			ellipse(c, x, g->y, rr * 0.62f, rr * 0.62f * g->flat, 0, US_TAU, v * 0.55f, m);
		/* first instant: the drop's crown, then a little jet */
		if (g->kind == 2) {
		} else if (g->age < 0.09f && g->z > 0.3f) {
			float hh = 0.012f * g->z * (1.0f - g->age / 0.09f);
			hl(c, x - hh * 0.4f, g->y, x - hh * 0.6f, g->y - hh, 0.75f, m);
			hl(c, x + hh * 0.4f, g->y, x + hh * 0.6f, g->y - hh, 0.75f, m);
		} else if (g->age < 0.25f && g->z > 0.6f) {
			float jh = 0.014f * g->z * sinf(US_PI * (g->age - 0.09f) / 0.16f);
			us_point(c, x, g->y - jh, 0.0012f + 0.001f * g->z, 0.8f, m);
		}
		i++;
	}

	/* ---- meadow flowers: stems and heads that nod when the drops strike them and lean with the wind ---- */
	{
		float bloomy = us_sat(1.0f - snowy * 1.5f) * (0.35f + 0.65f * us_sat(us_world_season_w(w, 0) + us_world_season_w(w, 1) + 0.6f * autumn));
		int nf = (int)(MAX_FLW * (0.3f + 0.7f * dens) * bloomy);
		float hit_p = (0.4f + 6.0f * st->rain_amt * liquid) * dt;
		float seed = us_smooth(0.4f, 0.9f, autumn);
		for (int i = 0; i < nf; i++) {
			flw_t *f = &st->fw[i];
			float z = f->z, x = f->u * A, by = ground_y(z);
			/* not in a puddle, not on the track */
			int skip = fabsf(x - track_x(st, A, z)) < brook_hw(z) * 1.4f + 0.004f;
			for (int k = 0; k < st->npud && !skip; k++) {
				float qx = (x - st->px[k]) / (st->prx[k] * 1.1f), qy = (by - st->py[k]) / (st->pry[k] * 1.3f);
				skip = qx * qx + qy * qy < 1.0f;
			}
			if (skip)
				continue;
			/* a drop strikes the head: a kick, then a damped nod back */
			if (us_rand(r) < hit_p * z)
				f->nodv += us_randr(r, 4.0f, 9.0f) * (0.5f + 0.5f * st->heavy);
			f->nodv += (-28.0f * f->nod - 3.5f * f->nodv) * dt;
			f->nod += f->nodv * dt;
			float h = (0.01f + 0.085f * z * z) * f->h;
			float sw = (0.1f + 0.7f * st->wind_s * (0.5f + gust)) * 0.4f * (0.6f + 0.4f * us_noise2(x * 3.0f - st->gust_t, f->ph)) +
				   2.0f * gust_at(st, x);
			float a = sw + 0.35f * f->nod;
			float hx = x + sinf(a) * h, hy = by - cosf(a) * h;
			float mx = x + sinf(a * 0.4f) * h * 0.5f, my = by - cosf(a * 0.4f) * h * 0.5f;
			float sv = 0.22f + 0.25f * z;
			if (ctx->crisp) {
				us_line(c, x, by, mx, my, 0.001f, sv + 0.1f, US_MAT_STEM);
				us_line(c, mx, my, hx, hy, 0.001f, sv + 0.1f, US_MAT_STEM);
			} else {
				float pts[6] = {x, by, mx, my, hx, hy};
				hpoly(c, pts, 3, sv, US_MAT_STEM);
				if (z > 0.45f) { /* a leaf */
					float lx = us_lerp(x, mx, 0.6f), ly = us_lerp(by, my, 0.6f);
					float side = (i & 1) ? 1.0f : -1.0f;
					hl(c, lx, ly, lx + side * h * 0.22f, ly - h * 0.12f, sv * 0.9f, US_MAT_LEAF);
				}
			}
			float hr = 0.0016f + 0.0075f * z;
			if (seed > 0.5f) { /* autumn: seed heads */
				us_point(c, hx, hy, hr * 0.35f, 0.4f, US_MAT_STEM);
				continue;
			}
			uint8_t pm = f->kind == 0 ? US_MAT_LIGHT : f->kind == 1 ? US_MAT_BLOOM : US_MAT_ACCENT;
			float pv = 0.62f + 0.3f * z;
			if (ctx->crisp || hr * c->s < 3.0f) {
				us_point(c, hx, hy, ctx->crisp ? 0.0012f + 0.004f * z : hr * 0.5f, pv, pm);
				if (ctx->crisp && f->kind == 2 && z > 0.5f)
					us_put(c, (int)(hx * c->s), (int)(hy * c->s), 0.8f, US_MAT_LIGHT);
				continue;
			}
			/* petals; the head tips over with the nod */
			int np = f->kind == 2 ? 9 : 5;
			float tilt = 0.55f + 0.25f * cosf(a * 2.0f);
			for (int k = 0; k < np; k++) {
				float pa = f->ph + US_TAU * k / np;
				float pr = hr * (f->kind == 0 ? 0.6f : 1.0f);
				hl(c, hx + cosf(pa) * pr * 0.25f, hy + sinf(pa) * pr * 0.25f * tilt, hx + cosf(pa) * pr, hy + sinf(pa) * pr * tilt,
				   pv, pm);
			}
			if (f->kind == 0)
				us_point(c, hx, hy, hr * 0.45f, pv, pm);
			else
				us_point(c, hx, hy, hr * 0.22f, 0.85f, f->kind == 2 ? US_MAT_LIGHT : pm);
		}
	}

	/* ---- a frog on the lip of the near puddle: its throat sac sings with the low mids, it leaps in on a
	 * snare and swims back with only its eyes above the water ---- */
	if (snowy < 0.3f && st->freeze < 0.3f && st->npud > 0) {
		const pud_t *p = &st->pd[near_p];
		float z = p->z, F = 0.045f * z, side = st->frog_side, dir = -side;
		float sx = st->px[near_p] + side * st->prx[near_p] * 1.0f, sy = st->py[near_p] + st->pry[near_p] * 0.25f;
		float ex = st->px[near_p] + side * st->prx[near_p] * 0.45f, ey = st->py[near_p] - st->pry[near_p] * 0.1f;
		st->frog_cool -= dt;
		st->frog_t += dt;
		/* the snare startles it: it leaps into the water */
		if (st->frog_st == 0 && snare_hit && st->frog_cool <= 0.0f && us_rand(r) < 0.5f) {
			st->frog_st = 1;
			st->frog_t = 0;
		}
		/* throat: breathes slowly in silence, balloons with the low mids */
		float th_t = 0.12f + 0.06f * sinf(t * 2.3f) + 0.9f * st->lm_s * st->lm_s;
		st->frog_th = us_approach(st->frog_th, th_t, th_t > st->frog_th ? 0.06f : 0.2f, rdt);
		if (st->frog_st == 1) {
			float u = st->frog_t / 0.4f;
			if (u >= 1.0f) {
				ring_t *g = add_ring(st, ex / A, ey, z, fminf(st->prx[near_p] * 0.4f, 0.01f + 0.04f * z));
				if (g)
					g->kind = 2;
				st->frog_st = 2;
				st->frog_t = 0;
			} else {
				/* stretched out mid-leap */
				float jx = us_lerp(sx, ex, u), jy = us_lerp(sy, ey, u) - 0.07f * z * sinf(US_PI * u);
				float ang = (u - 0.5f) * 1.2f;
				float cx = cosf(ang) * dir, cy = sinf(ang);
				hl(c, jx - cx * F * 0.45f, jy - cy * F * 0.45f, jx + cx * F * 0.45f, jy + cy * F * 0.45f, 0.6f, US_MAT_LEAF);
				hl(c, jx - cx * F * 0.45f, jy - cy * F * 0.45f, jx - cx * F * 1.1f, jy - cy * F * 0.8f + F * 0.15f, 0.5f, US_MAT_LEAF);
				us_point(c, jx, jy, ctx->crisp ? 0.002f : F * 0.22f, 0.55f, US_MAT_LEAF);
			}
		} else if (st->frog_st == 2) {
			float u = st->frog_t / 3.2f;
			if (u >= 1.0f) {
				st->frog_st = 0;
				st->frog_cool = 4.0f;
			} else {
				/* two eyes gliding back to the bank, a V of wake behind them */
				float q = us_smooth(0.0f, 1.0f, u);
				float hx = us_lerp(ex, sx - side * F * 0.4f, q), hy = us_lerp(ey, sy, q);
				float wv = 0.5f * (1.0f - u) + 0.15f;
				us_point(c, hx - F * 0.12f, hy - F * 0.08f, ctx->crisp ? 0.001f : F * 0.07f, 0.8f, US_MAT_LEAF);
				us_point(c, hx + F * 0.12f, hy - F * 0.08f, ctx->crisp ? 0.001f : F * 0.07f, 0.8f, US_MAT_LEAF);
				if (!ctx->crisp) {
					float wl = F * (1.2f + 0.6f * sinf(t * 5.0f));
					hl(c, hx, hy, hx + side * wl, hy - wl * 0.18f, wv, US_MAT_WATER);
					hl(c, hx, hy, hx + side * wl, hy + wl * 0.18f, wv, US_MAT_WATER);
				}
			}
		} else {
			/* sitting on the bank in profile, facing the water */
			float X = sx, Y = sy;
			if (ctx->crisp) {
				us_disc(c, X - dir * F * 0.08f, Y - F * 0.2f, F * 0.32f, 0.75f, US_MAT_LEAF);
				us_disc(c, X + dir * F * 0.25f, Y - F * 0.28f, F * 0.18f, 0.8f, US_MAT_LEAF);
				us_put(c, (int)((X + dir * F * 0.22f) * c->s), (int)((Y - F * 0.45f) * c->s), 0.9f, US_MAT_LIGHT);
				if (st->frog_th > 0.3f)
					us_disc(c, X + dir * F * 0.32f, Y - F * 0.08f, F * (0.06f + 0.18f * st->frog_th), 0.75f, US_MAT_BLOOM);
			} else {
				static const float body[] = {-0.45f, -0.02f, -0.5f, -0.16f, -0.34f, -0.36f, -0.06f, -0.42f, 0.12f, -0.4f,
							     0.3f,  -0.34f, 0.46f, -0.22f, 0.38f, -0.14f, 0.24f, -0.1f};
				static const float leg[] = {-0.38f, -0.06f, -0.06f, -0.2f, -0.06f, 0.0f, 0.1f, 0.0f};
				static const float arm[] = {0.18f, -0.12f, 0.22f, 0.0f, 0.32f, 0.0f};
				float pts[18];
				for (int k = 0; k < 9; k++) {
					pts[2 * k] = X + dir * body[2 * k] * F;
					pts[2 * k + 1] = Y + body[2 * k + 1] * F;
				}
				hpoly(c, pts, 9, 0.55f, US_MAT_LEAF);
				for (int k = 0; k < 4; k++) {
					pts[2 * k] = X + dir * leg[2 * k] * F;
					pts[2 * k + 1] = Y + leg[2 * k + 1] * F;
				}
				hpoly(c, pts, 4, 0.45f, US_MAT_LEAF);
				for (int k = 0; k < 3; k++) {
					pts[2 * k] = X + dir * arm[2 * k] * F;
					pts[2 * k + 1] = Y + arm[2 * k + 1] * F;
				}
				hpoly(c, pts, 3, 0.45f, US_MAT_LEAF);
				ellipse(c, X + dir * 0.17f * F, Y - 0.44f * F, 0.08f * F, 0.07f * F, US_PI, US_TAU, 0.6f, US_MAT_LEAF);
				us_point(c, X + dir * 0.18f * F, Y - 0.43f * F, F * 0.035f, 0.9f, US_MAT_LIGHT);
				float tr = F * (0.04f + 0.15f * st->frog_th);
				ellipse(c, X + dir * (0.3f + 0.3f * tr / F) * F, Y - 0.1f * F + tr * 0.3f, tr, tr * 0.8f, 0, US_TAU,
					0.35f + 0.5f * us_sat(st->frog_th), US_MAT_BLOOM);
			}
		}
	}

	/* ---- the blackbird working the turf ---- */
	blackbird_step(st, a, A, dt);
	draw_blackbird(st, c, A, t);

	/* ---- reed beds along the brook, a mossy boulder with the crow on it, a web strung between two rushes,
	 * and the willow's beads dripping ---- */
	{
		float bside = st->bank_side;
		/* reed beds: both banks, receding; their heads throw spray to the hat bands */
		float rb_x[NREEDB], rb_y[NREEDB], rb_z[NREEDB];
		int nrb = 0;
		if (snowy < 0.8f) {
			int nr = (int)(10 + 14 * dens);
			for (int k = 0; k < nr; k++) {
				uint32_t h = hsh(k * 2246822519u + 1234u);
				float z = 0.16f + 0.84f * powf((k + hf(h)) / nr, 1.15f);
				float sd = (k & 1) ? bside : -bside;
				float x = track_x(st, A, z) + sd * (brook_hw(z) * (1.0f + 0.3f * hf(h + 1)) + 0.004f * z);
				float y = ground_y(z) + 0.002f * z;
				int wet_spot = 0;
				for (int q = 0; q < st->npud && !wet_spot; q++) {
					float qx = (x - st->px[q]) / (st->prx[q] + 0.01f), qy = (y - st->py[q]) / (st->pry[q] + 0.005f);
					wet_spot = qx * qx + qy * qy < 1.0f;
				}
				if (wet_spot)
					continue;
				float hh = (0.04f + 0.1f * hf(h + 2)) * z * (1.0f - 0.5f * snowy);
				float sp = (0.006f + 0.014f * hf(h + 3)) * z + 0.002f;
				reed_clump(st, c, x, y, hh, sp, 8 + (int)(9 * hf(h + 4)), h, ctx->crisp ? 0.22f : 0.0f,
					   ctx->crisp ? 0.45f : 0.16f + 0.14f * z, US_MAT_LEAF, hf(h + 5) < 0.5f);
				if (nrb < NREEDB && z > 0.3f) {
					rb_x[nrb] = x, rb_y[nrb] = y - hh * 0.9f, rb_z[nrb] = z;
					nrb++;
				}
			}
		}
		/* hats: each reed bed answers its own band of the highs with spray shaken off its heads */
		if (hat_hit)
			st->reed_rr = (float)(1 + ((int)st->reed_rr) % 6);
		for (int k = 1; k <= 6 && k < nrb; k++) {
			int b = 23 + k;
			float z = rb_z[k], top = rb_y[k];
			st->crown_acc[k] += rdt * 3.0f * a->bands[b] * a->bands[b] * a->bands[b];
			int fire = ((btrig >> b) & 1u) || st->crown_acc[k] >= 1.0f || (hat_hit && (int)st->reed_rr == k);
			if (fire)
				st->crown_acc[k] = 0.0f;
			if (fire && liquid > 0.5f) {
				st->crown[k] = 1.0f;
				splash(st, rb_x[k] / A, top, z * 0.8f, 0.0f, 3);
			}
			st->crown[k] = us_approach(st->crown[k], 0.0f, 0.2f, rdt);
			if (st->crown[k] < 0.04f)
				continue;
			float cv = st->crown[k], hh = 0.011f * z * (1.2f - cv), sp = 0.003f * z;
			if (ctx->crisp) {
				us_put(c, (int)((rb_x[k] - sp) * c->s), (int)((top - hh) * c->s), 0.8f * cv, US_MAT_WATER);
				us_put(c, (int)((rb_x[k] + sp) * c->s), (int)((top - hh) * c->s), 0.8f * cv, US_MAT_WATER);
			} else
				for (int q = -2; q <= 2; q++) {
					float bx = rb_x[k] + q * sp * 0.6f;
					hl(c, bx, top, bx + q * sp * 0.7f, top - hh * (1.0f - 0.12f * q * q), 0.85f * cv, US_MAT_WATER);
				}
		}

		/* the mossy boulder by the brook (the crow's perch) */
		float bz = 0.54f, bxx = track_x(st, A, bz) + bside * (brook_hw(bz) + 0.045f), byy = ground_y(bz);
		float bR = 0.032f;
		{
			float pts[2 * 21];
			for (int k = 0; k <= 20; k++) {
				float an = US_PI * k / 20.0f;
				float rr = bR * (1.0f + 0.08f * sinf(an * 5.0f + 1.3f));
				pts[2 * k] = bxx - cosf(an) * rr * 1.25f;
				pts[2 * k + 1] = byy - sinf(an) * rr * 0.85f + 0.004f;
			}
			fill_span(c, pts, 21, ctx->crisp ? 0.2f : 0.0f, snowy > 0.5f ? US_MAT_SNOW : US_MAT_EARTH);
			hpoly(c, pts, 21, ctx->crisp ? 0.36f : 0.3f + 0.15f * st->sh, snowy > 0.5f ? US_MAT_SNOW : US_MAT_EARTH);
			/* moss on its shoulders, and a wet sheen */
			for (int k = 0; k < 9; k++) {
				float an = US_PI * (0.25f + 0.5f * k / 8.0f);
				float mx = bxx - cosf(an) * bR * 1.2f, my = byy - sinf(an) * bR * 0.82f + 0.004f;
				hl(c, mx, my, mx + (k & 1 ? 0.002f : -0.0015f) + gust_at(st, mx) * 0.01f, my - 0.004f - 0.002f * (k % 3), 0.32f,
				   snowy > 0.5f ? US_MAT_SNOW : US_MAT_LEAF);
			}
			if (!ctx->crisp)
				ellipse(c, bxx - bR * 0.3f, byy - bR * 0.55f, bR * 0.45f, bR * 0.18f, US_PI * 1.1f, US_PI * 1.7f,
					us_sat(0.15f + 0.35f * st->wet * liquid + 0.35f * st->sh), US_MAT_WATER);
		}

		/* an orb web strung between two rushes at the boulder's foot, beaded with rain the shimmer lights */
		if (!ctx->crisp && snowy < 0.4f) {
			float R = 0.014f;
			float sx0 = bxx - bside * (bR * 1.3f + 0.006f), sx1 = sx0 - bside * (2.6f * R + 0.008f);
			float sy = byy + 0.006f, hgt = 0.075f;
			float lean = gust_at(st, sx0) * 0.25f;
			hl(c, sx0, sy, sx0 + lean, sy - hgt, 0.3f, US_MAT_LEAF);
			hl(c, sx1, sy, sx1 + lean * 1.2f, sy - hgt * 0.9f, 0.3f, US_MAT_LEAF);
			float cx0 = 0.5f * (sx0 + sx1) + lean * 0.6f, cy0 = sy - hgt * 0.6f;
			cx0 += 0.0015f * us_noise2(t * 0.7f, 3.3f) + 0.002f * st->ri * sinf(t * 6.0f);
			const int NSP = 11;
			float sv = 0.13f + 0.06f * st->wet;
			for (int k = 0; k < NSP; k++) {
				float aa = US_TAU * k / NSP + 0.2f;
				float rr = R * (0.85f + 0.15f * sinf(k * 2.7f));
				hl(c, cx0, cy0, cx0 + cosf(aa) * rr, cy0 + sinf(aa) * rr * 0.92f, sv, US_MAT_STEM);
			}
			hl(c, cx0 - R, cy0 - R * 0.3f, sx0 + lean * 0.6f, cy0 - R * 0.4f, sv, US_MAT_STEM);
			hl(c, cx0 + R, cy0 - R * 0.2f, sx1 + lean * 0.7f, cy0 - R * 0.3f, sv, US_MAT_STEM);
			float pts[2 * 61];
			int n = 0;
			for (int k = 0; k <= 60; k++) {
				float aa = US_TAU * k / 12.0f + 0.2f, rr = R * (0.18f + 0.72f * k / 60.0f);
				pts[2 * n] = cx0 + cosf(aa) * rr;
				pts[2 * n + 1] = cy0 + sinf(aa) * rr * 0.92f;
				n++;
			}
			hpoly(c, pts, n, sv * 0.9f, US_MAT_STEM);
			for (int k = 0; k < 14; k++) {
				float h1 = sinf(k * 12.9898f + 4.1f) * 43758.5f;
				h1 -= floorf(h1);
				float aa = US_TAU * (int)(h1 * NSP) / NSP + 0.2f, rr = R * (0.3f + 0.6f * (k / 14.0f));
				float gl = fmaxf(st->air_s, st->sh) * us_sat(sinf(t * 1.9f + k * 2.3f) * 1.4f);
				us_point(c, cx0 + cosf(aa) * rr, cy0 + sinf(aa) * rr * 0.92f, 0.0011f + 0.0008f * gl,
					 us_sat(0.3f + 0.7f * gl + 0.15f * st->wet), US_MAT_WATER);
			}
		}

		/* beads: rain gathers on the willow's strand tips, the drops grow and let go */
		st->bead_acc += dt * (1.5f + 30.0f * st->rain_amt) * liquid * (1.0f - st->freeze);
		while (st->bead_acc >= 1.0f && st->nbd < MAX_BEAD) {
			st->bead_acc -= 1.0f;
			bead_t *b = &st->bd[st->nbd++];
			b->strand = (int)(us_rand(r) * NWSTR);
			b->size = 0.1f;
		}
		if (st->bead_acc > 1.0f)
			st->bead_acc = 1.0f;
		if (hat_hit && st->nbd > 0) { /* a hat shakes the fattest bead off */
			int bi = 0;
			for (int i = 1; i < st->nbd; i++)
				if (st->bd[i].size > st->bd[bi].size)
					bi = i;
			if (st->bd[bi].size > 0.4f)
				st->bd[bi].size = 1.0f;
		}
		for (int i = 0; i < st->nbd;) {
			bead_t *b = &st->bd[i];
			b->size += dt * (0.15f + 0.8f * st->rain_amt) * liquid;
			float x = st->wsx[b->strand], y = st->wsy[b->strand];
			float z = 0.3f;
			if (b->size >= 1.0f || st->freeze > 0.5f || y <= 0.0f) {
				if (st->nsp < MAX_SPL && st->freeze < 0.5f && y > 0.0f) {
					spl_t *s = &st->sp[st->nsp++];
					s->u = x / A;
					s->y = y + 0.002f;
					s->z = z;
					s->vx = 0;
					s->vy = 0.05f;
					s->life = 1.0f;
				}
				*b = st->bd[--st->nbd];
				continue;
			}
			float br = (0.0007f + 0.0026f * z) * (0.5f + 0.5f * b->size);
			float glint = fmaxf(st->air_s, st->sh) * (0.5f + 0.5f * sinf(t * 2.7f + i * 1.9f));
			us_point(c, x, y + br * 0.6f, ctx->crisp ? 0.001f : br, us_sat(0.4f + 0.35f * b->size + 0.5f * glint), US_MAT_WATER);
			i++;
		}

		/* the crow: perched on the boulder it looks about and shuffles its wings; the first hit
		 * after a lull (the drop landing) startles it into a wide loop over the meadow before it settles */
		{
			float z = bz, L = 0.07f * z;
			float px0 = bxx - bR * 0.1f, py0 = byy - bR * 0.85f + 0.003f;
			st->crow_cool -= dt;
			st->crow_ft = us_approach(st->crow_ft, 0.0f, 0.3f, rdt);
			if (st->crow_fly <= 0.0f) {
				/* the snare makes it lift its wings; the ripple rocks it */
				if (snare_hit)
					st->crow_ft = 1.0f;
				if (a->beat && st->crow_cool <= 0.0f && (lull > 2.5f || (a->onset > 0.95f && us_rand(r) < 0.02f))) {
					st->crow_fly = 1e-4f;
					st->crow_cool = 20.0f;
					st->crow_fdir = us_noise2(t * 0.13f, st->so + 9.0f) > 0.0f ? 1.0f : -1.0f;
				}
			}
			st->crow_flap = us_approach(st->crow_flap, fmaxf(st->crow_ft, 0.25f * st->ri), st->crow_ft > st->crow_flap ? 0.08f : 0.25f, rdt);
			if (st->crow_fly > 0.0f) {
				st->crow_fly += dt / 7.0f;
				st->crow_wing += dt * (10.0f + 5.0f * a->level) * (st->crow_fly < 0.85f ? 1.0f : 0.6f);
				if (st->crow_fly >= 1.0f) {
					st->crow_fly = 0.0f;
					st->crow_ft = 1.0f; /* folds its wings on landing */
				}
			}
			if (st->crow_fly > 0.0f) {
				float sf = st->crow_fly, e = us_smooth(0.0f, 0.12f, sf) * us_smooth(1.0f, 0.88f, sf);
				float ox = st->crow_fdir * 0.32f * sinf(US_TAU * sf) * (A / 1.78f);
				float oy = -0.3f * sinf(US_PI * sf) - 0.04f * sinf(US_TAU * sf);
				float bx = px0 + ox, by = py0 + oy - 0.01f * e;
				float vx = st->crow_fdir * cosf(US_TAU * sf);
				float dir = vx >= 0.0f ? 1.0f : -1.0f;
				float wv = sinf(st->crow_wing) * (sf > 0.9f ? 0.4f : 1.0f);
				float Lf = L * (1.0f - 0.25f * sinf(US_PI * sf)); /* a little farther off at the top of the loop */
				float ex = Lf * 0.28f, tx = Lf * 0.6f;
				uint8_t cm = US_MAT_ACCENT;
				if (ctx->crisp)
					dark_line(c, bx - dir * Lf * 0.3f, by, bx + dir * Lf * 0.3f, by - Lf * 0.04f, 10, US_MAT_BG);
				else {
					/* a solid black body (a lens from tail to beak) with a fine lit edge */
					float bp[12] = {bx - dir * Lf * 0.34f, by + Lf * 0.01f, bx - dir * Lf * 0.05f, by - Lf * 0.07f,
							bx + dir * Lf * 0.28f, by - Lf * 0.08f, bx + dir * Lf * 0.38f, by - Lf * 0.04f,
							bx + dir * Lf * 0.2f, by + Lf * 0.02f, bx - dir * Lf * 0.1f, by + Lf * 0.05f};
					fill_span(c, bp, 6, 0.0f, US_MAT_BG);
					hpoly(c, bp, 6, 0.45f, cm);
				}
				for (int sd = -1; sd <= 1; sd += 2) {
					float elx = bx + sd * ex, ely = by - Lf * (0.12f * wv + 0.04f);
					float tpx = bx + sd * tx, tpy = by - Lf * (0.42f * wv - 0.06f);
					if (ctx->crisp) {
						dark_line(c, bx, by, elx, ely, 10, US_MAT_BG);
						dark_line(c, elx, ely, tpx, tpy, 10, US_MAT_BG);
					} else {
						/* a broad wing: leading edge to the wrist and tip, a fingered trailing edge back */
						float wp[10] = {bx - dir * Lf * 0.06f, by - Lf * 0.04f, elx, ely - Lf * 0.03f, tpx, tpy,
								us_lerp(elx, tpx, 0.4f) - dir * Lf * 0.12f, us_lerp(ely, tpy, 0.4f) + Lf * 0.1f,
								bx - dir * Lf * 0.16f, by + Lf * 0.03f};
						fill_span(c, wp, 5, 0.0f, US_MAT_BG);
						hpoly(c, wp, 5, 0.4f, cm);
					}
				}
			} else {
				/* looks one way, then the other */
				float dir = us_noise2(t * 0.25f, st->so + 3.0f) > -0.1f ? 1.0f : -1.0f;
				float bob = 0.05f * st->crow_flap;
				static const float cb[] = {-0.62f, -0.16f, -0.3f, -0.3f, -0.05f, -0.44f, 0.16f, -0.56f, 0.42f, -0.49f,
							   0.19f,  -0.44f, 0.14f, -0.28f, -0.02f, -0.11f, -0.28f, -0.17f, -0.62f, -0.16f};
				float pts[20];
				for (int k = 0; k < 10; k++) {
					float hx = cb[2 * k], hy = cb[2 * k + 1];
					if (k >= 3 && k <= 5) { /* head bobs forward on a shuffle */
						hx += bob;
						hy += bob * 0.5f;
					}
					pts[2 * k] = px0 + dir * hx * L;
					pts[2 * k + 1] = py0 + hy * L;
				}
				uint8_t cm = US_MAT_ACCENT;
				float th = st->crow_flap * 1.5f; /* wing lifts off the back */
				float wx0 = -0.44f, wy0 = 0.2f;
				float wtx = (-0.04f + wx0 * cosf(th) - wy0 * sinf(th)), wty = (-0.4f + wx0 * sinf(th) + wy0 * cosf(th));
				if (ctx->crisp) {
					/* a black bird: darker than the field behind it */
					fill_dark(c, pts, 9, 10, US_MAT_BG);
					if (st->crow_flap > 0.25f) {
						float wp[8] = {px0 - dir * 0.04f * L, py0 - 0.42f * L, px0 + dir * wtx * L, py0 + wty * L,
							       px0 - dir * 0.3f * L, py0 - 0.2f * L, px0 - dir * 0.04f * L, py0 - 0.3f * L};
						fill_dark(c, wp, 4, 10, US_MAT_BG);
					}
				} else {
					fill_span(c, pts, 10, 0.0f, US_MAT_BG); /* a solid black bird with a lit edge */
					hpoly(c, pts, 10, 0.6f, cm);
					hl(c, px0 - dir * 0.04f * L, py0 - 0.4f * L, px0 + dir * wtx * L, py0 + wty * L, 0.5f, cm);
					hl(c, px0 + dir * wtx * L, py0 + wty * L, px0 - dir * 0.3f * L, py0 - 0.2f * L, 0.35f, cm);
					hl(c, px0, py0 - 0.11f * L, px0 - dir * 0.02f * L, py0, 0.5f, cm);
					hl(c, px0 + dir * 0.07f * L, py0 - 0.11f * L, px0 + dir * 0.07f * L, py0, 0.5f, cm);
					us_point(c, px0 + dir * (0.22f + bob) * L, py0 - (0.5f - bob * 0.5f) * L, L * 0.03f, 0.95f, US_MAT_LIGHT);
				}
			}
		}
	}

	/* ---- rain + snow ---- */
	for (int i = 0; i < st->nd;) {
		drop_t *d = &st->d[i];
		float x = d->u * A;
		float vx;
		if (d->snow) {
			float flutter = sinf(t * (1.2f + d->z) + d->ph) * (0.015f + 0.03f * d->z);
			vx = slant * 0.3f * (0.3f + 0.7f * d->z) + flutter + 0.03f * us_noise2(x * 2.0f, t * 0.3f + d->ph);
		} else {
			vx = slant * d->vy;
		}
		x += vx * dt;
		d->y += d->vy * dt;
		d->u = x / A;
		if (d->y >= d->land) {
			float nu = d->u;
			if (nu >= -0.02f && nu <= 1.02f) {
				int hit = -1;
				for (int k = 0; k < st->npud; k++) {
					float qx = (x - st->px[k]) / st->prx[k], qy = (d->land - st->py[k]) / st->pry[k];
					if (qx * qx + qy * qy < 1.0f) {
						hit = k;
						break;
					}
				}
				if (d->snow) {
					if (d->z > 0.55f) {
						int k = (int)(us_clampf(nu, 0, 1) * (NDRIFT - 1) + 0.5f);
						st->drift[k] = us_clampf(st->drift[k] + 0.0016f * d->z * (0.5f + st->snow_cov), 0, 0.1f);
					}
				} else if (hit >= 0 && st->freeze < 0.5f) {
					/* the ring may not run past the puddle's edge */
					float qx = (x - st->px[hit]) / st->prx[hit], qy = (d->land - st->py[hit]) / st->pry[hit];
					float room = (1.0f - sqrtf(qx * qx + qy * qy)) * st->prx[hit];
					float rmax = fminf((0.012f + 0.055f * d->z) * us_randr(r, 0.7f, 1.2f), room + 0.004f * d->z);
					add_ring(st, nu, d->land, d->z, rmax);
					} else if (st->freeze < 0.5f && d->z > 0.08f && fabsf(x - track_x(st, A, d->z)) < brook_hw(d->z) * 0.8f) {
						/* into the brook */
						add_ring(st, nu, d->land, d->z, fminf(0.004f + 0.014f * d->z, brook_hw(d->z) * 0.5f));
					} else if (d->z > 0.25f && us_rand(r) < 0.5f + 0.5f * d->z) {
					splash(st, nu, d->land, d->z, vx, d->z > 0.6f ? 3 : 2);
				}
			}
			*d = st->d[--st->nd];
			continue;
		}
		if (x < -0.7f || x > A + 0.7f) {
			*d = st->d[--st->nd];
			continue;
		}
		/* a pixel canvas: only one far drop in five, or the distance boils */
		if (d->y > -0.02f && !(ctx->crisp && d->z < 0.22f && d->ph < US_TAU * 0.8f)) {
			if (d->snow) {
					float sz = 0.001f + 0.004f * d->z * d->z;
					float v = 0.62f + 0.38f * d->z;
					if (ctx->crisp && snowy > 0.5f && d->y > HZ)
						v = 1.0f; /* the top step: still reads against the bright snowfield */
				d->wx = x;
				d->wy = d->y;
				d->wr = sz * 1.8f + 1.5f / c->s;
				if (!ctx->crisp && d->z > 0.7f) {
					/* a six-armed star, turning slowly */
					float rot = d->ph + t * 0.5f;
					for (int k = 0; k < 3; k++) {
						float aa = rot + k * US_PI / 3.0f;
						float cx = cosf(aa) * sz * 1.6f, cy = sinf(aa) * sz * 1.6f;
						hl(c, x - cx, d->y - cy, x + cx, d->y + cy, v, US_MAT_SNOW);
					}
				} else {
					us_point(c, x, d->y, sz, v, US_MAT_SNOW);
				}
			} else {
				/* streak = distance travelled in a short exposure, along the wind */
				/* the kick's gust drives the near rain hard: longer, brighter streaks for a moment */
				float ex = (0.014f + 0.022f * d->z) * (1.0f + 1.1f * st->kfast * d->z);
				float len_x = vx * ex, len_y = d->vy * ex;
				float v = us_sat((0.18f + 0.65f * d->z * d->z) * (0.8f + 0.3f * st->lvl_s) + 0.25f * st->kfast * d->z);
				if (d->z > 0.7f && !ctx->crisp)
					us_line(c, x - len_x, d->y - len_y, x, d->y, 0.0011f + 0.0009f * d->z, v, US_MAT_WATER);
				else
					hl(c, x - len_x, d->y - len_y, x, d->y, v, US_MAT_WATER);
			}
		}
		i++;
	}

	/* ---- splash droplets ---- */
	for (int i = 0; i < st->nsp;) {
		spl_t *s = &st->sp[i];
		s->vy += 1.8f * dt;
		s->u += s->vx * dt / A;
		s->y += s->vy * dt;
		s->life -= dt * 3.2f;
		if (s->life <= 0) {
			*s = st->sp[--st->nsp];
			continue;
		}
		float v = (0.4f + 0.5f * s->z) * s->life;
		if (ctx->crisp)
			us_point(c, s->u * A, s->y, 0.001f, v, US_MAT_WATER);
		else
			hl(c, s->u * A, s->y, s->u * A - s->vx * 0.02f, s->y - s->vy * 0.02f, v, US_MAT_WATER);
		i++;
	}

	/* ---- snare crowns: a fan of spray rising off the ground, beads at the tips ---- */
	for (int i = 0; i < st->ncw;) {
		crown_t *k = &st->cw[i];
		k->age += rdt;
		float f = k->age / k->life;
		if (f >= 1.0f || k->u * A < -0.05f || k->u * A > A + 0.05f) {
			*k = st->cw[--st->ncw];
			continue;
		}
		float x = k->u * A, y = ground_y(k->z), z = k->z;
		/* a sheet of spray splays up and out from where the burst struck; past half-life only the
		 * droplets it threw are left, arcing back down */
		float H = (0.005f + 0.032f * z) * k->size, R = (0.006f + 0.034f * z) * k->size;
		float arc = 4.0f * f * (1.0f - f) + 0.15f * (1.0f - f);
		float v = us_sat((1.0f - f) * (0.55f + 0.35f * z) * (ctx->crisp ? 1.3f : 1.0f)); /* pixel: brighter against the meadow tones */
		int sheet = f < 0.45f;
		uint8_t km = snowy > 0.5f ? US_MAT_SNOW : US_MAT_WATER; /* in snow: puffs of powder */
		for (int q = 0; q < 6; q++) {
			float aa = US_PI * (0.12f + 0.76f * q / 5.0f) + 0.15f * sinf(k->size * 40.0f + q * 2.3f);
			float tx = x - cosf(aa) * R * (0.25f + 0.75f * f), ty = y - H * sinf(aa) * arc;
			if (ctx->crisp) {
				if (sheet && z > 0.3f)
					us_line(c, x - cosf(aa) * R * 0.15f, y, tx, ty, 0.001f, v * 0.75f, km);
				us_put(c, (int)(tx * c->s), (int)(ty * c->s), v, km);
			} else {
				if (sheet)
					hl(c, x - cosf(aa) * R * 0.15f, y, tx, ty, v * (1.0f - f), km);
				if (z > 0.4f)
					us_point(c, tx, ty, 0.0007f + 0.001f * z, v, km);
			}
		}
		i++;
	}

	/* ---- hat glints: drizzle droplets catching the light, short dashes along the fall ---- */
	{
		float gx = slant, gy = 1.0f, gn = 1.0f / sqrtf(gx * gx + gy * gy);
		gx *= gn;
		gy *= gn;
		for (int i = 0; i < st->ngl;) {
			glint_t *g = &st->gl[i];
			g->life -= rdt / 0.4f;
			if (g->life <= 0.0f) {
				*g = st->gl[--st->ngl];
				continue;
			}
			/* each glints in and out over ~0.4 s, falling with the drizzle */
			g->y += rdt * (0.1f + 0.5f * g->z);
			float x = g->u * A, y = g->y, v = sinf(US_PI * g->life) * (0.6f + 0.4f * g->z);
			if (ctx->crisp) {
				us_put(c, (int)(x * c->s), (int)(y * c->s), v, US_MAT_WATER);
				if (g->z > 0.6f)
					us_put(c, (int)(x * c->s), (int)(y * c->s) + 1, v * 0.8f, US_MAT_WATER);
			} else {
				float L = 0.003f + 0.011f * g->z;
				hl(c, x - gx * L, y - gy * L, x, y, v, US_MAT_WATER);
				if (g->z > 0.7f)
					us_point(c, x, y, 0.0009f + 0.0008f * g->z, v, US_MAT_WATER);
			}
			i++;
		}
	}

	/* ---- ferns at the front corners, under the foxgloves ---- */
	if (snowy < 0.6f) {
		int nfern = 2 + (int)(3 * dens);
		for (int k = 0; k < nfern; k++) {
			uint32_t h = hsh(k * 40503u + 17u);
			int left = k & 1;
			float u = left ? 0.02f + 0.16f * hf(h) : 0.82f + 0.16f * hf(h);
			float x = u * A, y = 0.95f + 0.06f * hf(h + 1);
			fern(st, c, x, y, (0.1f + 0.06f * hf(h + 2)) * (1.0f - 0.5f * snowy), h, ctx->crisp ? 0.22f : 0.0f,
			     ctx->crisp ? 0.45f : 0.24f, US_MAT_LEAF);
		}
	}

	/* ---- foxgloves at the front corners ---- */
	if (hat_hit)
		st->fox_gb = (int)(us_rand(&st->lrng) * 9.0f);
	st->fox_glint = us_approach(st->fox_glint, st->sh, 0.12f, rdt);
	draw_foxgloves(st, ctx, c, A, snowy, gust, dt);

	/* ---- the snow drift along the foreground: settles, smooths, melts out of winter ---- */
	{
		float melt = 0.0012f * (1.0f - winter) * (1.0f + 2.0f * st->rain_amt * liquid);
		float any = 0;
		for (int i = 0; i < NDRIFT; i++) {
			st->drift[i] = us_clampf(st->drift[i] - melt * dt, 0, 0.1f);
			if (i > 0 && i < NDRIFT - 1)
				st->drift[i] = us_lerp(st->drift[i], 0.5f * (st->drift[i - 1] + st->drift[i + 1]), dt * 0.8f);
			any += st->drift[i];
		}
		if (any > 0.002f) {
			float top[2 * NDRIFT];
			for (int i = 0; i < NDRIFT; i++) {
				float u = (float)i / (NDRIFT - 1);
				top[2 * i] = u * A;
				top[2 * i + 1] = 1.0f - st->drift[i];
			}
			if (ctx->crisp) {
				for (int i = 0; i < NDRIFT - 1; i++) {
					us_tri(c, top[2 * i], top[2 * i + 1], top[2 * i + 2], top[2 * i + 3], top[2 * i], 1.01f, 0.62f, US_MAT_SNOW);
					us_tri(c, top[2 * i + 2], top[2 * i + 3], top[2 * i + 2], 1.01f, top[2 * i], 1.01f, 0.62f, US_MAT_SNOW);
				}
			} else {
				for (int i = 0; i < NDRIFT - 1; i++) {
					float dp = st->drift[i];
					if (dp < 0.0008f)
						continue;
					hl(c, top[2 * i], top[2 * i + 1], top[2 * i + 2], top[2 * i + 3], us_sat(0.4f + 20.0f * dp), US_MAT_SNOW);
					/* wind-carved strata in the drift */
					hl(c, top[2 * i], 1.0f - dp * 0.55f, top[2 * i + 2], 1.0f - st->drift[i + 1] * 0.55f, 0.22f, US_MAT_SNOW);
				}
			}
		}
	}

	/* ---- a band of tussocky grass along the bottom edge, bowing under the rain on the gust ---- */
	if (snowy < 0.6f)
		sward_front(st, c, A, 1.0f - 0.004f, (0.045f + 0.02f * dens) * (1.0f - 0.6f * snowy), (int)(90 + 60 * dens),
			    0.0f, ctx->crisp ? 0.4f : 0.2f, !ctx->crisp, 0x5eedu);

	/* ---- foreground grass at the bottom edge, swaying with the wind, buried by the drift ---- */
	{
		int nb = (int)(MAX_BLADES * (0.3f + 0.7f * dens));
		uint8_t bm = winter > 0.6f ? US_MAT_STEM : US_MAT_LEAF;
		for (int i = 0; i < nb; i++) {
			float u = st->bx[i], x = u * A;
			float base = 1.005f;
			float h = (0.03f + 0.09f * st->bh[i]) * (1.0f - 0.4f * winter) - drift_at(st, u) * 1.1f;
			if (h < 0.006f)
				continue;
			float sw = (0.12f + 1.1f * st->wind_s * (0.5f + gust)) * (0.6f + 0.4f * us_noise2(x * 3.0f - st->gust_t, st->bp[i])) +
				   5.0f * gust_at(st, x);
			/* the ripple shivers through the blades */
			sw += 0.5f * st->shiv * sinf(t * 8.0f + st->bp[i] * 7.0f);
			float pts[10];
			for (int k = 0; k < 5; k++) {
				float f = k / 4.0f;
				pts[2 * k] = x + sw * h * f * f * 0.8f;
				pts[2 * k + 1] = base - h * f * (1.0f - 0.2f * sw * f);
			}
			float v = 0.3f + 0.25f * st->bh[i];
			if (ctx->crisp)
				us_polyline(c, pts, 5, 0.001f, v * 0.8f, bm);
			else
				hpoly(c, pts, 5, v, bm);
		}
	}
}

const us_scene_vt us_scene_rain = {"rain", "Rain", 0.06f, create, destroy, frame};
