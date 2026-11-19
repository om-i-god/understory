/* Understory scene: Storm Front — a storm rolls in over open country; the drums are its weather.
 *
 * The focal point is a cumulonimbus in the middle distance: a tower of cauliflower billows on a flat dark
 * base, an overshooting dome, an anvil sheared flat at its top streaming downwind with mammatus under it,
 * and a flanking line of younger towers stepping down on the upwind side. Around it, at parallax depths:
 * ragged scud overhead at the top corners, a middle bank of flat-based cumulus masses, a pale far bank on
 * the horizon. Billows vary in size and stretch (wider than tall), and slots are skipped, so no deck
 * reads as a row of circles.
 *   All looks share one sky raster: the front billow per cell, the light reaching it through the clouds
 *   above (a slanted shadow sweep: lit crowns, dark bases), a bright gap of sky under the storm on the
 *   horizon, rain shafts hanging from the bases (a precipitation core under the thunderhead), and the far
 *   fields as a patchwork in perspective with a wet sheen near the horizon.
 *   Ink:   that raster is a soft wash under the line work: each mass's silhouette, its inner folds only
 *          along their crowns, flat bases as one line, each edge as bright as the light that reaches it.
 *   Crisp: the raster painted with ordered dither: slate bodies, lilac/cream only where light catches.
 * Below: far fields running to a dense belt of hedgerow and woodland on the horizon (copses, standing oaks,
 * a flock of starlings roosting in the canopy); a near ridge thick with tussocky grass, bramble and gorse
 * thickets and a lone oak in the foreground, with a fringe of rough growth along the bottom edge.
 * Life on the ridge: red deer sheltering by the oak (grazing heads down, looking up now and then), ox-eye
 * daisies and poppies in the long grass (seed heads in autumn, bare stalks in winter), and now and then a band
 * of rooks beating low across the sky in front of the storm (fewer at night, bigger bands in autumn).
 *
 * Reactivity (each drum feeds a flowing answer through the core flow signals; hits only spawn things):
 *   gust (kick + low end) = the decks heave and swell, the rain thickens and slants, and a gust front rolls
 *           downwind (right to left) through the tree belt, the thickets, the grass, the flowers and the oak;
 *           the rooks are pushed back and tossed.
 *   ripple (snare + mids) = the grass and thickets flutter, a soft light swells inside the deck; a snare hit
 *           may set off sheet lightning in the clouds, and in a built-up storm a forked bolt to the ground.
 *   shimmer (hats + air) = the rain glints; hat hits only spawn splashes on the fields and rings on the puddle.
 *   life:  a snare makes a grazing deer throw its head up; a ground strike brings every head up and sends the
 *          nearer deer trotting a few strides away (they drift back in a lull); a sharp onset flushes the
 *          starlings out of the tree belt and they wheel home in a lull.
 *   loudness (eased) builds the storm: decks close and lower, masses thicken, more rain, more inner light;
 *           quiet passages break the decks up, the rain thins and stars show through the gaps.
 *   sub = a slow roll along the near deck's base; other transients (bells, plucks) = distant heat lightning
 *   inside the thunderhead; swell + charge tower the thunderhead and spread its anvil; width = where bolts
 *   strike. Lightning is the one full-frame flash.
 * World: reads storm_charge, moisture, wind, daylight, season; writes storm_charge (up with swell, down
 *        with every strike) and moisture (rain).
 */
#include "../core/us_scene.h"
#include "../core/us_math.h"
#include <stdlib.h>
#include <string.h>

#define GW 112      /* column bins for the deck underside (rain + strike origins) */
#define MAX_SEG 900
#define MAX_DROP 1400
#define MAX_TREES 7
#define MAX_TSEG 120
#define MAX_STROKES 4
#define MAX_PUFF 900
#define NBIN 48
#define BINCAP 128
#define MAX_SPLASH 64
#define MASK_MAX (640 * 400) /* sky raster cells (crisp canvases up to this size get one cell per pixel) */
#define GROW 1024   /* max sky-raster width */
#define NOPUFF 0xFFFF
#define GPAINT 4096 /* widest Ink canvas the sky wash covers */
#define TOWER_B 0.6f /* the thunderhead's flat base */
#define NBIRD 11   /* starlings roosting in the far tree belt */
#define HZ 0.835f  /* mean horizon height */
#define NDEER 3
#define NROOK 7
#define NFLW 30

enum { LY_TOWER = 0, LY_FAR, LY_MID, LY_NEAR };

typedef struct {
	float x0, y0, x1, y1, v, w;
} seg_t;

typedef struct {
	float x, y, vx, vy, len, v; /* x as fraction of aspect */
} drop_t;

typedef struct {
	float x, h;
	int nseg;
	float sx0[MAX_TSEG], sy0[MAX_TSEG], sx1[MAX_TSEG], sy1[MAX_TSEG], sw[MAX_TSEG];
} tree_t;

typedef struct {
	int state;   /* 0 perched, 1 flying off, 2 away, 3 gliding home */
	float p;     /* 0 in the canopy .. 1 gone (negative = about to go) */
	float rest, phase;
	float u;     /* perch along the tree belt (x fraction) */
	float dx, dy; /* where it flies to (relative) */
} bird_t;

typedef struct {
	float x, y, r; /* centre + radius, normalized units */
	float v;       /* base brightness */
	float m;       /* mass weight 0..1 (how heavy the cloud is here) */
	float h;       /* height above its deck's base row (0 = underside row) */
	float ax;      /* horizontal stretch (>= 1: flatter billows) */
	float top, cut; /* the billow only exists between these y (flat cloud bases, the anvil's sheared top) */
	uint8_t layer;
	uint8_t occ;   /* 1: a core, painted but never outlined */
	uint32_t key;  /* stable per billow (its slot's hash), so its outline keeps its shape as the list changes */
} puff_t;

typedef struct {
	float x, y, t;
} splash_t;

/* red deer sheltering by the oak on the ridge */
typedef struct {
	float hc;          /* home position along the hill (0..1, rises toward 1) */
	float off, vx;     /* walked offset from home (normalized x) + speed */
	float dir;         /* facing: +1 right, -1 left */
	float head, head_t, look_t; /* 0 grazing .. 1 head up; target; time left looking */
	float leg_ph;      /* walk cycle */
	float ear;         /* ear flick 0..1 (eased) */
	float S;           /* size */
	float rest;        /* time before walking home */
} deer_t;

/* rooks blown across the low sky in front of the storm */
typedef struct {
	int on;
	float x, y, vx, vy, ph, toss, rot, sz;
} rook_t;

typedef struct {
	us_rng rng;
	float col[GW];   /* cloud weight at the deck's underside per column (rain source) */
	float colb[GW];  /* y of the underside per column (0 = clear sky) */
	float rw[GW], rb[GW]; /* rain-shaft weight + base per column (smoothed) */

	/* the billows, back to front, binned by x for occlusion tests */
	puff_t puff[MAX_PUFF];
	int npuff;
	uint16_t bin[NBIN][BINCAP];
	int nbin[NBIN];
	float bin_k; /* bins per normalized x */
	float anv_x1, anv_y, anv_th; /* the anvil's downwind end (for its streamers) */
	float ax_next; /* stretch given to the billows being generated */
	uint32_t key_next; /* key given to the next billow */

	/* lightning */
	seg_t seg[MAX_SEG];
	int nseg;
	float bolt_t;    /* time since the strike */
	float stroke_t[MAX_STROKES];
	int nstrokes;
	float bolt_x, bolt_y; /* where the channel touches (for cloud lighting) */
	float bolt_amp;  /* 1 = cloud-to-ground, ~0.6 crawler */
	float cool;
	float flash;     /* current flash brightness 0..1+ */

	/* snare: sheet lightning inside the deck */
	float sf, sf_t, sf_amp, sf_x, sf_y;

	/* heat lightning (distant, in the thunderhead) */
	float heat_next, heat_t, heat_x, heat_y, heat_v, heat_amp, small_cool;
	float heat_g;    /* how much of it reaches the land (distant: a little) */

	drop_t drop[MAX_DROP];
	int ndrop;
	splash_t splash[MAX_SPLASH];
	int nsplash;
	/* the sky raster: front billow per cell, light reaching it, its value + material */
	uint16_t gid[MASK_MAX];
	float gT[MASK_MAX];
	float gv[MASK_MAX];
	uint8_t gm[MASK_MAX];
	float srow[2][GROW];
	float ghz[GROW];
	uint16_t pxa[GPAINT], pxb[GPAINT];
	float ptx[GPAINT];
	int gw, gh;
	float gs;

	tree_t tree[MAX_TREES];
	int ntrees;
	tree_t oak;   /* the big tree on the near ridge */
	float ridge_side; /* +1: the ridge rises on the right */
	float hit_x;  /* where the last ground strike landed */

	float drift, evo;
	float A; /* aspect cached for the recursive bolt builder */
	float ch_vis;  /* smoothed charge used for drawing */
	float rain;    /* smoothed rain intensity */
	float build;   /* slowly eased loudness: how built-up the storm is */
	float lum;     /* faster eased loudness: light inside the storm, rain */
	float lumf;    /* quicker still: how much light the clouds hold right now */
	float deck_y;  /* the near deck's base */
	int inited;

	/* the distant thunderhead on the horizon */
	float tower_u, tower_h, tower_rise;
	int anv_n;                           /* its billows come first in the list */

	/* audio envelopes, each with its own meaning */
	float rumble;  /* sub: a slow roll along the deck base */
	float heave;   /* gust: the decks drop + swell, the rain gusts (smooth, from the gust spring) */
	float glint;   /* hats: rain sparkle */
	float gust;    /* gust spring (kick + low end): the front rolling through the growth */
	float rip;     /* ripple spring (snare + mids): flutter */
	float fd;      /* the music clock (flow drift), wrapped */
	float sf_cool; /* sheet lightning rests between flashes */
	float lvl_avg; /* slow average loudness: bolts come at the peaks above it */
	float gslow;   /* the gust, lagged: the rise above it is a fresh surge of wind */
	float glow_a, glow_v, glow_x, glow_y; /* mids: light wandering inside the deck */
	float swellv;

	/* starlings in the far tree belt */
	bird_t bird[NBIRD];

	/* life on the ridge: deer under the oak, wildflowers in the grass; rooks on the wind */
	us_rng lrng; /* their own random stream, so they never shift the weather's */
	deer_t deer[NDEER];
	rook_t rook[NROOK];
	float rook_next;
	float fl_a[NFLW], fl_v[NFLW]; /* each flower's stem angle + its spring velocity (whips on the kick) */
	int struck;   /* a ground strike landed this frame */

	/* the puddle's rain rings */
	float rip_x[6], rip_y[6], rip_t[6];
	int nrip;
} st_t;

static float horizon_y(float u)
{
	/* u = x fraction 0..1 */
	return 0.835f + 0.018f * us_noise2(u * 2.3f, 7.7f) + 0.007f * us_noise2(u * 9.0f, 3.1f);
}

/* ---- trees on the horizon (tiny static silhouettes, they give scale) ---- */
static void tree_branch_d(tree_t *t, us_rng *r, float x, float y, float ang, float len, float w, int depth, int maxd)
{
	if (t->nseg >= MAX_TSEG || depth > maxd || len < 0.003f)
		return;
	float ex = x + cosf(ang) * len, ey = y + sinf(ang) * len;
	int i = t->nseg++;
	t->sx0[i] = x;
	t->sy0[i] = y;
	t->sx1[i] = ex;
	t->sy1[i] = ey;
	t->sw[i] = w;
	int kids = depth == 0 ? 3 : 2;
	for (int k = 0; k < kids; k++) {
		float a = ang + us_randr(r, -0.75f, 0.75f) + (k - (kids - 1) * 0.5f) * 0.45f;
		tree_branch_d(t, r, ex, ey, a, len * us_randr(r, 0.55f, 0.78f), w * 0.65f, depth + 1, maxd);
	}
}

static void tree_branch(tree_t *t, us_rng *r, float x, float y, float ang, float len, float w, int depth)
{
	tree_branch_d(t, r, x, y, ang, len, w, depth, 4);
}

/* the near ridge: a low rise toward one side of the frame */
static float ridge_y(float u, float side)
{
	float hill = us_smooth(0.3f, 0.92f, side > 0 ? u : 1.0f - u);
	return 0.975f - 0.15f * hill + 0.012f * us_noise2(u * 4.0f, 2.7f) + 0.004f * us_noise2(u * 17.0f, 1.3f);
}

/* fast thin antialiased line for ink (two-pixel Wu spans); us_line for crisp / wide lines */
static void wline(us_canvas *c, float ax, float ay, float bx, float by, float width, float v, uint8_t mat)
{
	float wp = width * c->s;
	if (c->crisp || wp > 1.6f) {
		us_line(c, ax, ay, bx, by, width, v, mat);
		return;
	}
	v *= us_clampf(wp, 0.35f, 1.0f);
	float x0 = ax * c->s - 0.5f, y0 = ay * c->s - 0.5f, x1 = bx * c->s - 0.5f, y1 = by * c->s - 0.5f;
	int steep = fabsf(y1 - y0) > fabsf(x1 - x0);
	if (steep) {
		float t = x0; x0 = y0; y0 = t;
		t = x1; x1 = y1; y1 = t;
	}
	if (x0 > x1) {
		float t = x0; x0 = x1; x1 = t;
		t = y0; y0 = y1; y1 = t;
	}
	float g = fabsf(x1 - x0) > 1e-6f ? (y1 - y0) / (x1 - x0) : 0.0f;
	int i0 = (int)floorf(x0 + 0.5f), i1 = (int)floorf(x1 + 0.5f);
	int lim = steep ? c->h : c->w;
	if (i0 < 0) i0 = 0;
	if (i1 > lim - 1) i1 = lim - 1;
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

static void *create(uint32_t seed)
{
	st_t *s = calloc(1, sizeof(*s));
	us_rng_seed(&s->rng, seed ^ 0x73746f72u);
	s->ntrees = 2 + (int)(us_rand(&s->rng) * 4);
	for (int i = 0; i < s->ntrees; i++) {
		tree_t *t = &s->tree[i];
		t->x = us_randr(&s->rng, 0.05f, 0.95f);
		t->h = us_randr(&s->rng, 0.025f, 0.05f);
		tree_branch(t, &s->rng, 0, 0, -US_PI * 0.5f + us_randn(&s->rng) * 0.05f, t->h * 0.45f, 1.0f, 0);
	}
	s->ridge_side = us_rand(&s->rng) < 0.5f ? -1.0f : 1.0f;
	tree_branch_d(&s->oak, &s->rng, 0, 0, -US_PI * 0.5f + us_randn(&s->rng) * 0.06f, 0.085f, 1.0f, 0, 5);
	s->heat_amp = 0.7f;
	s->heat_next = us_randr(&s->rng, 2.0f, 6.0f);
	s->evo = us_rand(&s->rng) * 100.0f;
	s->drift = us_rand(&s->rng) * 50.0f;
	/* the far tree belt: starlings roost in it */
	{
		float sd = s->ridge_side;
		s->tower_u = sd > 0 ? us_randr(&s->rng, 0.28f, 0.48f) : us_randr(&s->rng, 0.52f, 0.72f);
		for (int k = 0; k < NBIRD; k++) {
			bird_t *b = &s->bird[k];
			b->u = us_randr(&s->rng, 0.08f, 0.92f);
			b->phase = us_rand(&s->rng) * US_TAU;
			b->dx = us_randr(&s->rng, -0.5f, 0.3f);
			b->dy = us_randr(&s->rng, -0.42f, -0.22f);
		}
	}
	us_rng_seed(&s->lrng, seed ^ 0x686f7273u);
	for (int k = 0; k < NDEER; k++) {
		deer_t *h = &s->deer[k];
		h->hc = 0.57f + 0.075f * k + us_randr(&s->lrng, -0.015f, 0.015f);
		h->dir = (k & 1) ? 1.0f : -1.0f;
		h->S = (k == 1 ? 0.058f : 0.074f) * us_randr(&s->lrng, 0.95f, 1.05f);
		h->head = h->head_t = (k == 0 || us_rand(&s->lrng) < 0.5f) ? 1.0f : 0.0f;
		h->look_t = us_randr(&s->lrng, 1.0f, 8.0f);
		h->leg_ph = us_rand(&s->lrng) * US_TAU;
	}
	s->rook_next = us_randr(&s->lrng, 3.0f, 9.0f);
	s->tower_h = 0.3f;
	s->sf_t = 9.0f;
	s->heat_t = 9.0f;
	return s;
}

static void destroy(void *p) { free(p); }

/* ---- lightning ------------------------------------------------------- */
static void add_seg(st_t *s, float x0, float y0, float x1, float y1, float v, float w)
{
	if (s->nseg >= MAX_SEG)
		return;
	seg_t *g = &s->seg[s->nseg++];
	g->x0 = x0;
	g->y0 = y0;
	g->x1 = x1;
	g->y1 = y1;
	g->v = v;
	g->w = w;
}

static void bolt(st_t *s, float x0, float y0, float x1, float y1, float disp, int depth, float v, float w, float fork_p)
{
	if (depth <= 0) {
		add_seg(s, x0, y0, x1, y1, v, w);
		return;
	}
	float dx = x1 - x0, dy = y1 - y0;
	float len = sqrtf(dx * dx + dy * dy) + 1e-6f;
	float nx = -dy / len, ny = dx / len;
	float o = us_randn(&s->rng) * disp;
	float mx = (x0 + x1) * 0.5f + nx * o, my = (y0 + y1) * 0.5f + ny * o;
	bolt(s, x0, y0, mx, my, disp * 0.5f, depth - 1, v, w, fork_p);
	bolt(s, mx, my, x1, y1, disp * 0.5f, depth - 1, v, w, fork_p);
	/* forks peel off the midpoints, angled away from the main channel and drooping */
	if (depth >= 2 && us_rand(&s->rng) < fork_p) {
		float ang = atan2f(dy, dx) + (us_rand(&s->rng) < 0.5f ? -1.0f : 1.0f) * us_randr(&s->rng, 0.35f, 0.9f);
		float fl = len * us_randr(&s->rng, 0.45f, 0.9f);
		float fx = mx + cosf(ang) * fl, fy = my + sinf(ang) * fl;
		float lim = horizon_y(us_sat(fx / s->A)) - 0.004f;
		if (fy > lim)
			fy = lim;
		if (fy < my - 0.05f)
			fy = my - 0.05f;
		bolt(s, mx, my, fx, fy, fl * 0.22f, depth - 1, v * 0.55f, w * 0.6f, fork_p * 0.75f);
	}
}

static void strike(st_t *s, float A, int ground, float dens, float energy, float width)
{
	us_rng *r = &s->rng;
	s->nseg = 0;
	s->A = A;
	/* stereo width picks where: a narrow mix strikes near the middle, a wide one out on the flanks.
	 * Start under the heaviest column found from a few tries around that spot. */
	float ut = 0.5f + (us_rand(r) < 0.5f ? -1.0f : 1.0f) * us_sat(width) * 0.4f;
	int best = -1;
	for (int k = 0; k < 7; k++) {
		int i = (int)(us_sat(ut + us_randn(r) * 0.1f) * (GW - 1));
		if (best < 0 || s->col[i] > s->col[best])
			best = i;
	}
	float u = (best + 0.5f) / GW;
	float x0 = u * A, y0 = s->colb[best] - us_randr(r, 0.02f, 0.08f);
	float fork = 0.25f + 0.35f * dens + 0.15f * energy;
	if (ground) {
		float x1 = x0 + us_randn(r) * 0.12f;
		float u1 = us_sat(x1 / A);
		float y1 = horizon_y(u1);
		/* trees attract the strike */
		for (int i = 0; i < s->ntrees; i++)
			if (fabsf(s->tree[i].x * A - x1) < 0.06f) {
				x1 = s->tree[i].x * A;
				y1 = horizon_y(s->tree[i].x) - s->tree[i].h;
			}
		bolt(s, x0, y0, x1, y1, 0.16f * (y1 - y0 + 0.1f), 7, 1.0f, 1.0f, fork);
		s->hit_x = x1;
		s->bolt_x = x0;
		s->bolt_y = y0;
		s->bolt_amp = 1.0f;
	} else {
		/* cloud-to-cloud crawler: long, mostly horizontal, inside the deck */
		float dir = us_rand(r) < 0.5f ? -1.0f : 1.0f;
		float x1 = x0 + dir * us_randr(r, 0.3f, 0.7f);
		float y1 = y0 - us_randr(r, -0.05f, 0.1f);
		bolt(s, x0, y0, x1, y1, 0.07f, 6, 0.75f, 0.7f, fork * 1.3f);
		s->bolt_x = (x0 + x1) * 0.5f;
		s->bolt_y = y0;
		s->bolt_amp = 0.65f;
		s->hit_x = s->bolt_x;
	}
	s->bolt_t = 0;
	s->nstrokes = 1 + (int)(us_rand(r) * (ground ? 2.0f : 1.0f)); /* a return stroke or two, not a strobe */
	if (s->nstrokes > MAX_STROKES)
		s->nstrokes = MAX_STROKES;
	s->stroke_t[0] = 0;
	for (int k = 1; k < s->nstrokes; k++)
		s->stroke_t[k] = s->stroke_t[k - 1] + us_randr(r, 0.05f, 0.14f);
}

/* ---- light inside the sky: the bolt's flash, the snare's sheet flash, heat lightning, the mids' glow ---- */
static float lit(const st_t *s, float x, float y)
{
	float L = 0;
	if (s->flash > 0.001f) {
		float dx = x - s->bolt_x;
		float under = 0.45f + 0.55f * us_smooth(s->deck_y - 0.3f, s->deck_y + 0.05f, y);
		L += s->flash * s->bolt_amp * (0.12f + 1.0f * expf(-dx * dx / 0.08f)) * under; /* lit around the channel */
	}
	if (s->sf > 0.003f) { /* sheet lightning: a wide, flat glow inside the deck */
		float dx = x - s->sf_x, dy = y - s->sf_y;
		float d2 = dx * dx * 5.0f + dy * dy * 20.0f;
		if (d2 < 7.0f)
			L += s->sf * expf(-d2);
	}
	if (s->heat_v > 0.001f) {
		float dx = x - s->heat_x, dy = (y - s->heat_y) * 1.6f;
		float d2 = dx * dx + dy * dy;
		if (d2 < 0.2f)
			L += s->heat_v * expf(-d2 / 0.025f);
	}
	if (s->glow_a > 0.004f) { /* the melody: a soft light wandering inside the deck */
		float dx = x - s->glow_x, dy = (y - s->glow_y) * 1.5f, d2 = dx * dx + dy * dy;
		if (d2 < 0.12f) {
			float g = 1.0f - d2 / 0.12f;
			L += s->glow_a * g * g * g;
		}
	}
	return L;
}

/* ---- billows ---------------------------------------------------------- */
static uint32_t hash3(int a, int b, int c)
{
	uint32_t h = (uint32_t)a * 0x9E3779B1u ^ (uint32_t)(b + 17) * 0x85EBCA77u ^ (uint32_t)(c + 101) * 0xC2B2AE3Du;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}

static float hf(uint32_t h, int k) { return ((h >> (k * 10)) & 1023) / 1023.0f; }

static void add_puff(st_t *s, float x, float y, float r, float v, float m, float hgt, int layer, int occ, float top, float cut)
{
	if (s->npuff >= MAX_PUFF || !(r > 0.004f))
		return;
	if (r > 0.2f)
		r = 0.2f;
	puff_t *p = &s->puff[s->npuff++];
	p->x = x;
	p->y = y;
	p->r = r;
	p->ax = s->ax_next > 0.0f ? s->ax_next : 1.0f;
	p->v = v;
	p->m = m;
	p->h = hgt;
	p->top = top;
	p->cut = cut;
	p->layer = (uint8_t)layer;
	p->occ = (uint8_t)occ;
	p->key = s->key_next;
}

typedef struct {
	float yb;      /* base (underside) of the deck */
	float r0, sp;  /* billow radius, spacing */
	float rowstep; /* rows climb by this much */
	float speed;   /* parallax drift factor */
	float v0;      /* brightness */
	float fq;      /* mass-field frequency (masses are ~1/fq wide) */
	float heave;   /* how far a gust drops it */
	int nrows;
	int flat;      /* 1: flat bases (clouds seen side-on); 0: a hanging, lumpy underside (overhead scud) */
	float avoid;   /* thin the deck out around the thunderhead */
	float ax;      /* billow stretch: wider than tall */
} deck_t;

/* one deck: rows of billows (the top rows only where the mass is thick, so thin masses dome over),
 * grouped into masses by a drifting noise field; coverage thins it into separate clouds. Billow sizes vary
 * a lot (small tight heads beside big rolling ones) and slots are skipped, so no row reads as a pattern. */
static void gen_deck(st_t *s, float A, int L, const deck_t *d, float cov)
{
	float off = s->drift * d->speed;
	int n0 = (int)floorf((off - 0.25f) / d->sp) - 1, n1 = (int)ceilf((off + A + 0.25f) / d->sp) + 1;
	float thr = 0.62f - 0.95f * cov;
	float tcx = s->tower_u * A;
	s->ax_next = d->ax;
	for (int row = d->nrows - 1; row >= 0; row--)
		for (int n = n0; n <= n1; n++) {
			uint32_t h = hash3(n, row, L);
			if (row > 0 && hf(h, 2) < 0.22f)
				continue;
			float xw = (n + 0.5f * (row & 1) + 0.9f * (hf(h, 0) - 0.5f)) * d->sp;
			float x = xw - off;
			float mf = 0.5f + 0.5f * us_fbm2(xw * d->fq + L * 13.1f, s->evo * 0.3f + L * 3.3f, 2);
			if (d->avoid > 0.0f)
				mf -= d->avoid * (1.0f - us_smooth(0.12f, 0.55f, fabsf(x - tcx)));
			float tr = thr + 0.07f * row;
			float m = us_smooth(tr, tr + 0.28f, mf);
			if (m < 0.06f)
				continue;
			float boil = 1.0f + 0.12f * us_noise2(n * 0.71f + row * 3.1f, s->evo * 1.5f + L);
			float sc = 0.7f + 0.55f * (0.5f + 0.5f * us_noise2(xw * d->fq * 0.55f + 4.0f * L, 9.3f + s->evo * 0.1f));
			float hz = hf(h, 1);
			/* thin billows grow from nothing as the mass gathers (and shrink away as it thins), never pop */
			float r = d->r0 * sc * (0.45f + 1.0f * hz * hz) * (0.4f + 0.6f * m) * boil * us_smooth(0.06f, 0.32f, m);
			if (row > 0 && hf(h, 0) > 0.82f)
				r *= 1.45f; /* now and then a big rolling head */
			if (L == LY_NEAR || L == LY_MID)
				r *= 1.0f + 0.16f * s->heave * m; /* the gust: masses swell as they drop */
			if (x < -r * d->ax || x > A + r * d->ax)
				continue;
			float drop = d->heave * s->heave * (0.4f + 0.6f * m); /* heavier masses heave further */
			float y, cut = 9.0f;
			if (d->flat) {
				/* side-on cumulus: heads pile up from a flat, slightly ragged base */
				y = d->yb - 0.5f * r - row * d->rowstep * sc + d->rowstep * 0.8f * (hf(h, 2) - 0.5f) + drop;
				/* each mass has its own base height; thin edges ride higher */
				cut = d->yb + drop + d->rowstep * (1.0f * us_noise2(xw * d->fq * 1.3f, L * 1.7f + 5.0f) - 0.25f * (1.0f - m)) +
				      0.003f * us_noise2(xw * 9.0f, L * 1.7f);
			} else {
				y = d->yb - 0.8f * r - row * d->rowstep * sc + d->rowstep * 0.9f * (hf(h, 2) - 0.5f) + drop;
				if (row == 0) {
					/* heavy masses hang lower; the base rolls */
					y += (0.05f * m + 0.03f * us_noise2(xw * d->fq * 1.7f, 2.1f + L)) * d->rowstep / 0.06f;
					y += s->rumble * 0.014f * (0.5f + 0.5f * sinf(xw * 4.0f + 1.3f)); /* sub: sags where the bass sits */
				}
			}
			s->key_next = h;
			add_puff(s, x, y, r, d->v0 * (0.75f + 0.25f * m), m, (float)row, L, 0, -9.0f, cut);
		}
}

/* the thunderhead: the scene's focal point. A cumulonimbus rising from a flat, dark base: tiers of billows
 * (broad foot, a waist, a swelling cauliflower crown), an overshooting dome, and an anvil sheared flat at its
 * top, streaming downwind (left) with mammatus pouches hanging under it. Outline-less cores fill each tier. */
static void gen_tower(st_t *s, float A)
{
	static const float prof[9] = {1.0f, 0.93f, 0.88f, 0.87f, 0.9f, 0.95f, 1.0f, 0.97f, 0.72f};
	float H = s->tower_h, cx = s->tower_u * A;
	float hv = s->heave;
	float yB = TOWER_B + 0.006f * hv, yT = yB - H;
	float W = 0.12f + 0.025f * s->ch_vis + 0.025f * s->swellv + 0.02f * s->build;
	float anv = 0.3f + 0.7f * us_smooth(0.1f, 0.75f, s->ch_vis + 0.6f * s->swellv + 0.4f * s->build);
	float boil = s->evo * 4.0f + s->tower_rise * 8.0f; /* the thunderhead boils, even in a lull */
	float sc = 1.0f + 0.05f * hv;
	/* the anvil, behind the crown */
	s->ax_next = 1.8f;
	{
		float x0 = cx + W * (0.7f + 0.5f * anv), x1 = cx - W * (1.3f + 2.4f * anv);
		float th = 0.045f + 0.04f * anv, yA = yT - 0.006f;
		int n = (int)((x0 - x1) / 0.016f) + 1;
		if (n > 90)
			n = 90;
		s->anv_x1 = x1;
		s->anv_y = yA + 0.02f;
		s->anv_th = th * 0.45f;
		for (int k = 0; k < n; k++) {
			float f = (float)k / (n > 1 ? n - 1 : 1), x = us_lerp(x0, x1, f);
			uint32_t h = hash3(k, 9, 78);
			float dc = fabsf(x - cx) / W;
			/* downwind the shelf frays out: billows thin, scatter and fade into streamers */
			float fade = 1.0f - us_smooth(0.5f, 1.0f, f);
			if (f > 0.55f && hf(h, 2) > 0.35f + 0.65f * fade)
				continue;
			float tk = th * (0.4f + 0.6f * expf(-dc / 1.6f)) * (0.6f + 0.4f * fade);
			float top = yA - 0.012f * expf(-dc / 1.2f) + 0.005f * us_noise2(x * 9.0f, boil * 0.2f) + 0.016f * f * f +
				    (1.0f - fade) * 0.012f * (hf(h, 1) - 0.5f);
			float cut = top + tk + 0.007f * us_noise2(x * 13.0f, 3.0f + boil * 0.3f);
			float r = tk * (0.75f + 0.5f * hf(h, 1)) + 0.006f;
			s->ax_next = 1.8f + 1.4f * (1.0f - fade);
			s->key_next = h;
			add_puff(s, x, top + r * 0.85f, r, 0.58f, fade, 9.0f, LY_TOWER, 0, top, cut);
			/* mammatus: pouches hanging from the anvil's underside, near the crown */
			if (hf(h, 0) < 0.55f && dc > 0.6f && dc < 2.6f) {
				float rm = 0.007f + 0.01f * hf(h, 2);
				s->ax_next = 1.2f;
				s->key_next = h ^ 0x9e3779b9u;
				add_puff(s, x + 0.006f, cut + rm * 0.15f, rm, 0.42f, 1.0f, 9.0f, LY_TOWER, 0, cut - 0.003f, 9.0f);
			}
		}
	}
	s->anv_n = s->npuff;
	s->ax_next = 1.05f;
	/* the overshooting top: a dome punching up through the anvil above the updraft */
	s->key_next = 0x5eed1u;
	add_puff(s, cx + 0.2f * W, yT + 0.012f, (0.03f + 0.025f * anv) * sc, 0.62f, 0.8f, 8.0f, LY_TOWER, 0, -9.0f, 9.0f);
	/* the flanking line: younger cumulus towers stepping down on the upwind side, behind the main tower */
	s->ax_next = 1.0f;
	for (int j = 3; j >= 1; j--) {
		uint32_t hj = hash3(j, 5, 79);
		float fx = cx + W * (0.75f + 0.62f * j) + 0.02f * (hf(hj, 0) - 0.5f);
		float fh = H * (0.62f - 0.14f * j) * (0.85f + 0.3f * hf(hj, 1)) * (1.0f + 0.06f * us_noise2(j * 2.3f, boil * 0.1f));
		float fw = W * (0.5f - 0.08f * j);
		int nt = 4;
		for (int k = nt - 1; k >= 0; k--) {
			float q = (float)k / (nt - 1);
			float rk = (0.026f + 0.016f * q) * (1.15f - 0.1f * j) * sc;
			float y = yB - rk * 0.45f - q * (fh - rk * 1.2f);
			float hw = fw * (1.0f - 0.25f * q * q);
			int n = 2 + (k < 2);
			for (int i = 0; i < n; i++) {
				uint32_t h = hash3(i + 10 * j, k, 80);
				float f = n > 1 ? (float)i / (n - 1) : 0.5f;
				float rr = rk * (0.7f + 0.55f * hf(h, 1)) * (1.0f + 0.15f * us_noise2(i + j * 3.0f + k, boil));
				float x = fx - hw + f * 2.0f * hw + 0.3f * rk * (hf(h, 0) - 0.5f);
				s->key_next = h;
				add_puff(s, x, y + 0.4f * rk * (hf(h, 2) - 0.5f), rr, 0.6f, 0.7f, (float)k, LY_TOWER, 0, -9.0f,
					 yB + 0.003f * us_noise2(x * 25.0f, 2.0f));
			}
		}
	}
	s->ax_next = 1.05f;
	/* tiers, top first (lower tiers sit in front) */
	enum { NT = 9 };
	float cy_[NT], hw_[NT], r_[NT];
	for (int k = NT - 1; k >= 0; k--) {
		float q = (float)k / (NT - 1);
		float hw = W * prof[k] * (1.0f + 0.08f * us_noise2(k * 1.3f, boil * 0.15f));
		float rk = (0.04f + 0.028f * q) * sc;
		float y = yB - rk * 0.45f - q * (H - rk * 1.4f);
		cy_[k] = y;
		hw_[k] = hw;
		r_[k] = rk;
		int n = (int)(2.0f * hw / (0.95f * rk)) + 1;
		if (n < 2)
			n = 2;
		if (n > 12)
			n = 12;
		for (int j = 0; j < n; j++) {
			uint32_t h = hash3(j, k, 77);
			float f = (float)j / (n - 1);
			float rr = rk * (0.6f + 0.7f * hf(h, 1)) * (1.0f + 0.15f * us_noise2(j * 0.9f + k * 3.1f, boil));
			float x = cx - hw + rr * 0.6f + f * (2.0f * hw - 1.2f * rr) + 0.4f * rk * (hf(h, 0) - 0.5f);
			float cut = yB + 0.004f * us_noise2(x * 25.0f, 1.0f);
			s->key_next = h;
			add_puff(s, x, y + 0.45f * rk * (hf(h, 2) - 0.5f), rr, 0.62f, 0.8f, (float)k, LY_TOWER, 0, -9.0f, cut);
		}
	}
	/* cores (no outline): fill each tier so the inside reads as one mass */
	for (int k = 0; k < NT; k++) {
		float rc = r_[k] * 0.75f, span = hw_[k] - r_[k];
		int n = span > 0.0f ? (int)(2.0f * span / rc) + 1 : 1;
		if (n > 10)
			n = 10;
		for (int j = 0; j < n; j++) {
			float x = n > 1 ? cx - span + 2.0f * span * j / (n - 1) : cx;
			s->key_next = hash3(j, k, 81);
			add_puff(s, x, cy_[k] + 0.3f * rc, rc, 0.6f, 0.8f, (float)k, LY_TOWER, 1, -9.0f, yB);
		}
	}
}

static void bin_puffs(st_t *s, float A)
{
	s->bin_k = NBIN / A;
	memset(s->nbin, 0, sizeof(s->nbin));
	for (int i = 0; i < s->npuff; i++) {
		const puff_t *p = &s->puff[i];
		int b0 = (int)floorf((p->x - p->r * p->ax) * s->bin_k), b1 = (int)floorf((p->x + p->r * p->ax) * s->bin_k);
		if (b0 < 0)
			b0 = 0;
		if (b1 > NBIN - 1)
			b1 = NBIN - 1;
		for (int b = b0; b <= b1; b++)
			if (s->nbin[b] < BINCAP)
				s->bin[b][s->nbin[b]++] = (uint16_t)i;
	}
}

/* is (x,y) inside another billow? front=1: one drawn after (in front of) `from` (-1: any billow);
 * front=0: any other billow of the same layer (to tell a mass's silhouette from its inner folds).
 * mg shrinks the billows' flat cuts, so billows sharing a base don't hide each other's base line. */
static int cover(const st_t *s, int from, float x, float y, float mg, int front)
{
	int b = (int)floorf(x * s->bin_k);
	if (b < 0 || b >= NBIN)
		return 0;
	int lay = from >= 0 ? s->puff[from].layer : -1;
	const uint16_t *bl = s->bin[b];
	for (int k = s->nbin[b] - 1; k >= 0; k--) { /* indices ascend: walk back from the front */
		int i = bl[k];
		if (front && i <= from)
			break;
		if (i == from)
			continue;
		const puff_t *p = &s->puff[i];
		if (!front && p->layer != lay)
			continue;
		if (y < p->top + mg || y > p->cut - mg)
			continue;
		float dx = (x - p->x) / p->ax, dy = y - p->y;
		if (dx * dx + dy * dy < p->r * p->r * 0.96f)
			return 1;
	}
	return 0;
}

static float gT_at(const st_t *s, float x, float y)
{
	int gx = (int)(x * s->gs), gy = (int)(y * s->gs);
	if (gx < 0) gx = 0;
	if (gy < 0) gy = 0;
	if (gx > s->gw - 1) gx = s->gw - 1;
	if (gy > s->gh - 1) gy = s->gh - 1;
	return s->gT[(size_t)gy * s->gw + gx];
}

static const uint8_t bayer4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

/* the far fields: a patchwork of fields in perspective (crops in rows, plough, pasture), a wet sheen
 * near the horizon where they mirror the bright gap under the storm */
static float ground_val(float xn, float d, float A, uint8_t *mat, int crisp)
{
	float Z = 1.0f / (d + 0.006f);
	float X = (xn - 0.5f * A) * Z;
	uint32_t h = hash3((int)floorf(X * 0.32f + 1000.0f), (int)floorf(Z * 0.09f), 5);
	float tone = 0.72f + 0.28f * hf(h, 0);
	int crop = hf(h, 1) < 0.5f;
	float rows = crop && !crisp ? 0.5f + 0.5f * sinf(X * 7.0f + hf(h, 2) * 6.0f) : 0.5f;
	float amp = 0.5f * us_smooth(40.0f, 10.0f, Z);
	*mat = crop && !crisp ? US_MAT_LEAF : US_MAT_EARTH;
	return tone * (0.75f + 0.5f * amp * (rows - 0.5f)) + 1.3f * expf(-d / 0.008f);
}

/* The sky as one raster (canvas resolution when crisp, ~216 rows in Ink): the front billow of each cell,
 * the light reaching it through the clouds above (a slanted shadow sweep: lit crowns, dark bases), the gap
 * of bright sky under the storm on the horizon, rain shafts hanging from the bases, and the far fields.
 * Crisp canvases get it painted with ordered dither; Ink gets it as a soft wash under its line work. */
static void sky_raster(st_t *s, const us_ctx *ctx, us_canvas *c, float A, float slope)
{
	int crisp = c->crisp;
	int gw, gh;
	float gs;
	if (crisp && (size_t)c->w * c->h <= MASK_MAX && c->w <= GROW) {
		gw = c->w;
		gh = c->h;
		gs = c->s;
	} else {
		gs = 216.0f;
		for (;;) {
			gw = (int)ceilf(A * gs);
			gh = (int)ceilf(gs);
			if (gw <= GROW && (size_t)gw * gh <= MASK_MAX)
				break;
			gs *= 0.9f;
		}
	}
	s->gw = gw;
	s->gh = gh;
	s->gs = gs;
	float cell = 1.0f / gs;
	for (int gx = 0; gx < gw; gx++)
		s->ghz[gx] = horizon_y(us_sat((gx + 0.5f) * cell / A));
	/* front billow per cell (front to back, first hit wins) */
	memset(s->gid, 0xFF, (size_t)gw * gh * sizeof(uint16_t));
	for (int i = s->npuff - 1; i >= 0; i--) {
		const puff_t *p = &s->puff[i];
		float ylo = fmaxf(p->y - p->r, p->top), yhi = fminf(p->y + p->r, p->cut);
		int x0 = (int)floorf((p->x - p->r * p->ax) * gs), x1 = (int)ceilf((p->x + p->r * p->ax) * gs);
		int y0 = (int)floorf(ylo * gs), y1 = (int)ceilf(yhi * gs);
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 > gw) x1 = gw;
		if (y1 > gh) y1 = gh;
		float r2 = p->r * p->r * gs * gs, cx = p->x * gs, cy = p->y * gs;
		int clip = p->layer == LY_FAR;
		for (int gy = y0; gy < y1; gy++) {
			float yc = gy + 0.5f, yn = yc * cell;
			if (yn < p->top || yn > p->cut)
				continue;
			float dy = yc - cy, q = r2 - dy * dy;
			if (q <= 0.0f)
				continue;
			float hwx = sqrtf(q) * p->ax;
			int a = (int)ceilf(cx - hwx - 0.5f), b = (int)floorf(cx + hwx - 0.5f);
			if (a < x0) a = x0;
			if (b > x1 - 1) b = x1 - 1;
			uint16_t *row = &s->gid[(size_t)gy * gw];
			for (int gx = a; gx <= b; gx++) {
				if (row[gx] != NOPUFF)
					continue;
				if (clip && yn > s->ghz[gx] - 0.002f)
					continue;
				row[gx] = (uint16_t)i;
			}
		}
	}
	/* light + values, row by row from the top; light comes from the upper right */
	float kemp = expf(-cell / 0.012f);
	float *prev = s->srow[0], *cur = s->srow[1];
	for (int gx = 0; gx < gw; gx++)
		prev[gx] = 0.0f;
	float sl = 0.4f + 0.85f * s->lumf;
	float hv = s->heave;
	int any_light = s->flash > 0.001f || s->sf > 0.003f || s->heat_v > 0.001f || s->glow_a > 0.004f;
	float skyflash = 0.12f * s->flash * s->bolt_amp + 0.08f * s->sf + 0.06f * s->heat_g;
	float tt = (float)ctx->t;
	float ck = 0.36f; /* Ink: a soft wash, the lines carry the light */
	for (int gy = 0; gy < gh; gy++) {
		float yn = (gy + 0.5f) * cell;
		for (int gx = 0; gx < gw; gx++) {
			size_t k = (size_t)gy * gw + gx;
			int id = s->gid[k];
			float xn = (gx + 0.5f) * cell;
			float up = 0.35f * prev[gx] + 0.65f * prev[gx + 1 < gw ? gx + 1 : gx];
			const puff_t *p = id != NOPUFF ? &s->puff[id] : NULL;
			float S = p ? up + cell * (p->layer == LY_FAR ? 0.4f : p->h > 8.5f ? 0.2f : 1.0f) : up * kemp;
			cur[gx] = S;
			float T = expf(-S / 0.12f);
			s->gT[k] = T;
			float v;
			uint8_t m;
			int dith = 0;
			float hz = s->ghz[gx];
			int front_cloud = p && p->layer != LY_FAR;
			if (p) {
				float dy = (yn - p->y) / p->r, dx = (xn - p->x) / (p->r * p->ax);
				float crown = p->occ ? 0.45f : us_sat(0.55f - 0.75f * dy + 0.25f * dx);
				if (p->layer == LY_NEAR)
					crown = 0.3f + 0.4f * crown;
				float basek = p->cut < 5.0f ? us_smooth(p->cut - (p->layer == LY_TOWER ? 0.14f : 0.05f), p->cut, yn) : 0.0f;
				float lt = (0.22f + 0.78f * T) * (0.74f + 0.36f * crown) * (1.0f - 0.5f * basek) * (p->layer == LY_NEAR ? 0.75f : 1.0f);
				dith = 1;
				m = US_MAT_ACCENT;
				if (crisp) {
					/* pixel: slate bodies, lilac/cream only where the light catches (dithered edge) */
					float dth = (bayer4[(gy & 3) * 4 + (gx & 3)] + 0.5f) / 16.0f;
					v = p->v * sl * (0.18f + 0.95f * lt * lt + 0.1f * lt) * (p->layer == LY_NEAR ? 1.5f : 1.0f);
					if (lt + 0.25f * dth < (p->h > 8.5f ? 0.74f : 0.84f) || p->layer == LY_NEAR)
						m = US_MAT_BG;
				} else
					v = p->v * sl * lt * ck;
				if (p->h > 8.5f && p->m < 0.999f) {
					v *= 0.25f + 0.75f * p->m;
					if (crisp && p->m < 0.6f)
						m = US_MAT_BG;
				}
				if (any_light) {
					float L = lit(s, xn, yn);
					L = L / (1.0f + 1.2f * L) * (0.35f + 0.25f * T + 0.4f * crown); /* lit from within, the billows still show */
					if (L > 0.04f) {
						v += (crisp ? 0.85f : 0.7f) * L;
						if (L > 0.15f)
							m = L > 0.4f ? US_MAT_LIGHT : US_MAT_ACCENT;
					}
				}
			} else if (yn < hz) {
				/* sky: dark overhead, opening to a bright gap under the storm on the horizon */
				float glow = expf(-(hz - yn) / 0.03f);
				v = (crisp ? 0.1f : 0.025f + 0.06f * yn) + (crisp ? 0.3f : 0.17f) * glow * (0.5f + 0.9f * s->lumf) + skyflash * (0.5f + 0.5f * glow);
				m = US_MAT_BG;
				dith = glow > 0.05f;
				if (glow > 0.3f)
					m = !crisp || v > 0.3f ? US_MAT_ACCENT : US_MAT_BG;
			} else {
				float d = yn - hz;
				float L = s->flash * s->bolt_amp, dxh = xn - s->hit_x;
				v = ground_val(xn, d, A, &m, crisp) * (crisp ? 0.22f : 0.1f) * (0.7f + 0.3f * T) +
				    L * 0.36f * (0.3f + 0.7f * expf(-dxh * dxh / 0.2f)) + 0.06f * s->heat_g;
				if (crisp && d < 0.006f && v > 0.3f)
					m = US_MAT_ACCENT;
			}
			/* rain shafts hanging from the bases, in front of the far sky, far clouds and fields */
			if (!front_cloud && s->rain > 0.02f) {
				float xs = xn - slope * (yn - TOWER_B);
				float fi = xs / A * GW - 0.5f;
				int i = (int)floorf(fi);
				float ti = fi - i;
				int i1 = i + 1;
				if (i < 0) i = 0;
				if (i1 > GW - 1) i1 = GW - 1;
				float cb = us_lerp(s->rb[i], s->rb[i1], ti);
				if (fi > -1.0f && fi < GW && cb > 0.0f && yn > cb) {
					float reach = 0.08f + 0.5f * s->rain;
					float fall = 1.0f - us_smooth(cb + reach * 0.35f, cb + reach, yn);
					float cw = us_lerp(s->rw[i], s->rw[i1], ti);
					float w = cw * fall * us_smooth(0.0f, 0.02f, yn - cb) * us_sat(s->rain * 1.4f);
					if (w > 0.01f) {
						float st = us_smooth(-0.35f, 0.55f, us_noise2(xs * 60.0f, yn * 2.2f - tt * 5.0f));
						float rv = w * st;
						if (crisp) {
							if (rv * (1.1f + 0.5f * hv) > (bayer4[(gy & 3) * 4 + (gx & 3)] + 0.5f) / 16.0f + 0.15f) {
								v = fmaxf(v * 0.7f, 0.3f + 0.12f * hv + 0.3f * skyflash);
								m = US_MAT_WATER;
								dith = 1;
							}
						} else {
							float r2v = rv * (0.2f + 0.12f * hv) + skyflash * 0.3f * w;
							v = v * (1.0f - 0.35f * w) + r2v + 0.03f * w;
							if (st > 0.8f && r2v > 0.75f * v)
								m = US_MAT_WATER;
						}
					}
				}
			}
			if (crisp && dith)
				v += (bayer4[(gy & 3) * 4 + (gx & 3)] * (1.0f / 16.0f) - 0.47f) * 0.1f;
			s->gv[k] = v;
			s->gm[k] = m;
		}
		float *tmp = prev;
		prev = cur;
		cur = tmp;
	}
	/* paint */
	if (crisp) {
		int same = gw == c->w && gh == c->h;
		for (int py = 0; py < c->h; py++) {
			int gy = same ? py : (int)((py + 0.5f) / c->s * gs);
			if (gy > gh - 1) gy = gh - 1;
			for (int px = 0; px < c->w; px++) {
				int gx = same ? px : (int)((px + 0.5f) / c->s * gs);
				if (gx > gw - 1) gx = gw - 1;
				size_t k = (size_t)gy * gw + gx, o = (size_t)py * c->w + px;
				c->ink[o] = (uint8_t)(us_sat(s->gv[k]) * 255.0f);
				c->mat[o] = s->gm[k];
			}
		}
	} else {
		float f = gs / c->s;
		int cw = c->w < GPAINT ? c->w : GPAINT;
		for (int px = 0; px < cw; px++) {
			float fx = (px + 0.5f) * f - 0.5f;
			int x0 = (int)floorf(fx);
			float tx = fx - x0;
			s->pxa[px] = (uint16_t)(x0 < 0 ? 0 : (x0 > gw - 1 ? gw - 1 : x0));
			s->pxb[px] = (uint16_t)(x0 + 1 > gw - 1 ? gw - 1 : (x0 + 1 < 0 ? 0 : x0 + 1));
			s->ptx[px] = tx < 0.0f ? 0.0f : tx;
		}
		for (int py = 0; py < c->h; py++) {
			float fy = (py + 0.5f) * f - 0.5f;
			int y0 = (int)floorf(fy);
			float ty = fy - y0;
			int ya = y0 < 0 ? 0 : (y0 > gh - 1 ? gh - 1 : y0), yb = y0 + 1 > gh - 1 ? gh - 1 : (y0 + 1 < 0 ? 0 : y0 + 1);
			const float *ra = &s->gv[(size_t)ya * gw], *rb = &s->gv[(size_t)yb * gw];
			const uint8_t *ma = &s->gm[(size_t)(ty < 0.5f ? ya : yb) * gw];
			uint8_t *ink = &c->ink[(size_t)py * c->w], *mt = &c->mat[(size_t)py * c->w];
			for (int px = 0; px < cw; px++) {
				int xa = s->pxa[px], xb = s->pxb[px];
				float tx = s->ptx[px];
				float va = ra[xa] + (rb[xa] - ra[xa]) * ty, vb = ra[xb] + (rb[xb] - ra[xb]) * ty;
				float v = va + (vb - va) * tx;
				int iv = (int)(v * 255.0f + 0.5f);
				if (iv > 255)
					iv = 255;
				if (iv > ink[px]) {
					ink[px] = (uint8_t)iv;
					mt[px] = ma[tx < 0.5f ? xa : xb];
				}
			}
		}
	}
}

/* Ink: the visible part of each billow's outline: a mass's silhouette all round, its inner folds only
 * along their crowns (so they read as cauliflower heads, not stacked circles), flat bases as one line.
 * Each edge is as bright as the light reaching it: lit crowns bright, bases dim. Big sunlit crowns get a
 * second, inner contour stroke (hatching that rounds the form). */
static void draw_puffs_ink(st_t *s, us_canvas *c, float A)
{
	float sl = 0.55f + 0.6f * s->lumf;
	float in = 1.5f / s->gs;
	for (int i = 0; i < s->npuff; i++) {
		const puff_t *p = &s->puff[i];
		if (p->occ)
			continue;
		float lw, lf;
		switch (p->layer) {
		case LY_NEAR: lw = 0.0014f; lf = 0.85f; break;
		case LY_MID: lw = 0.0013f; lf = 0.9f; break;
		case LY_FAR: lw = 0.001f; lf = 0.75f; break;
		default: lw = 0.0015f; lf = 1.0f; break;
		}
		int clip_hz = p->layer == LY_FAR;
		float a0 = (float)(p->key % 7u) * 0.9f, lp = (float)((p->key >> 8) % 11u) * 0.57f;
		for (int pass = 0; pass < 2; pass++) {
			float rs = pass ? 0.8f : 1.0f;
			if (pass && (p->r < 0.022f || p->h > 8.5f || p->layer == LY_NEAR))
				break;
			int N = (int)(p->r * p->ax * rs * c->s * 0.45f);
			if (N < 12)
				N = 12;
			if (N > 64)
				N = 64;
			float px = 0, py = 0;
			int pv = 0;
			for (int q = 0; q <= N; q++) {
				float ang = a0 + q * US_TAU / N;
				float ca = cosf(ang), sa = sinf(ang);
				float rl = p->r * rs * (1.0f + 0.04f * sinf(3.0f * ang + lp) + 0.025f * sinf(5.0f * ang - 2.0f * lp));
				float x = p->x + ca * rl * p->ax, y = p->y + sa * rl;
				int flat = 0;
				if (y > p->cut) {
					y = p->cut;
					flat = 1;
				} else if (y < p->top) {
					y = p->top;
					flat = 1;
				}
				int vis = y > -0.02f && x > -0.02f && x < A + 0.02f && !cover(s, i, x, y, flat ? 0.002f : 0.0f, 1);
				if (vis && clip_hz && y > horizon_y(us_sat(x / A)) - 0.002f)
					vis = 0;
				int sil = 1;
				if (vis && !pass) {
					sil = !cover(s, i, x, y, flat ? 0.002f : 0.0f, 0);
					if (!sil && (sa > -0.05f || p->h > 8.5f)) /* inner folds: only the crowns (none in the anvil) */
						vis = 0;
				}
				if (vis && pass && sa > -0.4f)
					vis = 0;
				if (vis && pv) {
					float mx = (x + px) * 0.5f, my = (y + py) * 0.5f;
					float T = gT_at(s, mx - ca * in, my - sa * in);
					float L = lit(s, mx, my);
					float fray = p->h > 8.5f ? us_smooth(0.15f, 0.7f, p->m) : 1.0f;
					float v = fray * 1.5f * p->v * sl * lf * (0.12f + 0.88f * T) * (sil ? 1.0f : 0.62f) * (pass ? 0.45f : 1.0f) + 0.9f * L;
					if (v > 0.06f)
						wline(c, px, py, x, y, lw, us_sat(v), L > 0.35f ? US_MAT_LIGHT : US_MAT_ACCENT);
				}
				px = x;
				py = y;
				pv = vis;
			}
		}
	}
}

/* ---- the gust front + the far tree belt ---- */
/* the gust spring rolling downwind (right to left) as a travelling wave on the music clock, so the growth
 * bows in a front that sweeps across the land rather than all at once */
static float gust_front(const st_t *s, float x)
{
	return s->gust * (0.55f + 0.45f * sinf(x * 5.0f + s->fd * 4.0f));
}

/* the height of the tree belt's canopy above the horizon at u: hedgerow, swelling into copses */
static float belt_h(float u)
{
	float n = 0.5f + 0.5f * us_noise2(u * 6.0f, 2.2f), m = 0.5f + 0.5f * us_noise2(u * 21.0f, 5.1f);
	return 0.005f + 0.02f * n * n * n + 0.006f * m;
}

/* a starling's perch on the belt's crown */
static void perch_pt(const bird_t *b, float A, float *x, float *y)
{
	*x = b->u * A;
	*y = horizon_y(b->u) - belt_h(b->u) * 0.9f;
}

/* crisp only: a 1px line written over whatever is there (the far line must cut across the dark thunderhead) */
static void stamp_line(us_canvas *c, float ax, float ay, float bx, float by, float v, uint8_t mat)
{
	float x0 = ax * c->s, y0 = ay * c->s, x1 = bx * c->s, y1 = by * c->s;
	int n = (int)(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)) + 1.0f);
	uint8_t iv = (uint8_t)(us_sat(v) * 255.0f);
	for (int k = 0; k <= n; k++) {
		float f = (float)k / n;
		int px = (int)(x0 + (x1 - x0) * f), py = (int)(y0 + (y1 - y0) * f);
		if ((unsigned)px >= (unsigned)c->w || (unsigned)py >= (unsigned)c->h)
			continue;
		size_t i = (size_t)py * c->w + px;
		c->ink[i] = iv;
		c->mat[i] = mat;
	}
}

/* overwrite (not MAX) a thick segment / disc: near silhouettes hide what is behind them */
static void stamp_thick(us_canvas *c, float ax, float ay, float bx, float by, float width, float v, uint8_t mat)
{
	float r = width * 0.5f * c->s + 0.5f;
	float x0 = ax * c->s, y0 = ay * c->s, x1 = bx * c->s, y1 = by * c->s;
	int i0 = (int)floorf(fminf(x0, x1) - r), i1 = (int)ceilf(fmaxf(x0, x1) + r);
	int j0 = (int)floorf(fminf(y0, y1) - r), j1 = (int)ceilf(fmaxf(y0, y1) + r);
	if (i0 < 0) i0 = 0;
	if (j0 < 0) j0 = 0;
	if (i1 > c->w - 1) i1 = c->w - 1;
	if (j1 > c->h - 1) j1 = c->h - 1;
	float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy + 1e-6f;
	uint8_t iv = (uint8_t)(us_sat(v) * 255.0f);
	for (int j = j0; j <= j1; j++)
		for (int i = i0; i <= i1; i++) {
			float px = i + 0.5f - x0, py = j + 0.5f - y0;
			float t = us_sat((px * dx + py * dy) / l2);
			float ex = px - t * dx, ey = py - t * dy;
			if (ex * ex + ey * ey <= r * r) {
				size_t k = (size_t)j * c->w + i;
				c->ink[k] = iv;
				c->mat[k] = mat;
			}
		}
}


/* an overwriting disc, one span per row, cut off below ycut (darker than what is behind it: the MAX blend can
 * only brighten, so dense growth is written over the sky to hide it) */
static void fill_disc(us_canvas *c, float x, float y, float r, float v, uint8_t mat, float ycut)
{
	int iv = (int)(us_sat(v) * 255.0f + 0.5f);
	float yb = fminf(y + r, ycut);
	int j0 = (int)floorf((y - r) * c->s), j1 = (int)ceilf(yb * c->s);
	if (j0 < 0) j0 = 0;
	if (j1 > c->h - 1) j1 = c->h - 1;
	float rr = r * c->s, cx = x * c->s, cy = y * c->s;
	if (!(rr > 0) || rr > 4096)
		return;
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

/* solid polygon (scanline, even-odd) that overwrites what is under it */
static void fill_poly(us_canvas *c, const float *xy, int n, float v, uint8_t mat)
{
	if (n < 3 || n > 48)
		return;
	float y0 = 1e9f, y1 = -1e9f;
	for (int i = 0; i < n; i++) {
		y0 = fminf(y0, xy[2 * i + 1]);
		y1 = fmaxf(y1, xy[2 * i + 1]);
	}
	int j0 = (int)floorf(y0 * c->s), j1 = (int)ceilf(y1 * c->s);
	if (j0 < 0) j0 = 0;
	if (j1 > c->h - 1) j1 = c->h - 1;
	int iv = (int)(us_sat(v) * 255.0f + 0.5f);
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
		for (int q = 0; q + 1 < k; q += 2) {
			int i0 = (int)ceilf(xs[q] - 0.5f), i1 = (int)floorf(xs[q + 1] - 0.5f);
			if (i0 < 0) i0 = 0;
			if (i1 > c->w - 1) i1 = c->w - 1;
			if (i0 > i1)
				continue;
			memset(c->ink + (size_t)j * c->w + i0, iv, (size_t)(i1 - i0 + 1));
			memset(c->mat + (size_t)j * c->w + i0, mat, (size_t)(i1 - i0 + 1));
		}
	}
}

/* a leafy mass: lobes filled dark (hiding what is behind), then each lobe's upper rim as a fine lit line of
 * leaf scallops that flicker with the shimmer. Lobes lean with the gust front (lean, in units of R per unit
 * of height) and flutter with the ripple. */
typedef struct {
	float fill, rim, lw;
	uint8_t mf, mr;
	float flick, t, ycut;
} mass_t;

static void leaf_mass(us_canvas *c, const mass_t *M, float gx, float gy, float R, float H, int nb, uint32_t h,
		      float lean)
{
	float cx[8], cy[8], cr[8];
	if (nb > 8)
		nb = 8;
	for (int b = 0; b < nb; b++) {
		float f = nb > 1 ? (float)b / (nb - 1) - 0.5f : 0.0f;
		float hb = 1.0f - 2.4f * f * f; /* taller in the middle */
		float hr = hf(hash3((int)h, b, 7), 0), hy = hf(hash3((int)h, b, 7), 1);
		cr[b] = R * (0.55f + 0.4f * hr) * (0.75f + 0.35f * hb);
		float up = H * (0.25f + 0.75f * hb * (0.55f + 0.45f * hy));
		cx[b] = gx + f * R * 2.4f + lean * up;
		cy[b] = gy - up + cr[b] * 0.6f;
	}
	for (int b = 0; b < nb; b++)
		fill_disc(c, cx[b], cy[b], cr[b], M->fill, M->mf, M->ycut);
	enum { NS = 13 };
	for (int b = 0; b < nb; b++) {
		float pl[2 * NS];
		for (int k = 0; k < NS; k++) {
			float an = US_PI * (1.08f + 0.84f * k / (NS - 1));
			float rk = cr[b] * (1.0f + ((k & 1) ? 0.13f + M->flick * sinf(M->t * 9.0f + k + b * 2.0f + gx * 30.0f) : -0.03f));
			pl[2 * k] = cx[b] + cosf(an) * rk;
			pl[2 * k + 1] = cy[b] + sinf(an) * rk;
		}
		if (c->crisp)
			us_polyline(c, pl, NS, M->lw, M->rim, M->mr);
		else
			for (int k = 0; k + 1 < NS; k++)
				wline(c, pl[2 * k], pl[2 * k + 1], pl[2 * k + 2], pl[2 * k + 3], M->lw, M->rim, M->mr);
	}
}

/* the far belt of hedgerow and woodland along the horizon, and the standing oaks in it: dark canopies with a
 * lit crown, bowing in the gust front as it rolls across */
static void draw_belt(st_t *s, const us_ctx *ctx, us_canvas *c, float A, float L, float dens, float leafk)
{
	int crisp = c->crisp;
	float lift = 0.75f + 0.5f * s->lumf;
	mass_t M;
	M.fill = crisp ? 0.2f : 0.025f;
	M.rim = us_sat((crisp ? 0.42f : 0.46f) * lift + 0.6f * L + 0.12f * s->heat_g);
	M.lw = crisp ? 0.003f : 0.001f;
	M.mf = crisp ? US_MAT_STEM : US_MAT_LEAF;
	M.mr = leafk > 0.3f ? US_MAT_LEAF : US_MAT_STEM;
	M.flick = 0.1f * us_sat(ctx->a->shimmer - 0.06f) + 0.02f;
	M.t = (float)s->fd;
	float wob = 0.15f * s->rip;
	/* the standing trees first (the belt grows up around their trunks) */
	for (int i = 0; i < s->ntrees; i++) {
		tree_t *t = &s->tree[i];
		float tx = t->x * A, ty = horizon_y(t->x) + 0.003f;
		float lean = 0.5f * gust_front(s, tx) + 0.1f * wob * sinf(s->fd * 6.0f + i);
		for (int k = 0; k < t->nseg; k++) {
			float h0 = -t->sy0[k], h1 = -t->sy1[k];
			us_line(c, tx + t->sx0[k] - lean * h0, ty + t->sy0[k], tx + t->sx1[k] - lean * h1, ty + t->sy1[k],
				0.0022f * t->sw[k] + 0.0008f, us_sat(0.3f + 0.5f * L), US_MAT_STEM);
		}
		if (leafk > 0.05f) {
			M.ycut = ty;
			float R = t->h * (0.32f + 0.12f * leafk);
			leaf_mass(c, &M, tx - lean * t->h * 0.8f, ty - t->h * 0.45f, R, t->h * 0.75f, 5, (uint32_t)(i * 31 + 5),
				  -lean * 0.6f);
		}
	}
	/* the belt: clumps of lobes, hedgerow low between copses */
	int n = (int)(26 + 26 * dens);
	for (int i = 0; i < n; i++) {
		uint32_t h = hash3(i, 17, 61);
		float u = (i + 0.15f + 0.7f * hf(h, 0)) / n;
		float H = belt_h(u) * (0.55f + 0.25f * leafk + 0.3f * dens);
		float gx = u * A, gy = horizon_y(u) + 0.002f;
		float lean = -(0.9f * gust_front(s, gx) + wob * sinf(s->fd * 7.0f + gx * 11.0f));
		M.ycut = gy + 0.001f;
		leaf_mass(c, &M, gx, gy, A / n * 0.42f + H * 0.25f, H, 3 + (int)(3 * hf(h, 1)), h, lean);
	}
	/* a nearer hedgerow across the fields, broken by gateless gaps, with a hedgerow tree here and there */
	{
		int nh = (int)(10 + 12 * dens);
		for (int i = 0; i < nh; i++) {
			uint32_t h = hash3(i, 19, 62);
			if (hf(h, 2) < 0.18f)
				continue;
			float u = (i + 0.2f + 0.6f * hf(h, 0)) / nh;
			float gx = u * A, gy = horizon_y(u) + 0.022f + 0.006f * us_noise2(u * 3.0f, 8.8f);
			float H = (0.012f + 0.012f * hf(h, 1)) * (0.7f + 0.4f * leafk) * (hf(h, 2) > 0.85f ? 2.2f : 1.0f);
			float lean = -(1.1f * gust_front(s, gx) + wob * sinf(s->fd * 7.0f + gx * 11.0f));
			M.ycut = gy + 0.002f;
			leaf_mass(c, &M, gx, gy, A / nh * 0.38f + H * 0.2f, H, 3 + (int)(4 * hf(h, 1)), h, lean);
		}
	}
}

/* starlings roosting in the belt; a sharp onset flushes them, they wheel off into the rain and drift home in
 * a lull to a new perch */
static void birds_step(st_t *s, const us_audio *a, float rdt)
{
	us_rng *r = &s->rng;
	int flush = a->beat && a->onset > 0.6f;
	for (int k = 0; k < NBIRD; k++) {
		bird_t *b = &s->bird[k];
		switch (b->state) {
		case 0:
			if (flush && us_rand(r) < 0.8f) {
				b->state = 1;
				b->p = -us_rand(r) * 0.12f; /* a ragged, staggered take-off */
			}
			break;
		case 1:
			b->p += rdt * 0.32f;
			if (b->p >= 1.0f) {
				b->p = 1.0f;
				b->state = 2;
				b->rest = us_randr(r, 3.0f, 9.0f);
			}
			break;
		case 2:
			if (a->onset < 0.35f)
				b->rest -= rdt;
			if (b->rest <= 0) {
				b->state = 3;
				b->u = us_randr(r, 0.08f, 0.92f);
			}
			break;
		default:
			b->p -= rdt * 0.12f;
			if (flush && b->p > 0.15f) { /* spooked again on the way in */
				b->state = 1;
			} else if (b->p <= 0.0f) {
				b->p = 0.0f;
				b->state = 0;
			}
		}
	}
}

static void draw_birds(st_t *s, const us_ctx *ctx, us_canvas *c, float A, float L)
{
	for (int k = 0; k < NBIRD; k++) {
		bird_t *b = &s->bird[k];
		float px, py;
		perch_pt(b, A, &px, &py);
		float p = us_sat(b->p);
		if (b->state == 0 || p <= 0.0f) {
			/* perched on the crown: a small hunched body and a tail tick */
			float v = us_sat(0.3f + 0.6f * L);
			if (c->crisp)
				stamp_line(c, px, py - 0.004f, px, py - 0.002f, us_sat(v + 0.2f), US_MAT_ACCENT);
			else {
				us_disc(c, px, py - 0.0024f, 0.0019f, v, US_MAT_ACCENT);
				wline(c, px + 0.001f, py - 0.002f, px + 0.0035f, py + 0.0015f, 0.001f, v * 0.8f, US_MAT_ACCENT);
			}
			continue;
		}
		if (p >= 1.0f)
			continue;
		/* a curved path from the canopy up and away; smaller + fainter with distance */
		float e = p * p * (3.0f - 2.0f * p) * 0.6f + 0.4f * p;
		float dx = b->dx, dy = b->dy;
		float cx = px + dx * 0.25f, cy = py + dy * 0.85f;
		float fx = px + dx, fy = py + dy;
		float x = (1 - e) * (1 - e) * px + 2 * (1 - e) * e * cx + e * e * fx;
		float y = (1 - e) * (1 - e) * py + 2 * (1 - e) * e * cy + e * e * fy;
		float sc = 1.0f - 0.65f * p;
		float flap = b->state == 1 ? sinf((float)ctx->t * 17.0f + b->phase) : 0.35f + 0.25f * sinf((float)ctx->t * 3.0f + b->phase);
		float v = us_sat((0.38f + 0.5f * L) * (1.0f - 0.6f * p));
		float ww = 0.0075f * sc, wy = 0.0045f * sc * flap;
		if (c->crisp) {
			us_line(c, x - ww, y - wy, x, y, 0.002f, v, US_MAT_ACCENT);
			us_line(c, x, y, x + ww, y - wy, 0.002f, v, US_MAT_ACCENT);
		} else {
			/* a solid little body under the beating wings */
			us_disc(c, x, y + 0.0004f, 0.0016f * sc + 0.0006f, v, US_MAT_ACCENT);
			float mx = ww * 0.45f, my = wy * 0.2f + 0.0012f * sc;
			wline(c, x - ww, y - wy, x - mx, y - my, 0.0012f, v, US_MAT_ACCENT);
			wline(c, x - mx, y - my, x, y, 0.0014f, v, US_MAT_ACCENT);
			wline(c, x, y, x + mx, y - my, 0.0014f, v, US_MAT_ACCENT);
			wline(c, x + mx, y - my, x + ww, y - wy, 0.0012f, v, US_MAT_ACCENT);
		}
	}
}

static void spawn_splashes(st_t *s, int n)
{
	us_rng *r = &s->rng;
	for (int k = 0; k < n; k++) {
		splash_t *p = s->nsplash < MAX_SPLASH ? &s->splash[s->nsplash++] : &s->splash[(int)(us_rand(r) * MAX_SPLASH) % MAX_SPLASH];
		p->x = us_rand(r);
		p->y = HZ + 0.015f + (0.985f - HZ - 0.015f) * sqrtf(us_rand(r));
		p->t = 0.0f;
	}
}

/* hats: little crowns of spray on the fields, nearer ones bigger */
static void draw_splashes(st_t *s, us_canvas *c, float A, float rdt)
{
	const float life = 0.16f;
	for (int k = 0; k < s->nsplash;) {
		splash_t *p = &s->splash[k];
		p->t += rdt;
		if (p->t > life) {
			*p = s->splash[--s->nsplash];
			continue;
		}
		float f = p->t / life, x = p->x * A, y = p->y;
		float sz = 0.004f + 0.05f * (y - HZ);
		float v = us_sat(0.75f * (1.0f - f) + 0.2f);
		if (c->crisp) {
			us_line(c, x - sz * 0.6f, y - sz * (0.4f + 0.6f * f), x, y, 0.002f, v, US_MAT_WATER);
			us_line(c, x + sz * 0.6f, y - sz * (0.4f + 0.6f * f), x, y, 0.002f, v, US_MAT_WATER);
		} else {
			float hgt = sz * (0.5f + 0.8f * f);
			wline(c, x - sz * 0.25f, y, x - sz * 0.75f, y - hgt, 0.001f, v, US_MAT_WATER);
			wline(c, x + sz * 0.25f, y, x + sz * 0.75f, y - hgt, 0.001f, v, US_MAT_WATER);
			wline(c, x, y, x, y - hgt * 1.2f, 0.001f, v * 0.8f, US_MAT_WATER);
			us_point(c, x, y - hgt * 1.6f - sz * 0.3f, 0.0012f, v * 0.8f, US_MAT_WATER);
		}
		k++;
	}
}

/* ---- life on the ridge: red deer sheltering by the oak, wildflowers in the long grass, rooks on the wind ---- */
static float hill_u(float hc, float side) { return side > 0 ? hc : 1.0f - hc; }

static void deer_pos(const st_t *s, const deer_t *h, float A, float *x, float *y)
{
	*x = hill_u(h->hc, s->ridge_side) * A + h->off;
	*y = ridge_y(us_sat(*x / A), s->ridge_side) + 0.005f;
}

/* the deer graze with their heads down; a snare makes one throw its head up and look, a ground strike
 * brings every head up and sends the nearer ones trotting a few strides away from it (they drift back to the
 * oak in a lull); in the gusts they lay their ears back and flick their tails */
static void deer_step(st_t *s, const us_audio *a, float A, float dt, float rdt)
{
	us_rng *r = &s->lrng;
	for (int k = 0; k < NDEER; k++) {
		deer_t *h = &s->deer[k];
		float x, y;
		deer_pos(s, h, A, &x, &y);
		h->look_t -= dt;
		if (h->look_t <= 0.0f) {
			/* the lead hind keeps watch: head up most of the time, grazing only now and then */
			if (h->head_t > 0.5f) {
				h->head_t = 0.0f;
				h->look_t = k == 0 ? us_randr(r, 1.5f, 3.5f) : us_randr(r, 4.0f, 10.0f);
			} else {
				h->head_t = 1.0f;
				h->look_t = k == 0 ? us_randr(r, 10.0f, 20.0f) : us_randr(r, 3.0f, 7.0f);
			}
		}
		if (a->snare_hit && h->head < 0.3f && us_rand(r) < 0.6f) {
			h->head_t = 1.0f;
			h->look_t = us_randr(r, 0.8f, 1.8f);
		}
		if (s->struck) {
			float dx = x - s->hit_x;
			h->head_t = 1.0f;
			h->look_t = us_randr(r, 3.0f, 6.0f) + (k == 0 ? 6.0f : 0.0f);
			if (fabsf(dx) < 0.7f * A) {
				h->dir = dx > 0.0f ? 1.0f : -1.0f;
				h->rest = us_randr(r, 0.6f, 1.2f); /* trot away */
			}
		}
		h->ear = us_approach(h->ear, us_sat(1.3f * s->gust), 0.35f, rdt);
		/* where to: trot away, walk back home while grazing, or stand */
		float tv = 0.0f;
		float lo = (0.45f - h->hc) * A, hi = (0.8f - h->hc) * A;
		if (s->ridge_side < 0) {
			float t0 = -hi;
			hi = -lo;
			lo = t0;
		}
		if (h->rest > 0.0f) {
			h->rest -= dt;
			tv = h->dir * 0.1f;
		} else if (fabsf(h->off) > 0.012f && h->head_t < 0.5f) {
			float d = h->off > 0.0f ? -1.0f : 1.0f;
			if (fabsf(h->vx) < 0.004f)
				h->dir = d; /* turns before it walks */
			if (h->dir == d)
				tv = d * 0.014f;
		}
		h->vx = us_approach(h->vx, tv, 0.25f, dt);
		h->off += h->vx * dt;
		if (h->off < lo || h->off > hi) {
			h->off = us_clampf(h->off, lo, hi);
			h->vx = 0.0f;
			h->rest = 0.0f;
		}
		h->leg_ph += fabsf(h->vx) * dt / (0.5f * h->S) * US_TAU;
		h->head = us_approach(h->head, h->head_t, h->head_t > h->head ? 0.12f : 0.35f, dt); /* a startle is quick, so is the dip to graze */
	}
}

/* one part of a deer: a solid silhouette (overwrites what is behind), then in Ink a fine lit outline (open:
 * the last edge, where a part joins the body, is left unlined); in Pixel a lit top edge over a dark
 * red-brown body */
static void deer_part(us_canvas *c, const float *p, int n, float fv, uint8_t fm, float rv, float rk, int open)
{
	if (c->crisp) {
		float up = 1.0f / c->s, q[2 * 48];
		for (int i = 0; i < n; i++) {
			q[2 * i] = p[2 * i];
			q[2 * i + 1] = p[2 * i + 1] - up;
		}
		fill_poly(c, q, n, us_sat(rv * rk), US_MAT_EARTH);
		fill_poly(c, p, n, fv, fm);
	} else {
		fill_poly(c, p, n, fv, fm);
		for (int i = 0; i < n - (open ? 1 : 0); i++) {
			int j = i + 1 == n ? 0 : i + 1;
			wline(c, p[2 * i], p[2 * i + 1], p[2 * j], p[2 * j + 1], 0.0011f, rv * rk, US_MAT_EARTH);
		}
	}
}

/* a red deer seen side on, in its own frame: x forward, y down, units of its size S, hooves at y = 0.
 * Deep chest and shoulder, the back rising to the haunch, the neck held up at ~45 degrees with the head and
 * ears above the back line (or stretched down to graze, the neck still clear), jointed legs: forelegs
 * nearly straight, hind legs bent back at the hock. */
static void draw_deer(st_t *s, us_canvas *c, const deer_t *h, float A, float t, float L)
{
	float x, y;
	deer_pos(s, h, A, &x, &y);
	int crisp = c->crisp;
	float S = h->S * (crisp ? 1.35f : 1.0f), d = h->dir, hd = h->head;
	hd = hd * hd * (3.0f - 2.0f * hd); /* passes quickly through the in-between poses */
	float rv = us_sat((crisp ? 0.95f : 0.4f) + 0.14f * s->lumf + 0.8f * L);
	float fv = crisp ? 0.5f + 0.2f * L : 0.02f; /* pixel: a mid brown body under a pale lit back */
	uint8_t fm = crisp ? US_MAT_EARTH : US_MAT_BG;
#define DX(lx) (x + d * (lx) * S)
#define DY(ly) (y + (ly) * S)
	float mv = us_sat(fabsf(h->vx) / 0.03f);
	/* legs, far pair first (dimmer) */
	static const int order[4] = {1, 3, 0, 2};
	for (int jj = 0; jj < 4; jj++) {
		int j = order[jj];
		int hind = j >= 2, nearl = !(j & 1);
		float lx = hind ? (nearl ? -0.36f : -0.28f) : (nearl ? 0.42f : 0.34f);
		float ph = h->leg_ph + (float)j * US_PI * 0.5f + (hind ? US_PI : 0.0f) * (float)(j & 1);
		float sw = mv * 0.14f * sinf(ph), lift = mv * 0.08f * fmaxf(0.0f, cosf(ph));
		float jx[4], jy[4], jw[4];
		if (hind) { /* hip, stifle, hock (bent back), hoof */
			jx[0] = lx; jy[0] = -0.74f; jw[0] = 0.22f;
			jx[1] = lx + 0.05f + 0.3f * sw; jy[1] = -0.5f; jw[1] = 0.12f;
			jx[2] = lx - 0.1f + 0.5f * sw; jy[2] = -0.28f - 0.5f * lift; jw[2] = 0.07f;
			jx[3] = lx - 0.04f + sw; jy[3] = -lift; jw[3] = 0.045f;
		} else { /* elbow, knee, fetlock, hoof: nearly straight */
			jx[0] = lx; jy[0] = -0.66f; jw[0] = 0.15f;
			jx[1] = lx + 0.01f + 0.4f * sw; jy[1] = -0.34f - 0.4f * lift; jw[1] = 0.07f;
			jx[2] = lx + 0.02f + 0.8f * sw; jy[2] = -0.1f - lift; jw[2] = 0.05f;
			jx[3] = lx + 0.05f + sw; jy[3] = -lift; jw[3] = 0.05f;
		}
		float rk = nearl ? 0.85f : 0.5f;
		if (crisp && S * c->s * 0.06f < 1.2f) { /* pixel: legs a pixel wide */
			float v = nearl ? fv : us_sat(fv - 0.2f);
			for (int q = 0; q < 3; q++)
				stamp_line(c, DX(jx[q]), DY(jy[q]), DX(jx[q + 1]), DY(jy[q + 1]), v, US_MAT_EARTH);
			continue;
		}
		float p[2 * 8];
		for (int q = 0; q < 4; q++) {
			p[2 * q] = DX(jx[q] - jw[q] * 0.5f);
			p[2 * q + 1] = DY(jy[q]);
			p[2 * (7 - q)] = DX(jx[q] + jw[q] * 0.5f);
			p[2 * (7 - q) + 1] = DY(jy[q]);
		}
		deer_part(c, p, 8, fv, fm, rv, rk, 1); /* the top edge (into the body) is left open */
	}
	/* the body: chest, back rising to the haunch, rump and a short tail (it flicks up in the gusts) */
	float tail = 0.06f * h->ear * (0.6f + 0.4f * sinf(t * 7.0f + h->hc * 9.0f));
	static const float BODY[] = {-0.56f, -1.02f, -0.44f, -1.09f, -0.28f, -1.07f, -0.08f, -1.0f, 0.12f, -0.99f,
				     0.3f, -1.06f, 0.42f, -1.08f, 0.58f, -0.92f, 0.62f, -0.76f, 0.54f, -0.6f,
				     0.32f, -0.54f, 0.0f, -0.55f, -0.26f, -0.6f, -0.46f, -0.66f, -0.6f, -0.8f};
	enum { NBD = (int)(sizeof(BODY) / sizeof(BODY[0]) / 2) };
	float P[2 * (NBD + 3)];
	int n = 0;
	for (int i = 0; i < NBD; i++) {
		P[2 * n] = DX(BODY[2 * i]);
		P[2 * n + 1] = DY(BODY[2 * i + 1]);
		n++;
	}
	/* the tail: a short tuft off the rump */
	P[2 * n] = DX(-0.66f); P[2 * n + 1] = DY(-0.9f - tail); n++;
	P[2 * n] = DX(-0.61f); P[2 * n + 1] = DY(-1.0f - tail * 0.5f); n++;
	deer_part(c, P, n, fv, fm, rv, 1.0f, 0);
	/* neck + head: the neck leaves the shoulder at ~45 degrees up (head up) or reaches down to the grass */
	float nib = (1.0f - us_sat(hd * 3.0f)) * 0.02f * sinf(t * 1.1f + h->hc * 40.0f);
	float na = us_lerp(1.2f, -0.8f, hd); /* angle below horizontal */
	float dnx = cosf(na), dny = sinf(na);
	float nbx = 0.44f, nby = -0.9f, nl = us_lerp(0.62f, 0.58f, hd);
	float Hx = nbx + dnx * nl, Hy = nby + dny * nl + nib;
	float nx = dny, ny = -dnx; /* crest side */
	float ha = us_lerp(1.45f, 0.5f, hd), hx = cosf(ha), hy = sinf(ha); /* head: down to graze, forward-down when up */
	float nhx = hy, nhy = -hx;                                      /* forehead side */
	float ex = -hx * 0.75f + nhx * 0.6f, ey = -hy * 0.75f + nhy * 0.6f, el = sqrtf(ex * ex + ey * ey) + 1e-6f;
	ex /= el;
	ey /= el;
	float eb = 0.15f * h->ear; /* ears laid back in the gust */
	float ex2 = ex - hx * eb, ey2 = ey - hy * eb;
	float N[] = {nbx - nx * 0.15f + 0.04f, nby - ny * 0.15f + 0.08f,
		     Hx - nx * 0.07f, Hy - ny * 0.07f,
		     Hx - nhx * 0.075f + hx * 0.04f, Hy - nhy * 0.075f + hy * 0.04f,
		     Hx - nhx * 0.045f + hx * 0.27f, Hy - nhy * 0.045f + hy * 0.27f,
		     Hx + hx * 0.34f, Hy + hy * 0.34f,
		     Hx + nhx * 0.045f + hx * 0.29f, Hy + nhy * 0.045f + hy * 0.29f,
		     Hx + nhx * 0.085f + hx * 0.07f, Hy + nhy * 0.085f + hy * 0.07f,
		     Hx + nhx * 0.08f, Hy + nhy * 0.08f,
		     Hx + nhx * 0.08f + ex2 * 0.21f, Hy + nhy * 0.08f + ey2 * 0.21f,
		     Hx + nhx * 0.05f - hx * 0.05f, Hy + nhy * 0.05f - hy * 0.05f,
		     Hx + nhx * 0.04f - hx * 0.06f + ex2 * 0.18f, Hy + nhy * 0.04f - hy * 0.06f + ey2 * 0.18f,
		     Hx + nhx * 0.01f - hx * 0.1f, Hy + nhy * 0.01f - hy * 0.1f,
		     Hx + nx * 0.08f, Hy + ny * 0.08f,
		     nbx + nx * 0.15f - 0.04f, nby + ny * 0.15f + 0.08f};
	enum { NN = (int)(sizeof(N) / sizeof(N[0]) / 2) };
	float Q[2 * NN];
	for (int i = 0; i < NN; i++) {
		Q[2 * i] = DX(N[2 * i]);
		Q[2 * i + 1] = DY(N[2 * i + 1]);
	}
	deer_part(c, Q, NN, fv, fm, rv, 1.0f, 1);
	/* the eye catches a little light */
	if (!crisp)
		us_point(c, DX(Hx + hx * 0.12f + nhx * 0.035f), DY(Hy + hy * 0.12f + nhy * 0.035f), 0.0011f, us_sat(rv * 0.9f), US_MAT_LIGHT);
#undef DX
#undef DY
}
/* rooks: a loose band beats across the low sky downwind (right to left); the gust front pushes and tosses them,
 * wings flared, before they right themselves. Fewer at night (they roost), bigger bands in autumn. */
static void rooks_step(st_t *s, const us_ctx *ctx, float A, float wind, float dt)
{
	us_rng *r = &s->lrng;
	int active = 0;
	for (int k = 0; k < NROOK; k++)
		active += s->rook[k].on;
	s->rook_next -= dt;
	if (!active && s->rook_next <= 0.0f) {
		float nf = us_smooth(0.04f, 0.3f, ctx->w->daylight);
		float au = us_world_season_w(ctx->w, 2);
		s->rook_next = us_randr(r, 10.0f, 26.0f);
		if (us_rand(r) < 0.25f + 0.75f * nf) {
			int n = 2 + (int)(ctx->p->density * 3.0f + 2.0f * au + us_rand(r));
			if (n > NROOK)
				n = NROOK;
			float x = A + 0.04f, yc = us_randr(r, 0.62f, 0.72f);
			for (int k = 0; k < n; k++) {
				rook_t *b = &s->rook[k];
				b->on = 1;
				x += us_randr(r, 0.02f, 0.09f);
				b->x = x;
				b->y = yc + us_randr(r, -0.04f, 0.04f);
				b->vx = -0.08f;
				b->vy = 0.0f;
				b->ph = us_rand(r) * US_TAU;
				b->toss = 0.0f;
				b->rot = 0.0f;
				b->sz = us_randr(r, 0.016f, 0.021f);
			}
		}
	}
	for (int k = 0; k < NROOK; k++) {
		rook_t *b = &s->rook[k];
		if (!b->on)
			continue;
		/* the gust front shoves them downwind and tosses them about (wings flared, rolling with the air) */
		float gf = gust_front(s, b->x);
		b->vx -= gf * 0.35f * dt;
		b->vy += 0.25f * gf * us_noise2((float)s->fd * 1.3f, k * 2.7f) * dt;
		b->toss = us_approach(b->toss, us_sat(1.6f * gf - 0.35f), 0.25f, dt);
		b->rot = 0.55f * us_noise2((float)s->fd * 0.9f, k * 1.9f + 4.0f);
		float tvx = -(0.05f + 1.1f * wind);
		float tvy = 0.025f * us_noise2((float)ctx->t * 0.4f, k * 3.1f) + 0.6f * (0.67f - b->y);
		b->vx = us_approach(b->vx, tvx, 0.9f, dt);
		b->vy = us_approach(b->vy, tvy, 0.5f, dt);
		b->x += b->vx * dt;
		b->y += b->vy * dt;
		b->toss *= expf(-dt / 0.45f);
		{ /* rooks flap in bursts and glide between */
			float burst = us_noise2(k * 1.3f, (float)ctx->t * 0.35f) > -0.1f;
			b->ph += dt * (b->toss > 0.4f ? 3.0f : burst ? 9.0f : 0.0f);
			if (!burst && b->toss < 0.4f)
				b->ph = us_approach(b->ph, floorf(b->ph / US_TAU) * US_TAU + 0.35f, 0.3f, dt);
		}
		if (b->x < -0.08f || b->y < 0.0f)
			b->on = 0;
	}
}

static void draw_rooks(st_t *s, us_canvas *c, float L)
{
	int crisp = c->crisp;
	for (int k = 0; k < NROOK; k++) {
		rook_t *b = &s->rook[k];
		if (!b->on)
			continue;
		float sz = b->sz, x = b->x, y = b->y;
		float dir = b->vx < 0.0f ? -1.0f : 1.0f;
		/* wing beat (tips swing from high to low); tossed: wings held up in a flared V */
		float wv = b->toss > 0.4f ? 0.85f : sinf(b->ph);
		float ang = b->rot * b->toss, ca = cosf(ang), sa = sinf(ang);
		float v = us_sat((crisp ? 0.55f : 0.4f) + 0.6f * L + 0.08f * s->lumf);
		uint8_t m = US_MAT_ACCENT;
#define RP(px_, py_, ox, oy)                                                                                         \
	do {                                                                                                           \
		float _x = (px_) * sz, _y = (py_) * sz;                                                                \
		ox = x + _x * ca - _y * sa;                                                                            \
		oy = y + _x * sa + _y * ca;                                                                            \
	} while (0)
		/* broad wings, seen spread: a thick inner arm, a long hand ending in splayed fingers */
		for (int sd = -1; sd <= 1; sd += 2) {
			float ex = sd * 0.45f, ey = -0.28f * wv - 0.05f;
			float tx = sd * 1.0f, ty = -0.62f * wv + 0.12f;
			float ax, ay, bx, by, cx2, cy2, dx2, dy2, fx, fy;
			RP(sd * 0.06f, -0.08f, ax, ay);
			RP(ex, ey - 0.07f, bx, by);
			RP(ex - sd * 0.02f, ey + 0.13f, cx2, cy2);
			RP(sd * 0.06f, 0.1f, dx2, dy2);
			RP(tx, ty, fx, fy);
			us_tri(c, ax, ay, bx, by, cx2, cy2, v, m);
			us_tri(c, ax, ay, cx2, cy2, dx2, dy2, v, m);
			us_tri(c, bx, by, fx, fy, cx2, cy2, v * 0.95f, m);
			if (!crisp)
				for (int f = 0; f < 3; f++) { /* fingered primaries */
					float gx, gy;
					RP(tx + sd * 0.12f, ty + 0.06f + 0.11f * f, gx, gy);
					wline(c, us_lerp(bx, fx, 0.6f), us_lerp(by, fy, 0.6f) + (0.04f * f) * sz, gx, gy, 0.0011f, v * 0.9f, m);
				}
		}
		/* body, head and beak toward the flight, a wedge tail behind */
		float hx, hy, tx0, ty0, t1x, t1y, t2x, t2y, bkx, bky;
		RP(dir * 0.24f, -0.02f, hx, hy);
		RP(dir * 0.38f, 0.0f, bkx, bky);
		RP(-dir * 0.2f, 0.02f, tx0, ty0);
		RP(-dir * 0.42f, -0.06f, t1x, t1y);
		RP(-dir * 0.42f, 0.12f, t2x, t2y);
		us_line(c, tx0, ty0, hx, hy, (crisp ? 0.003f : 0.17f * sz), v, m);
		us_disc(c, hx, hy, crisp ? 0.0025f : 0.085f * sz, v, m);
		if (!crisp)
			wline(c, hx, hy, bkx, bky, 0.0012f, v, m);
		us_tri(c, tx0, ty0, t1x, t1y, t2x, t2y, v * 0.9f, m);
#undef RP
	}
}

/* wildflowers in the ridge grass: ox-eye daisies and poppies on long stems, each a damped spring that the
 * wind leans over and the gust front bows downwind as it rolls through */
static void draw_flowers(st_t *s, const us_ctx *ctx, us_canvas *c, float A, float wind, float Lg, float dt)
{
	float side = s->ridge_side;
	us_world *w = ctx->w;
	float sp = us_world_season_w(w, 0), su = us_world_season_w(w, 1), au = us_world_season_w(w, 2), wi = us_world_season_w(w, 3);
	float bloomk = us_sat(0.7f * sp + 1.0f * su + 0.35f * au) * (1.0f - wi);
	int nf = 12 + (int)(18.0f * ctx->p->density);
	int crisp = c->crisp;
	for (int k = 0; k < nf && k < NFLW; k++) {
		uint32_t h = hash3(k, 11, 93);
		float hc = 0.4f + 0.6f * hf(h, 0);
		float u = hill_u(hc, side);
		float top = ridge_y(u, side);
		float gy = top + 0.012f + (0.995f - top - 0.012f) * hf(h, 1) * hf(h, 1);
		{ /* not in the puddle */
			float pu = hill_u(0.58f, side), ex = (u - pu) * A / 0.11f, ey = (gy - ridge_y(pu, side) - 0.06f) / 0.022f;
			if (ex * ex + ey * ey < 1.0f)
				continue;
		}
		float x = u * A;
		float near = us_smooth(0.88f, 1.0f, gy);
		float Ls = (0.03f + 0.025f * hf(h, 2)) * (0.75f + 0.6f * near);
		float tgt = -(0.12f + 7.0f * wind * (0.6f + 0.4f * us_noise2(x * 3.0f - s->fd * 0.8f, k * 0.37f)) +
			      (0.7f + 0.3f * hf(h, 2)) * gust_front(s, x)) +
			    0.12f * s->rip * sinf(s->fd * 9.0f + x * 13.0f);
		s->fl_v[k] += (90.0f * (tgt - s->fl_a[k]) - 16.0f * s->fl_v[k]) * dt;
		s->fl_a[k] += s->fl_v[k] * dt;
		s->fl_a[k] = us_clampf(s->fl_a[k], -1.4f, 0.6f);
		float an = s->fl_a[k];
		float dxl = x - s->hit_x;
		float Lt = Lg * (0.4f + 0.6f * expf(-dxl * dxl / 0.15f)) + 0.15f * s->heat_g + 0.3f * s->sf; /* sheet lightning shows them */
		float mx = x + sinf(an * 0.45f) * Ls * 0.5f, my = gy - cosf(an * 0.45f) * Ls * 0.5f;
		float hx = mx + sinf(an) * Ls * 0.5f, hy = my - cosf(an) * Ls * 0.5f;
		float sv = us_sat((crisp ? 0.28f : 0.18f) + 0.06f * s->lumf + 0.8f * Lt);
		if (crisp) {
			us_line(c, x, gy, mx, my, 0.002f, sv, US_MAT_LEAF);
			us_line(c, mx, my, hx, hy, 0.002f, sv, US_MAT_LEAF);
		} else {
			wline(c, x, gy, mx, my, 0.0011f, sv, US_MAT_LEAF);
			wline(c, mx, my, hx, hy, 0.001f, sv, US_MAT_LEAF);
			/* a leaf low on the stem */
			float lx = us_lerp(x, mx, 0.5f), ly = us_lerp(gy, my, 0.5f);
			wline(c, lx, ly, lx + ((k & 1) ? 1.0f : -1.0f) * Ls * 0.18f + sinf(an) * Ls * 0.1f, ly - Ls * 0.1f, 0.001f, sv * 0.9f, US_MAT_LEAF);
		}
		if (hf(h, 2) > bloomk + 0.1f) /* out of season: a bare stalk */
			continue;
		float hr = (0.0032f + 0.0028f * near);
		float gl = 0.0f;
		float hv = us_sat((crisp ? 0.5f : 0.36f) + 0.12f * s->lumf + 0.9f * Lt + gl);
		int poppy = (h >> 30) & 1;
		if (au > 0.55f) { /* autumn: seed heads */
			us_point(c, hx, hy, crisp ? 0.003f : hr * 0.5f, hv * 0.7f, US_MAT_STEM);
			continue;
		}
		if (crisp) {
			us_disc(c, hx, hy, 0.0035f, hv, poppy ? US_MAT_BLOOM : US_MAT_ACCENT);
			if (!poppy)
				us_put(c, (int)(hx * c->s), (int)(hy * c->s), us_sat(hv + 0.2f), US_MAT_LIGHT);
		} else if (poppy) {
			/* a cup of petals, nodding with the stem */
			float ca = cosf(an), sa = sinf(an);
			for (int q = -2; q <= 2; q++) {
				float pa = q * 0.38f;
				float ex = hx + (sinf(pa) * ca + cosf(pa) * sa) * hr * 1.2f, ey = hy - (cosf(pa) * ca - sinf(pa) * sa) * hr * 1.0f;
				wline(c, hx, hy, ex, ey, 0.0013f, hv, US_MAT_BLOOM);
			}
		} else {
			for (int q = 0; q < 8; q++) {
				float pa = q * US_TAU / 8.0f + an;
				wline(c, hx + cosf(pa) * hr * 0.3f, hy + sinf(pa) * hr * 0.3f * 0.6f, hx + cosf(pa) * hr, hy + sinf(pa) * hr * 0.6f, 0.001f, hv,
				      US_MAT_ACCENT);
			}
			us_point(c, hx, hy, hr * 0.28f, us_sat(hv + 0.15f), US_MAT_LIGHT);
		}
	}
}

/* ---- lush: tussocky sward and thickets on the ridge, rough growth along the bottom edge ----
 * Dense growth is drawn as dark-filled masses with a fine lit rim: the fill hides what stands behind it, so
 * the layers read in depth. All of it bows downwind in the gust front and flutters with the ripple. */

/* the ground line a sward row stands on: the ridge (yo below its crest) or, for the fringe, the bottom edge */
static float sward_y(float u, float side, float yo, int fringe)
{
	if (fringe)
		return 1.0f + yo + 0.006f * us_noise2(u * 9.0f, 4.4f);
	return ridge_y(u, side) + yo;
}

/* a band of tussocky grass: irregular clumps of pointed blades, filled dark, the blade tips rimmed */
static void sward(st_t *s, us_canvas *c, float A, float side, float yo, int fringe, float hgt, int ntip, float wind,
		  float fillv, float rimv)
{
	enum { CH = 9 };
	uint8_t m = US_MAT_LEAF;
	float cover = 0.03f;
	for (int c0 = 0; c0 < ntip; c0 += CH) {
		int c1 = c0 + CH < ntip ? c0 + CH : ntip;
		float pts[2 * 40], rim[2 * 24];
		int n = 0, nr = 0;
		for (int k = c0; k <= c1; k++) {
			uint32_t h = hash3(k, (int)(yo * 1000.0f) + fringe * 77, 41);
			float u = (float)k / ntip;
			float gx = u * A, gy = sward_y(u, side, yo, fringe);
			float clump = 0.5f + 0.5f * us_noise2(u * 14.0f + yo * 50.0f, 7.7f + fringe);
			float notch = hgt * (0.1f + 0.35f * clump * hf(h, 0));
			pts[2 * n] = gx;
			pts[2 * n + 1] = gy - notch;
			n++;
			rim[2 * nr] = gx;
			rim[2 * nr + 1] = gy - notch;
			nr++;
			if (k == c1)
				break;
			float um = (k + 0.25f + 0.5f * hf(h, 1)) / ntip;
			float tx = um * A, ty = sward_y(um, side, yo, fringe);
			float th = hgt * (0.3f + 1.1f * clump) * (0.55f + 0.6f * hf(h, 2));
			/* lean downwind (left): the storm wind, the gust front rolling through, a ripple flutter */
			float lean = 0.25f + 6.0f * wind * (0.6f + 0.4f * us_noise2(tx * 3.0f - s->fd * 1.2f, yo * 30.0f)) +
				     1.5f * gust_front(s, tx) + 0.35f * s->rip * sinf(s->fd * 11.0f + tx * 17.0f);
			pts[2 * n] = tx - lean * th;
			pts[2 * n + 1] = ty - th * (1.0f - 0.25f * us_sat(lean - 0.5f));
			n++;
			rim[2 * nr] = pts[2 * n - 2];
			rim[2 * nr + 1] = pts[2 * n - 1];
			nr++;
		}
		for (int k = c1; k >= c0 && n < 40; k -= 2) {
			float u = (float)k / ntip;
			pts[2 * n] = u * A;
			pts[2 * n + 1] = sward_y(u, side, yo, fringe) + cover;
			n++;
		}
		if (n < 40 && ((c1 - c0) & 1)) {
			float u = (float)c0 / ntip;
			pts[2 * n] = u * A;
			pts[2 * n + 1] = sward_y(u, side, yo, fringe) + cover;
			n++;
		}
		if (!c->crisp || fringe)
			fill_poly(c, pts, n, fillv, c->crisp ? US_MAT_STEM : m);
		if (c->crisp)
			us_polyline(c, rim, nr, 0.003f, rimv, m);
		else
			for (int k = 0; k + 1 < nr; k++)
				wline(c, rim[2 * k], rim[2 * k + 1], rim[2 * k + 2], rim[2 * k + 3], 0.001f, rimv, m);
	}
}

/* bramble and gorse thickets: on the crest (behind the deer) or along the bottom edge (the nearest layer);
 * gorse carries yellow flowers from spring into summer */
static void thickets(st_t *s, us_canvas *c, float A, float side, int front, float dens, float leafk, float bloomk,
		     float Lg, float lift)
{
	int crisp = c->crisp;
	int n = front ? 4 + (int)(5.0f * dens) : 6 + (int)(8.0f * dens);
	mass_t M;
	M.fill = crisp ? 0.2f : 0.02f;
	M.lw = crisp ? 0.003f : 0.001f;
	M.mf = crisp ? US_MAT_STEM : US_MAT_LEAF;
	M.flick = 0.12f * us_sat(s->glint) + 0.02f;
	M.t = s->fd;
	M.ycut = 9.0f;
	for (int i = 0; i < n; i++) {
		uint32_t h = hash3(i, front ? 5 : 6, 73);
		float gx, gy, R;
		if (front) {
			float u = (i + 0.1f + 0.8f * hf(h, 0)) / n;
			gx = u * A;
			gy = 1.03f;
			R = (0.035f + 0.025f * hf(h, 1)) * (0.8f + 0.3f * dens);
		} else {
			float hc = 0.3f + 0.7f * (i + hf(h, 0)) / n;
			float u = hill_u(hc, side);
			gx = u * A;
			gy = ridge_y(u, side) + 0.01f;
			R = (0.016f + 0.014f * hf(h, 1)) * (0.75f + 0.35f * leafk) * (0.6f + 0.6f * us_smooth(0.3f, 0.9f, hc));
		}
		float dx = gx - s->hit_x;
		float Lt = Lg * (0.4f + 0.6f * expf(-dx * dx / 0.15f)) + 0.15f * s->heat_g + 0.2f * s->sf;
		M.rim = us_sat((crisp ? 0.4f : 0.46f) * lift + 0.8f * Lt);
		int gorse = hf(h, 2) < 0.4f;
		M.mr = leafk > 0.3f ? US_MAT_LEAF : US_MAT_STEM;
		float lean = -(1.2f * gust_front(s, gx) + 0.12f * s->rip * sinf(s->fd * 8.0f + gx * 9.0f) + 0.1f);
		int nb = 4 + (int)(4.0f * hf(h, 0));
		leaf_mass(c, &M, gx, gy, R, R * (front ? 1.2f : 1.5f), nb, h, lean);
		if (gorse && bloomk > 0.1f) { /* gorse in flower: a sprinkle of yellow over the crown */
			int nfl = (int)(6 + 10 * bloomk);
			for (int q = 0; q < nfl; q++) {
				uint32_t hq = hash3(i, q, 74);
				float fx = gx + (hf(hq, 0) - 0.5f) * R * 2.6f, fy = gy - R * (0.4f + 1.1f * hf(hq, 1));
				fx += lean * (gy - fy);
				float tw = 0.8f + 0.2f * sinf(s->fd * 5.0f + q);
				us_point(c, fx, fy, crisp ? 0.003f : 0.0013f, us_sat((crisp ? 0.6f : 0.45f) * lift * tw + 0.6f * Lt), US_MAT_BLOOM);
			}
		}
	}
}

static void frame(void *sp, const us_ctx *ctx, us_canvas *c)
{
	st_t *s = sp;
	const us_audio *a = ctx->a;
	us_world *w = ctx->w;
	float dt = ctx->dt, rdt = ctx->real_dt, A = ctx->aspect;
	float dens = ctx->p->density;
	float t = (float)ctx->t;
	us_rng *r = &s->rng;
	s->struck = 0;

	/* ---- charge: swell builds it (world also builds it slowly), strikes discharge ---- */
	float drive = us_smooth(0.25f, 0.8f, a->swell) * 0.03f + 0.008f * a->level * a->active;
	us_world_add(w, &w->storm_charge, drive, dt);
	float ch = w->storm_charge;
	if (!s->inited) {
		s->ch_vis = ch;
		s->rain = us_sat(ch * 0.6f + w->moisture * 0.2f - 0.2f);
		s->build = 0.35f * ch;
		s->inited = 1;
	}
	s->ch_vis = us_approach(s->ch_vis, ch, 2.5f, rdt);
	float cv = s->ch_vis;

	/* ---- loudness builds the storm; quiet clears it ---- */
	float act = 0.3f + 0.7f * a->active;
	{
		float bt = us_sat(a->level * act * 1.15f);
		s->build = us_approach(s->build, bt, bt > s->build ? 1.2f : 1.8f, rdt); /* the clouds gather slowly */
		s->lum = us_approach(s->lum, bt, bt > s->lum ? 0.25f : 0.5f, rdt);     /* light + rain follow faster */
		s->lumf = us_approach(s->lumf, us_sat(0.7f * bt + 0.5f * (a->flow - 0.06f)), 0.3f, rdt);
	}
	float bd = s->build;
	float wind = 0.008f + 0.025f * w->wind + 0.02f * cv + 0.02f * bd;
	/* the decks drift and boil faster as the music drives harder (the flow is the storm's engine) */
	float flw = us_sat(a->flow - 0.06f);
	s->drift += dt * (0.014f + 0.012f * w->wind + 0.01f * cv + 0.008f * bd + 0.035f * flw + 0.03f * s->gust);
	s->evo += dt * (0.014f + 0.015f * cv + 0.012f * bd + 0.05f * flw);

	/* ---- the music's parts, each eased into its own envelope ---- */
	s->rumble = us_approach(s->rumble, a->sub * act, a->sub > s->rumble ? 0.6f : 1.2f, rdt);
	s->swellv = us_approach(s->swellv, a->swell, 2.0f, rdt);
	/* the flow signals (springs with momentum): gust (kick + low end) heaves the decks, slants the rain and
	 * rolls a front through the growth; ripple (snare + mids) flutters it and swells a light inside the deck;
	 * shimmer (hats + air) glints the rain. Hits only spawn things (splashes, lightning, a startled deer). */
	s->gust = us_sat((a->gust - 0.06f) * 1.08f);
	s->rip = us_sat((a->ripple - 0.06f) * 1.08f);
	s->fd = (float)fmod(a->drift, 10000.0);
	s->lvl_avg = us_approach(s->lvl_avg, a->level, 4.0f, rdt);
	/* a surge: how far the gust has risen above its recent level (smooth, it only exists while the gust
	 * builds and for a moment after), so each fresh push heaves the decks and slants the rain */
	s->gslow = us_approach(s->gslow, s->gust, 0.6f, rdt);
	float surge = us_sat((s->gust - s->gslow) * 2.5f);
	s->heave = us_sat(0.55f * s->gust + 0.9f * surge);
	s->glint = us_sat((a->shimmer - 0.06f) * 1.2f);
	{
		float gt = act * (0.45f * a->mid * a->mid + 0.75f * s->rip);
		s->glow_v = us_approach(s->glow_v, gt, gt > s->glow_v ? 0.2f : 0.5f, rdt);
	}
	if (a->hat_hit)
		spawn_splashes(s, 4 + (int)(10.0f * us_sat(0.25f + s->rain) * (0.5f + dens)));
	s->tower_rise += dt * (0.004f + 0.014f * s->swellv + 0.006f * cv);
	s->tower_h = us_approach(s->tower_h, 0.27f + 0.05f * cv + 0.06f * s->swellv, 3.0f, rdt);
	birds_step(s, a, rdt);

	/* ---- the decks ---- */
	float cov = us_sat(0.08f + 0.62f * bd + 0.25f * cv + 0.08f * w->moisture + 0.24f * (dens - 0.5f));
	float yb = 0.04f + 0.1f * cov + 0.04f * cv; /* the overhead scud's base */
	s->deck_y = TOWER_B - 0.05f;
	s->npuff = 0;
	{
		deck_t far = {HZ - 0.035f - 0.012f * cov, 0.02f, 0.034f, 0.012f, 0.25f, 0.5f, 2.2f, 0.006f, 2, 1, 0.0f, 2.3f};
		deck_t mid = {TOWER_B + 0.04f + 0.02f * cov, 0.05f, 0.055f, 0.032f, 0.55f, 0.46f, 0.95f, 0.026f,
			      2 + (dens > 0.35f) + (dens > 0.75f), 1, 0.75f, 1.3f};
		int nr = 2 + (int)((yb + 0.06f) / 0.06f);
		if (nr > 5)
			nr = 5;
		deck_t nearl = {yb, 0.06f, 0.07f, 0.045f, 1.6f, 0.3f, 0.9f, 0.046f, nr, 0, 0.55f, 1.9f};
		gen_deck(s, A, LY_FAR, &far, us_sat(cov * 0.35f + 0.15f));
		gen_deck(s, A, LY_MID, &mid, 0.06f + 0.24f * cov);
		gen_tower(s, A);
		gen_deck(s, A, LY_NEAR, &nearl, us_sat(cov * 0.85f));
	}
	bin_puffs(s, A);
	/* the visible underside per column (thunderhead, middle bank, scud): rain source + strike origins */
	for (int i = 0; i < GW; i++) {
		s->col[i] = 0;
		s->colb[i] = 0;
	}
	for (int k = 0; k < s->npuff; k++) {
		const puff_t *p = &s->puff[k];
		if (p->layer == LY_FAR || p->h > 8.5f)
			continue;
		int i0 = (int)floorf((p->x - p->r * p->ax) / A * GW), i1 = (int)ceilf((p->x + p->r * p->ax) / A * GW);
		if (i0 < 0) i0 = 0;
		if (i1 > GW - 1) i1 = GW - 1;
		for (int i = i0; i <= i1; i++) {
			float dx = ((i + 0.5f) / GW * A - p->x) / p->ax;
			float q = p->r * p->r - dx * dx;
			if (q <= 0)
				continue;
			float bot = fminf(p->y + sqrtf(q), p->cut);
			if (bot > s->colb[i]) {
				s->colb[i] = bot;
				s->col[i] = p->m * (p->layer == LY_MID ? 0.8f : 1.0f);
			}
		}
	}

	/* mids: a soft light wanders inside the deck; brighter music lifts it higher into the cloud */
	s->glow_x = A * (0.5f + 0.45f * us_noise2(t * 0.045f, 1.7f));
	s->glow_y = us_approach(s->glow_y, us_clampf(TOWER_B - 0.06f - 0.3f * a->centroid, 0.1f, 0.6f), 1.0f, rdt);
	s->glow_a = (ctx->crisp ? 0.14f : 0.26f) * s->glow_v * (0.75f + 0.25f * us_noise2(t * 1.3f, 5.5f));

	/* ---- snare hits spawn lightning inside the clouds (now and then, not on every hit: it rests between
	 * flashes); a built-up storm sends some of it to the ground ---- */
	s->cool -= rdt;
	s->sf_cool -= rdt;
	s->bolt_t += rdt;
	s->sf_t += rdt;
	if (a->snare_hit && s->sf_cool <= 0.0f && us_rand(r) < (0.2f + 0.3f * bd) * us_smooth(0.15f, 0.5f, a->flow)) {
		s->sf_cool = us_randr(r, 1.5f, 4.0f) * (1.2f - 0.4f * bd);
		int best = (int)(us_rand(r) * GW);
		for (int k = 0; k < 4; k++) {
			int i = (int)(us_rand(r) * GW) % GW;
			if (s->col[i] > s->col[best])
				best = i;
		}
		s->sf_x = (best + 0.5f) / GW * A;
		s->sf_y = (s->colb[best] > 0 ? s->colb[best] : yb) - us_randr(r, 0.03f, 0.1f);
		s->sf_t = 0;
		float fk = us_sat((a->flow - 0.06f) * 1.2f); /* the harder the music drives, the brighter the lightning */
		s->sf_amp = (0.2f + 0.3f * us_sat(a->snare)) * (0.3f + 0.9f * fk);
		/* bolts come with the storm at full cry (built up and the music driving hard), not in a lull */
		float pb = us_sat(0.6f * bd + 0.45f * cv - 0.15f) * us_smooth(0.3f, 0.65f, a->flow) *
			   us_smooth(1.0f, 1.25f, (a->level + 0.3f * a->onset) / (s->lvl_avg + 0.05f));
		if (s->cool <= 0 && a->snare > 0.45f && us_rand(r) < pb) {
			if (us_rand(r) < 0.25f + 0.35f * cv) {
				strike(s, A, 1, dens, a->snare, a->width);
				s->struck = 1;
				us_world_add(w, &w->storm_charge, -us_randr(r, 0.05f, 0.1f), 1.0f);
				s->cool = us_randr(r, 4.0f, 9.0f) * (1.25f - 0.6f * ch);
			} else {
				strike(s, A, 0, dens, a->snare, a->width);
				us_world_add(w, &w->storm_charge, -0.03f, 1.0f);
				s->cool = us_randr(r, 1.0f, 2.5f);
			}
			s->bolt_amp *= 0.55f + 0.45f * fk;
			s->sf_x = s->bolt_x;
		}
	}
	{
		float tt = s->sf_t;
		s->sf = tt < 0.6f ? s->sf_amp * (expf(-tt / 0.07f) + (tt > 0.1f ? 0.45f * expf(-(tt - 0.1f) / 0.06f) : 0.0f)) : 0.0f;
	}
	/* other transients (bells, plucks, stray hits): a flicker deep inside the distant thunderhead */
	s->small_cool -= rdt;
	if (a->beat && !a->kick_hit && !a->snare_hit && !a->hat_hit && a->onset > 0.25f && s->small_cool <= 0) {
		s->heat_t = 0;
		s->heat_x = s->tower_u * A + us_randn(r) * 0.04f;
		s->heat_y = HZ - s->tower_h * us_randr(r, 0.3f, 0.8f);
		s->heat_amp = 0.35f + 0.4f * a->onset;
		s->small_cool = us_randr(r, 0.6f, 1.5f);
	}
	/* flash envelope from the return strokes */
	s->flash = 0;
	if (s->nseg > 0)
		for (int k = 0; k < s->nstrokes; k++) {
			float tt = s->bolt_t - s->stroke_t[k];
			if (tt >= 0)
				s->flash += expf(-tt / 0.045f) * (k == 0 ? 1.0f : 0.55f);
		}
	if (s->flash > 1.2f)
		s->flash = 1.2f;

	/* ---- heat lightning: distant, in-cloud, the storm's breath in long quiet (not the first seconds) ---- */
	s->heat_next -= rdt;
	if (a->silence > 0.2f && a->silence < 3.0f && s->heat_next < 0.5f)
		s->heat_next = 0.5f;
	if (s->heat_next <= 0) {
		s->heat_t = 0;
		s->heat_x = us_randr(r, 0.1f, 0.9f) * A;
		s->heat_y = us_randr(r, 0.1f, yb);
		if (us_rand(r) < 0.6f) { /* often deep inside the distant thunderhead */
			s->heat_x = s->tower_u * A + us_randn(r) * 0.05f;
			s->heat_y = HZ - s->tower_h * us_randr(r, 0.35f, 0.85f);
		}
		s->heat_next = us_randr(r, 4.0f, 12.0f) * (1.2f - 0.5f * cv);
		s->heat_amp = 0.7f;
	}
	s->heat_t += rdt;
	{
		float ht = s->heat_t;
		float v = 0;
		/* distant heat lightning is a soft flicker, deep in the cloud: rounded swells, not a strobe */
		if (ht < 1.0f) {
			float q0 = (ht - 0.16f) / 0.075f, q1 = (ht - 0.4f) / 0.08f, q2 = (ht - 0.66f) / 0.1f;
			v = (expf(-q0 * q0) + 0.7f * expf(-q1 * q1) + 0.5f * expf(-q2 * q2)) * 0.5f;
		}
		s->heat_v = v * s->heat_amp;
		s->heat_g = 0.2f * s->heat_v;
	}

	/* ---- rain: how much, how slanted, where the shafts hang ---- */
	float rain_t = us_sat(0.15f * cv + 1.0f * s->lum * (0.35f + 0.65f * cov) + 0.12f * w->moisture - 0.15f);
	s->rain = us_approach(s->rain, rain_t, 0.6f, rdt);
	us_world_add(w, &w->moisture, 0.006f * s->rain, dt);
	float hv = s->heave;
	float slant = 0.15f + 1.2f * wind + 0.45f * hv; /* the kick's gust leans the rain over */
	float shaft[GW];
	for (int i = 0; i < GW; i++)
	{
		float u = (i + 0.5f) / GW * A;
		shaft[i] = us_smooth(-0.1f, 0.45f, us_noise3(u * 2.6f + s->drift * 1.2f, 3.3f, s->evo * 0.6f)) *
			   (0.25f + 0.75f * us_smooth(-0.2f, 0.35f, us_noise2(u * 9.0f + s->drift * 1.2f, s->evo * 0.4f + 7.0f)));
	}

	/* ---- the sky: clouds, the bright gap on the horizon, rain shafts, far fields ---- */
	/* where the shafts hang: the heavy bases, softened across columns so curtains fade at their edges */
	{
		float tmp[GW];
		for (int i = 0; i < GW; i++) {
			s->rw[i] = s->colb[i] > 0.0f ? us_smooth(0.3f, 0.75f, s->col[i]) * shaft[i] : 0.0f;
			{
				float dxt = ((i + 0.5f) / GW - s->tower_u) * A;
				float core = expf(-dxt * dxt / 0.006f) * (0.45f + 0.55f * s->build);
				if (s->colb[i] > TOWER_B - 0.03f && core > s->rw[i])
					s->rw[i] = core;
			}
			float b = s->colb[i];
			for (int k = 1; k < 5 && b <= 0.0f; k++) {
				if (i - k >= 0 && s->colb[i - k] > 0.0f)
					b = s->colb[i - k];
				else if (i + k < GW && s->colb[i + k] > 0.0f)
					b = s->colb[i + k];
			}
			s->rb[i] = b > 0.0f ? b : 2.0f;
		}
		for (int pass = 0; pass < 2; pass++) {
			for (int i = 0; i < GW; i++) {
				float a = 0, wsum = 0;
				for (int k = -2; k <= 2; k++)
					if (i + k >= 0 && i + k < GW) {
						float wk = 3.0f - abs(k);
						a += s->rw[i + k] * wk;
						wsum += wk;
					}
				tmp[i] = a / wsum;
			}
			memcpy(s->rw, tmp, sizeof(tmp));
		}
	}
	sky_raster(s, ctx, c, A, slant);
	if (!ctx->crisp)
		draw_puffs_ink(s, c, A);
	/* the anvil's frayed end: fibrous streamers combed out downwind */
	{
		float sl = 0.4f + 0.7f * s->lumf;
		for (int k = 0; k < 9; k++) {
			uint32_t h = hash3(k, 3, 81);
			float y0 = s->anv_y + s->anv_th * (hf(h, 0) - 0.5f) * 2.2f;
			float x0 = s->anv_x1 + 0.06f * (hf(h, 1) - 0.2f);
			float len = 0.06f + 0.12f * hf(h, 2);
			float px = x0, py = y0;
			for (int q = 1; q <= 8; q++) {
				float f = q / 8.0f;
				float x = x0 - len * f;
				float y = y0 + 0.006f * us_noise2(k * 1.7f + f * 2.0f, s->evo * 0.8f) + 0.01f * f * f * (hf(h, 1) - 0.4f);
				float v = (ctx->crisp ? 0.3f : 0.22f) * sl * (1.0f - f) * (0.6f + 0.4f * hf(h, 0)) + 0.4f * lit(s, x, y) * (1.0f - f);
				if (v > 0.03f) {
					if (ctx->crisp)
						us_line(c, px, py, x, y, 0.002f, us_sat(v), v > 0.2f ? US_MAT_ACCENT : US_MAT_BG);
					else
						wline(c, px, py, x, y, 0.001f, us_sat(v), US_MAT_ACCENT);
				}
				px = x;
				py = y;
			}
		}
	}

	/* ---- stars in the gaps of a thin deck (gone once it closes over) ---- */
	{
		float sv = (1.0f - us_smooth(0.35f, 0.85f, cov)) * (1.0f - us_smooth(0.2f, 0.6f, w->daylight));
		if (sv > 0.02f)
			for (int i = 0; i < (ctx->crisp ? 50 : 110); i++) {
				uint32_t h = (uint32_t)i * 2654435761u + 77u;
				float u = ((h >> 8) & 4095) / 4095.0f, y = ((h >> 20) & 1023) / 1023.0f * 0.55f;
				if (cover(s, -1, u * A, y, 0.0f, 1))
					continue;
				float tw = 0.7f + 0.3f * us_noise2(i * 1.3f, t * 1.5f);
				float m = ((h >> 3) & 31) / 31.0f;
				us_point(c, u * A, y, ctx->crisp ? 0.003f : 0.001f + 0.0006f * m, (0.12f + 0.4f * m * m) * tw * sv, US_MAT_LIGHT);
			}
	}

	/* ---- rain drops under the heavy masses ---- */
	{
		float fl = us_sat(a->flow - 0.06f);
		int spawn = (int)(s->rain * (160.0f + 900.0f * dens) * rdt * (0.3f + 1.8f * fl + 1.2f * hv) + us_rand(r));
		for (int k = 0; k < spawn && s->ndrop < MAX_DROP; k++) {
			int i = (int)(us_rand(r) * GW) % GW;
			if (s->colb[i] <= 0.0f)
				continue;
			if (us_rand(r) > us_smooth(0.3f, 0.75f, s->col[i]) * (0.3f + 0.7f * shaft[i]))
				continue;
			drop_t *d = &s->drop[s->ndrop++];
			d->x = (i + us_rand(r)) / GW;
			d->y = s->colb[i] + us_randr(r, -0.015f, 0.03f);
			d->vy = us_randr(r, 1.1f, 1.7f);
			d->vx = d->vy * us_randr(r, 0.85f, 1.15f);
			d->len = us_randr(r, 0.02f, 0.05f);
			d->v = us_randr(r, 0.18f, 0.4f);
		}
		int kk = 0;
		for (int k = 0; k < s->ndrop;) {
			drop_t *d = &s->drop[k];
			float sx = d->vx * slant;
			d->x += sx * dt * (0.8f + 0.5f * fl + 0.8f * hv) / A;
			d->y += d->vy * dt * (0.8f + 0.5f * fl + 0.5f * hv);
			float gy = horizon_y(us_sat(d->x));
			if (d->y > gy || d->x > 1.05f || d->x < -0.05f) {
				*d = s->drop[--s->ndrop];
				continue;
			}
			uint32_t hh = (uint32_t)k * 2654435761u;
			if (ctx->crisp && (kk++ & 1)) {
				k++;
				continue;
			}
			float x = d->x * A;
			float tl = d->len / (d->vy + 1e-3f) * (1.0f + 1.1f * hv);
			/* hats: a scatter of drops catch the light */
			float glint = s->glint * ((hh >> 27) < 9 ? 0.75f : 0.1f);
			float v = d->v * (0.55f + 0.3f * s->lum + 0.8f * fl + 0.6f * hv) + glint + 0.5f * lit(s, x, d->y);
			float x1 = x - sx * tl, y1 = d->y - d->vy * tl;
			if (ctx->crisp)
				us_line(c, x, d->y, x1, y1, 0.002f, us_sat(v), US_MAT_WATER);
			else
				wline(c, x, d->y, x1, y1, 0.0009f, us_sat(v), US_MAT_WATER);
			k++;
		}
	}

	/* ---- rooks on the wind, in front of the far bank ---- */
	rooks_step(s, ctx, A, wind, dt);
	draw_rooks(s, c, s->flash * s->bolt_amp + 0.1f * s->heat_g);

	/* ---- lightning channel ---- */
	if (s->nseg > 0) {
		float after = 0.32f * expf(-s->bolt_t / 0.5f); /* retinal afterimage */
		float fv = s->flash > after ? s->flash : after;
		if (fv < 0.01f) {
			s->nseg = 0;
		} else {
			for (int k = 0; k < s->nseg; k++) {
				seg_t *g = &s->seg[k];
				float v = us_sat(fv * g->v * (s->flash > after ? 1.0f : 0.8f));
				if (!ctx->crisp && s->flash > 0.2f) {
					us_line(c, g->x0, g->y0, g->x1, g->y1, 0.016f * g->w, v * 0.12f, US_MAT_LIGHT);
					us_line(c, g->x0, g->y0, g->x1, g->y1, 0.0065f * g->w, v * 0.35f, US_MAT_LIGHT);
				}
				us_line(c, g->x0, g->y0, g->x1, g->y1, (ctx->crisp ? 0.003f : 0.0032f) * g->w, us_sat(v * 1.15f), US_MAT_LIGHT);
			}
		}
	}

	/* ---- horizon, ground, trees (lit by the flash) ---- */
	{
		float L = 0.7f * s->flash * s->bolt_amp; /* the land catches the flash (not at full: the bolt itself is the bright thing) */
		float pts[2 * 65];
		for (int i = 0; i <= 64; i++) {
			float u = i / 64.0f;
			pts[2 * i] = u * A;
			pts[2 * i + 1] = horizon_y(u);
		}
		float hzv = 0.4f + 0.5f * L + 0.15f * s->heat_g;
		us_polyline(c, pts, 65, 0.0016f, us_sat(hzv), US_MAT_EARTH);
		if (!ctx->crisp) {
			/* Ink: the patchwork's hedgerows and field edges, in perspective (rows crowd toward the horizon,
			 * edges run to a vanishing point), so the fields read as a plain going away; the flash lights them */
			float vx = 0.5f * A;
			for (int k = 1; k <= 7; k++) {
				float d = 1.0f / (k / 0.09f) - 0.006f;
				if (d < 0.004f)
					continue;
				float fp[2 * 33];
				for (int i = 0; i <= 32; i++) {
					float u = i / 32.0f;
					fp[2 * i] = u * A;
					fp[2 * i + 1] = horizon_y(u) + d;
				}
				float fv = 0.1f + 0.6f * d + 0.6f * L * (0.4f + 0.6f * expf(-(fp[2 * 16] - s->hit_x) * (fp[2 * 16] - s->hit_x) / 0.2f));
				us_polyline(c, fp, 33, 0.001f, us_sat(fv), US_MAT_EARTH);
			}
			for (int n = -9; n <= 9; n++) {
				float X = n / 0.32f;
				float d1 = 0.17f, x1 = vx + X / (1.0f / (d1 + 0.006f));
				float d0 = 0.012f, x0 = vx + X / (1.0f / (d0 + 0.006f));
				float lv = 0.12f + 0.5f * L;
				wline(c, x0, HZ + d0, x1, HZ + d1, 0.001f, us_sat(lv), US_MAT_EARTH);
			}
		}
		{
			float wi = us_world_season_w(w, 3);
			float lk = us_sat(0.55f * us_world_season_w(w, 0) + 1.0f * us_world_season_w(w, 1) + 0.7f * us_world_season_w(w, 2)) *
				   (1.0f - 0.6f * wi);
			draw_belt(s, ctx, c, A, L, dens, lk);
		}
	}

	/* ---- the near ridge + its oak: black until a flash reveals them ---- */
	{
		float side = s->ridge_side;
		float Lg = 0.7f * s->flash * s->bolt_amp;
		/* light falls off away from where the stroke came down */
		float hx = s->hit_x;
		int iv0 = 0;
		uint8_t fm = US_MAT_EARTH;
		if (ctx->crisp) { /* a dark silhouette against the far fields until the sky lights it */
			float lv = 0.45f * Lg + 0.1f * s->heat_g;
			fm = lv > 0.12f ? US_MAT_EARTH : US_MAT_BG;
			iv0 = (int)(us_sat(lv > 0.12f ? 0.1f + lv : 0.0f) * 255.0f);
		}
		for (int px = 0; px < c->w; px++) {
			float u = (px + 0.5f) / c->s / A;
			int y0 = (int)ceilf(ridge_y(u, side) * c->s);
			for (int py = y0 < 0 ? 0 : y0; py < c->h; py++) {
				size_t i = (size_t)py * c->w + px;
				c->ink[i] = (uint8_t)iv0;
				c->mat[i] = fm;
			}
		}
		float pts[2 * 97];
		for (int i = 0; i <= 96; i++) {
			float u = i / 96.0f;
			pts[2 * i] = u * A;
			pts[2 * i + 1] = ridge_y(u, side);
		}
		for (int i = 0; i < 96; i++) {
			float x = pts[2 * i];
			float dx = x - hx;
			float L = Lg * (0.4f + 0.6f * expf(-dx * dx / 0.15f)) + 0.15f * s->heat_g;
			wline(c, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], 0.0016f, us_sat(0.2f + 0.8f * L), US_MAT_EARTH);
			/* wet grass on the crest, combed by the storm wind */
			if ((!ctx->crisp || (i & 1) == 0) && pts[2 * i + 1] < 0.95f)
				for (int q = 0; q < 3; q++) {
					float gx = x + (q + us_noise2(i * 1.3f, q * 2.1f)) * A / 96.0f / 3.0f;
					float gy = ridge_y(gx / A, side);
					float gh = 0.008f + 0.008f * (0.5f + 0.5f * us_noise2(gx * 9.0f, 3.3f));
					float lean = 0.006f + 0.01f * wind * 20.0f * (0.5f + 0.5f * us_noise2(gx * 3.0f - s->fd * 2.0f, 1.0f)) +
						     0.02f * gust_front(s, gx) + 0.004f * s->rip * sinf(s->fd * 11.0f + gx * 17.0f);
					wline(c, gx, gy, gx - lean, gy - gh, 0.001f, us_sat(0.1f + 0.75f * L), US_MAT_LEAF);
				}
		}
		/* hill coordinate -> x fraction (the ridge rises toward hc = 1) */
#define HCU(hc) (side > 0 ? (hc) : 1.0f - (hc))
		float tnow = (float)ctx->t;
		int crisp = ctx->crisp;
		float sp = us_world_season_w(w, 0), su = us_world_season_w(w, 1), au = us_world_season_w(w, 2);
		float wi = us_world_season_w(w, 3);
		float leafk = us_sat(0.55f * sp + 1.0f * su + 0.6f * au) * (1.0f - wi);
		float bloomk = us_sat(0.9f * sp + 0.6f * su) * (1.0f - wi);
		float lift = 0.8f + 0.5f * s->lumf;
		/* the crest: thickets of bramble and gorse, then the long tussocky sward in front of them */
		thickets(s, c, A, side, 0, dens, leafk, bloomk, Lg, lift);
		if (wi < 0.85f) {
			float Lc = 0.6f * Lg + 0.12f * s->heat_g;
			for (int row = 0; row < 2; row++)
				sward(s, c, A, side, 0.004f + 0.02f * row, 0, (0.02f + 0.012f * dens) * (1.0f - 0.5f * wi) * (1.0f + 0.4f * row),
				      (int)((60 + 50 * dens) * (1.0f - 0.2f * row)), wind, crisp ? 0.0f : 0.012f,
				      us_sat((crisp ? 0.34f : 0.32f + 0.06f * row) * lift + 0.7f * Lc));
		}
		/* a puddle in a hollow of the slope: it mirrors the bright gap on the horizon and every flash;
		 * hats ring it with rain ripples */
		{
			float pu = HCU(0.58f), px = pu * A, py = ridge_y(pu, side) + 0.06f;
			if (py > 0.975f)
				py = 0.975f;
			float rx = 0.1f, ry = 0.014f;
			float dxp = px - hx;
			float Lp = Lg * (0.5f + 0.5f * expf(-dxp * dxp / 0.15f)) + 0.2f * s->heat_g;
			float pv = 0.14f + 0.16f * s->lumf + 0.85f * Lp;
			int y0 = (int)floorf((py - ry) * c->s), y1 = (int)ceilf((py + ry) * c->s);
			for (int yy = y0 < 0 ? 0 : y0; yy < y1 && yy < c->h; yy++) {
				float dy = ((yy + 0.5f) / c->s - py) / ry;
				if (dy * dy >= 1.0f)
					continue;
				float hw = rx * sqrtf(1.0f - dy * dy) * (1.0f + 0.12f * us_noise2(dy * 3.0f, 4.0f));
				int x0 = (int)((px - hw) * c->s), x1 = (int)((px + hw) * c->s);
				for (int xx = x0 < 0 ? 0 : x0; xx <= x1 && xx < c->w; xx++) {
					/* the reflection: brighter toward the far edge, streaked along the surface */
					float sh = pv * (0.55f + 0.45f * (-dy)) * (0.8f + 0.2f * us_noise2(xx * 0.08f, yy * 0.9f));
					if (crisp)
						sh += (bayer4[(yy & 3) * 4 + (xx & 3)] * (1.0f / 16.0f) - 0.47f) * 0.12f;
					size_t i = (size_t)yy * c->w + xx;
					c->ink[i] = (uint8_t)(us_sat(sh) * 255.0f);
					c->mat[i] = Lp > 0.3f ? US_MAT_LIGHT : US_MAT_WATER;
				}
			}
			/* rain rings (hats) */
			if (a->hat_hit)
				for (int k = 0; k < 2; k++) {
					int j = s->nrip < 6 ? s->nrip++ : (int)(us_rand(r) * 6) % 6;
					s->rip_x[j] = px + us_randr(r, -0.7f, 0.7f) * rx;
					s->rip_y[j] = py + us_randr(r, -0.4f, 0.4f) * ry;
					s->rip_t[j] = 0.0f;
				}
			for (int j = 0; j < s->nrip;) {
				s->rip_t[j] += rdt;
				if (s->rip_t[j] > 0.5f) {
					s->rip_x[j] = s->rip_x[s->nrip - 1];
					s->rip_y[j] = s->rip_y[s->nrip - 1];
					s->rip_t[j] = s->rip_t[s->nrip - 1];
					s->nrip--;
					continue;
				}
				float f = s->rip_t[j] / 0.5f, rr = 0.004f + 0.022f * f;
				float rv = us_sat((0.75f - 0.6f * f) * (0.5f + 0.5f * s->glint) + 0.5f * Lp);
				float qx = s->rip_x[j], qy = s->rip_y[j];
				float pts[2 * 17];
				for (int q = 0; q <= 16; q++) {
					float an = q * US_TAU / 16.0f;
					pts[2 * q] = qx + cosf(an) * rr;
					pts[2 * q + 1] = qy + sinf(an) * rr * 0.22f;
				}
				us_polyline(c, pts, 17, crisp ? 0.003f : 0.001f, rv, US_MAT_WATER);
				j++;
			}
		}
		/* tufts of long grass on the slope, combed over by the wind; the gust front flattens them as it rolls by */
		{
			int nt = 18 + (int)(26.0f * dens);
			for (int k = 0; k < nt; k++) {
				uint32_t h = hash3(k, 7, 91);
				float hc = 0.42f + 0.62f * hf(h, 0);
				float u = HCU(hc);
				float top = ridge_y(u, side);
				float gy = top + 0.02f + (0.995f - top - 0.02f) * hf(h, 1);
				if (gy > 0.995f || gy < top + 0.015f)
					continue;
				{ /* not in the puddle */
					float pu = HCU(0.58f), ex = (u - pu) * A / 0.11f, ey = (gy - ridge_y(pu, side) - 0.06f) / 0.02f;
					if (ex * ex + ey * ey < 1.0f)
						continue;
				}
				float near = us_smooth(0.85f, 1.0f, gy);
				float sz = (0.026f + 0.022f * hf(h, 2)) * (0.7f + 0.7f * near);
				float x = u * A, dxp = x - hx;
				float Lt = Lg * (0.4f + 0.6f * expf(-dxp * dxp / 0.15f)) + 0.15f * s->heat_g;
				float bend = 0.25f + 9.0f * wind * (0.6f + 0.4f * us_noise2(x * 3.0f - s->fd * 1.6f, k * 0.3f)) +
					     1.4f * gust_front(s, x) + 0.3f * s->rip * sinf(s->fd * 10.0f + x * 15.0f);
				float gv = us_sat((crisp ? 0.3f : 0.32f) * lift + 0.8f * Lt);
				for (int b = 0; b < 6; b++) {
					float spread = (b - 2.5f) * 0.28f + 0.1f * us_noise2(k + b * 0.7f, 2.0f);
					float L0 = sz * (0.6f + 0.4f * hf(hash3(k, b, 92), 0));
					float ang = -US_PI * 0.5f + spread - bend * (0.35f + 0.1f * b);
					/* a blade: two segments, curving over at the tip */
					float mx = x + cosf(ang) * L0 * 0.55f, my = gy + sinf(ang) * L0 * 0.55f;
					float a2 = ang - 0.5f * bend;
					float ex = mx + cosf(a2) * L0 * 0.5f, ey = my + sinf(a2) * L0 * 0.5f;
					if (crisp) {
						us_line(c, x, gy, mx, my, 0.003f, gv, US_MAT_LEAF);
						us_line(c, mx, my, ex, ey, 0.002f, gv, US_MAT_LEAF);
					} else {
						wline(c, x, gy, mx, my, 0.0013f, gv, US_MAT_LEAF);
						wline(c, mx, my, ex, ey, 0.001f, gv * 0.85f, US_MAT_LEAF);
					}
				}
			}
		}
		draw_flowers(s, ctx, c, A, wind, Lg, dt);
		/* red deer sheltering near the oak (the slope's grass in front of them) */
		deer_step(s, a, A, dt, rdt);
		for (int k = 0; k < NDEER - (dens < 0.3f); k++) {
			float hx, hy;
			deer_pos(s, &s->deer[k], A, &hx, &hy);
			float dxh = hx - s->hit_x;
			draw_deer(s, c, &s->deer[k], A, tnow, Lg * (0.4f + 0.6f * expf(-dxh * dxh / 0.15f)) + 0.15f * s->heat_g + 0.3f * s->sf);
		}
		/* the oak on the crest, the scene's near anchor: a solid silhouette (it hides the clouds behind it),
		 * limbs that thrash a little in the gusts, lit when the lightning flashes */
		const float OS = 1.65f;
		float ou = HCU(0.8f);
		float ox = ou * A, oy = ridge_y(ou, side) + 0.006f;
		float dxo = ox - hx;
		float Lo = Lg * (0.45f + 0.55f * expf(-dxo * dxo / 0.15f)) + 0.2f * s->heat_g;
		tree_t *t = &s->oak;
		float sway = (0.4f + 30.0f * wind) * 0.012f;
		float push = -(0.075f * gust_front(s, ox) + 0.006f * s->rip * sinf(s->fd * 7.0f)); /* the gust front bends the crown downwind */
		float sx0[MAX_TSEG], sy0[MAX_TSEG], sx1[MAX_TSEG], sy1[MAX_TSEG];
		for (int k = 0; k < t->nseg; k++) {
			float h0 = -t->sy0[k], h1 = -t->sy1[k];
			float ws = sway * us_noise2(k * 0.2f, s->fd * 0.9f) + push;
			sx0[k] = ox + t->sx0[k] * OS + ws * h0 * 6.0f;
			sy0[k] = oy + t->sy0[k] * OS;
			sx1[k] = ox + t->sx1[k] * OS + ws * h1 * 6.0f;
			sy1[k] = oy + t->sy1[k] * OS;
		}
		/* silhouette first: limbs and (in leaf) the crown's mass, written over the sky */
		for (int k = 0; k < t->nseg; k++)
			stamp_thick(c, sx0[k], sy0[k], sx1[k], sy1[k], 0.0085f * t->sw[k] * OS * 0.75f + 0.0025f, 0.0f, US_MAT_BG);
		/* the crown: dark leafy lobes round every twig end (they hide the sky), lit along their tops below */
		float crR = (0.007f + 0.011f * leafk) * OS;
		if (leafk > 0.02f)
			for (int k = 0; k < t->nseg; k++)
				if (t->sw[k] <= 0.3f)
					fill_disc(c, sx1[k], sy1[k], crR * (0.8f + 0.4f * hf(hash3(k, 3, 9), 0)), crisp ? 0.2f : 0.02f, US_MAT_LEAF, 9.0f);
		for (int k = 0; k < t->nseg; k++) {
			float wd = 0.0085f * t->sw[k] * OS * 0.75f + 0.0012f;
			float v = us_sat((crisp ? 0.2f : 0.12f) + 0.85f * Lo);
			if (crisp)
				us_line(c, sx0[k], sy0[k], sx1[k], sy1[k], wd, v, US_MAT_STEM);
			else {
				/* Ink: two edge lines down each limb, the lit (sky) side brighter */
				float dx = sx1[k] - sx0[k], dy = sy1[k] - sy0[k], ln = sqrtf(dx * dx + dy * dy) + 1e-6f;
				float nx = -dy / ln * wd * 0.5f, ny = dx / ln * wd * 0.5f;
				wline(c, sx0[k] + nx, sy0[k] + ny, sx1[k] + nx, sy1[k] + ny, 0.0011f, v, US_MAT_STEM);
				wline(c, sx0[k] - nx, sy0[k] - ny, sx1[k] - nx, sy1[k] - ny, 0.0011f, v * 0.55f, US_MAT_STEM);
			}
		}
		if (leafk > 0.02f) {
			float rimv = us_sat((crisp ? 0.42f : 0.46f) * lift + 0.85f * Lo);
			float flick = 0.1f * s->glint + 0.02f;
			for (int k = 0; k < t->nseg; k++) {
				if (t->sw[k] > 0.3f)
					continue;
				enum { NS = 9 };
				float pl[2 * NS], rr = crR * (0.8f + 0.4f * hf(hash3(k, 3, 9), 0));
				for (int q = 0; q < NS; q++) {
					float an = US_PI * (1.1f + 0.8f * q / (NS - 1));
					float rk = rr * (1.0f + ((q & 1) ? 0.08f + flick * sinf(s->fd * 9.0f + q + k) : -0.03f));
					pl[2 * q] = sx1[k] + cosf(an) * rk;
					pl[2 * q + 1] = sy1[k] + sinf(an) * rk;
				}
				if (crisp)
					us_polyline(c, pl, NS, 0.003f, rimv, US_MAT_LEAF);
				else
					for (int q = 0; q + 1 < NS; q++)
						wline(c, pl[2 * q], pl[2 * q + 1], pl[2 * q + 2], pl[2 * q + 3], 0.001f, rimv, US_MAT_LEAF);
			}
		}
		/* its leaves follow the season: full in summer, thin and fiery in autumn, bare in winter;
		 * dark until a flash shows them (tossed by the gusts) */
		if (leafk > 0.02f)
			for (int k = 0; k < t->nseg; k++) {
				if (t->sw[k] > 0.3f)
					continue;
				uint32_t hh = (uint32_t)k * 2654435761u;
				int nl = 2 + (int)(leafk * 3.0f);
				for (int q = 0; q < nl; q++) {
					float hq = ((hh >> (q * 3)) & 255) / 255.0f;
					if (hq > leafk + 0.15f)
						continue;
					float f = 0.35f + 0.65f * (float)q / nl;
					float lx = us_lerp(sx0[k], sx1[k], f), ly = us_lerp(sy0[k], sy1[k], f);
					float toss = us_noise2(k * 0.7f + q, s->fd * (1.5f + 40.0f * wind)) - 6.0f * push;
					float la = -US_PI * 0.5f + (hq - 0.5f) * 3.0f + toss * (0.4f + 10.0f * wind);
					float ll = (0.009f + 0.007f * hq) * 1.25f;
					uint8_t lm = au > 0.5f ? (hq < 0.4f ? US_MAT_LIGHT : (hq < 0.75f ? US_MAT_BLOOM : US_MAT_EARTH)) : US_MAT_LEAF;
					float lv = us_sat((crisp ? 0.3f : 0.2f) * (0.7f + 0.3f * hq) + 0.8f * Lo * (0.7f + 0.3f * hq));
					float dx = cosf(la) * ll, dy = sinf(la) * ll, nx = -dy * 0.35f, ny = dx * 0.35f;
					if (crisp) {
						us_tri(c, lx, ly, lx + dx * 0.5f + nx, ly + dy * 0.5f + ny, lx + dx, ly + dy, lv, lm);
						us_tri(c, lx, ly, lx + dx * 0.5f - nx, ly + dy * 0.5f - ny, lx + dx, ly + dy, lv, lm);
					} else {
						wline(c, lx, ly, lx + dx * 0.5f + nx, ly + dy * 0.5f + ny, 0.001f, lv, lm);
						wline(c, lx + dx * 0.5f + nx, ly + dy * 0.5f + ny, lx + dx, ly + dy, 0.001f, lv, lm);
						wline(c, lx + dx, ly + dy, lx + dx * 0.5f - nx, ly + dy * 0.5f - ny, 0.001f, lv, lm);
						wline(c, lx + dx * 0.5f - nx, ly + dy * 0.5f - ny, lx, ly, 0.001f, lv, lm);
					}
				}
			}
		/* the nearest layer: rough grass and thickets along the bottom edge */
		if (wi < 0.85f)
			sward(s, c, A, side, -0.012f, 1, (0.03f + 0.02f * dens) * (1.0f - 0.5f * wi), (int)(50 + 40 * dens), wind,
			      crisp ? 0.2f : 0.006f, us_sat((crisp ? 0.42f : 0.36f) * lift + 0.5f * Lg));
		thickets(s, c, A, side, 1, dens, leafk, bloomk, Lg * 0.7f, lift);
#undef HCU
	}
	draw_birds(s, ctx, c, A, s->flash * s->bolt_amp + 0.1f * s->heat_g);
	draw_splashes(s, c, A, rdt);
}

const us_scene_vt us_scene_storm = {"storm", "Storm Front", 0.05f, create, destroy, frame};
