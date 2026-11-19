/* Understory scene: River — a winding river seen from above, drawn as thousands of fine streamlines.
 *
 * Particles are advected through a flow field built from:
 *   - the channel itself (follows the meandering centreline, fastest mid-stream, slow at the banks),
 *   - potential flow around a few stones (standing bow waves, a quiet wake),
 *   - point vortices (eddies) shed behind the stones — steadily in silence, in bursts on onsets,
 *   - a little curl noise so nothing is ever laminar.
 * The canvas trails turn each particle's motion into a short streak, so the picture is the flow.
 * Beyond the banks lies a wild floodplain of soft-edged patches (wet meadow, rough grass, sedge, marshy hollows)
 * full of tussocks and wildflowers, scrub clumps, copses of alder and willow, a reedy oxbow, red deer grazing, and slow cloud shadows drifting over
 * it all; it turns gold in autumn and white in winter. The banks are lush: mossy cushions along the lip,
 * fern rosettes, rush tussocks and reed beds leaning out over the water, riverside trees (crowns of domed leaf
 * clumps, lit from the upper left, casting their shadows on the stream) and weeping willows whose curtains
 * trail into the current. The focal point is a great old willow leaning out over the reach, its tips dragging
 * in the water; sand and shingle bars lie on the inside of each bend, and a raft of lily pads (a couple in
 * flower) floats in the slack water of the strongest inside bend.
 *
 * On the water: a duck and her ducklings paddling the slack edge, beds of water-crowfoot streaming in the
 * current, mayfly swarms dancing over the margins, and the rings of rising and leaping trout. A kingfisher
 * watches from a dead branch over the water (a snare can send it plunging in a crown of spray, back up with a
 * minnow); a grey heron fishes the shallows (a hard kick can be her strike; a run of snares and she lifts off
 * downstream on slow, broad wings, coming back later); dragonflies hawk the margins, hovering and darting.
 *
 * Under the streamlines the body of the water is shaded: dark in the deep channel (which swings to the outside
 * of each bend), lighter over the sandy shallows, under the cloud shadows, with broken foam along the margins.
 *
 * Audio (flowing: the drums feed the core flow springs, and everything moves on those):
 *        gust (kick + low end) -> a current front rolls down the reach, lifting the light in the body of the
 *        water, flaring the bow waves, and the willows, reeds, ferns and crowns lean downwind in a travelling
 *        wave; ripple (snare + mids) -> the leaves flutter, a patter of drops rings the water under the
 *        overhanging trees, the weed streams harder; shimmer (hats + air) -> sun glitter on the ripple crests
 *        and dragonfly wings; flow -> current speed, light. The hits themselves only spawn: a kick sends a surge
 *        downstream and sometimes a trout leaps; a snare brings a rise, startles the duck, can send the
 *        kingfisher diving and puts the heron on edge; a hat sends a dragonfly darting.
 *        level -> the water brightens (quiet passages sink to dark, glassy water); mids + level -> flow speed;
 *        bass -> meadow flowers open; low-mids + sub -> the weed streamers wave; each reed clump nods to its
 *        own mid band (the melody runs along the bank); highs -> more mayflies dancing faster and more rises;
 *        phrase swell -> the clouds thin and their shadows slide faster; stereo width -> the ducklings fan out.
 * World: reads water_level (width + speed at open, so a long storm elsewhere = swollen fast river),
 *        season (petals in spring, floating leaves in autumn, shelf ice + snow in winter), wind;
 *        writes a little moisture.
 */
#include "../core/us_scene.h"
#include "../core/us_math.h"
#include <stdlib.h>
#include <string.h>

#define NX 160         /* channel samples across the width */
#define MAX_P 2800     /* streamline particles */
#define MAX_ROCKS 6
#define MAX_VORT 56
#define MAX_FLOAT 24   /* leaves / petals */
#define MAX_REEDS 52 /* reed clumps */
#define MAX_TUFTS 220
#define ROCK_V 24
#define MAX_SURGE 10
#define MAX_FOAM 360
#define MAX_GLINT 72
#define MAX_FISH 4
#define MAX_TREES 16
#define NLOBE 18  /* domed leaf clumps in one tree crown */
#define MAX_PAD 16 /* lily pads in the slack water of an inside bend */
#define MAX_COL 10 /* field columns per bank (between hedgerows) */
#define NBAND 3    /* fields stacked back from the river in each column */
#define MAX_DEER 14
#define MAX_RING 72 /* rise rings, leap splashes, snare slaps and the patter of drops */
#define MAX_GLIT 160 /* hat glitter: sun flashing off ripple crests for a frame or three */
#define MAX_FLY 26  /* mayflies dancing over the water */
#define NDUCK 5     /* a duck and her ducklings */
#define DHIST 96    /* the duck's wake history the ducklings follow */
#define MAX_WEED 7  /* beds of water-crowfoot streaming in the current */
#define NDRAG 4    /* dragonflies */
#define D0 0.05f   /* the riverside strip (towpath, reeds) before the fields start */
#define DFAR 0.8f
#define GX 48 /* coarse noise grid (curl wobble + speed texture), sampled bilinearly */
#define GY 27
#define FWN 128 /* fish outline width sampled over l in [-1, 1]: a per-pixel powf was a hot spot */

typedef struct {
	float u, y;   /* u = x / aspect */
	float pu, py; /* previous position */
	float age, life;
} prt_t;

typedef struct {
	float u, s, r; /* along (0..1), lateral (-1..1), radius */
	float shape[ROCK_V];
	float shed_t;
	float sign;
} rock_t;

typedef struct {
	float x, y, g, core, life, age;
} vort_t;

typedef struct {
	float u, y, rot, vr, size, life;
	float dx_, dy_, dr_; /* where it was drawn last frame */
	uint8_t kind; /* 0 leaf, 1 petal */
} flt_t;

typedef struct {
	float u, side, off, len, ph, lean;
	float nod, bavg; /* eased response to this clump's own mid band, and that band's slow average */
} reed_t;

typedef struct {
	float u, y, age, life, r1, v;
	uint8_t kind; /* 0 a rise (a trout sipping a fly), 1 a leap splash, 2 a slap (snare): a crown of spray,
		       * 3 a drop shaken off the leaves */
	float ph;
} ring_t;

typedef struct {
	float u, s, len, ph;
	int n;
} weed_t;

typedef struct {
	float u, y, sz;
} tuft_t;

typedef struct {
	float x, amp, grow; /* a pulse of faster water travelling downstream; grow eases it in */
} surge_t;

typedef struct {
	float u, y, pu, py, life, decay;
} foam_t;

typedef struct {
	float u, y, age, life, sz;
} glint_t;

typedef struct {
	float u, y, age, life, v, sz;
	float dx_, dy_, dr_; /* where it was drawn last frame */
} glit_t;

typedef struct {
	float u, s;         /* position: along (0..1), lateral (-1..1) */
	float hu, hs;       /* station the fish holds against the current */
	float len, ph, dart, hd;
	float gone, gt; /* 1 just after a leap: the shadow is out of the water (eased toward gt) */
} fish_t;

typedef struct {
	float x, y, r, h; /* centre offset, radius and height of the dome, in units of the crown radius */
} lobe_t;

typedef struct {
	float u, side, off, r, ph;
	lobe_t lb[NLOBE];
	int nl;
} tree_t;

typedef struct {
	float u, lat, r, notch, ph; /* along the river, |lateral| on the inside bank, radius, notch angle */
	int side, flower;
} pad_t;

/* a stretch of floodplain seen from above: a flowery wet meadow or rough grass where the deer graze.
 * Bounded by the scrub lines either side and by band edges back from the river. */
enum { F_MEADOW, F_ROUGH };
typedef struct {
	uint8_t kind, edge; /* edge: its far boundary is 0 open, 1 a line of scrub */
	float ang, sp, ph, ca, sa, tone;
} field_t;

typedef struct {
	int side, col, band;
	float p, q, hd, ph, step;
	float flee; /* startled by a big hit, eases off */
	float sz;   /* hinds and calves */
} deer_t;

typedef struct {
	us_rng rng;
	us_rng crng; /* the animals' own random stream */
	int inited;
	/* countryside, per bank (0 = far bank / top, 1 = near bank / bottom) */
	int ncol[2];
	float hx[2][MAX_COL + 1], hlean[2][MAX_COL + 1], hgap[2][MAX_COL + 1];
	uint8_t hk[2][MAX_COL + 1]; /* 1: this boundary is a hedgerow */
	float bd[2][MAX_COL][NBAND + 1][2]; /* band edges: d at the left / right hedge */
	field_t fd[2][MAX_COL][NBAND];
	deer_t de[MAX_DEER];
	int nde;
	float shade_t;
	/* coarse per-frame grids: cloud shadow + crop gusts over the land */
#define LGW 40
#define LGH 24
	float lshade[LGW * LGH], lgust[LGW * LGH];
	/* the wild floodplain: a coarse noise map of its patches (wet meadow / rough grass / sedge and the darker
	 * marshy hollows), in screen space, built once per aspect */
#define PGW 128
#define PGH 72
	float pg_m[PGW * PGH], pg_h[PGW * PGH], pg_A;
	/* an oxbow: an old loop of the river cut off on the floodplain, a crescent of still water (ellipse ring) */
	float ox_x, ox_y, ox_ax, ox_ay, ox_a0, ox_a1, ox_w;
	int ox_on;
	/* crisp land fill cache (fields are static; refreshed a few columns per frame) */
	uint8_t *lc_ink, *lc_mat;
	uint8_t *wf; /* the water body as drawn last frame, so it can dim faster than the trails */
	float *wcol; /* per-column fill parameters */
	int wf_w, wf_h;
	int lc_w, lc_h, lc_phase;
	surge_t sg[MAX_SURGE];
	int nsg;
	float sgx[NX]; /* surge profile along the river, rebuilt per frame */
	foam_t fm[MAX_FOAM];
	int nfm;
	glint_t gl[MAX_GLINT];
	int ngl;
	fish_t fish[MAX_FISH];
	tree_t tree[MAX_TREES];
	float foam_acc, glint_acc;
	float seed_off;
	prt_t p[MAX_P];
	int np;
	rock_t rk[MAX_ROCKS];
	int nrocks;
	vort_t vt[MAX_VORT];
	int nv;
	flt_t fl[MAX_FLOAT];
	int nf;
	reed_t rd[MAX_REEDS];
	tuft_t tf[MAX_TUFTS];
	/* per-frame channel cache */
	float cy[NX], hw[NX], sl[NX], hb[NX]; /* hb: floodplain terraces (slow) */
	float cv[NX]; /* curvature of the centreline: its sign says which bank is the inside of the bend */
	float wl_u; /* the great willow, along the river */
	pad_t pad[MAX_PAD];
	int npad;
	float *cz; /* canopy scratch: height, shade, cover, shadow mask per pixel of the crown's box */
	int cz_n;
	float bank_w;
	float A;
	float gcx[GX * GY], gcy[GX * GY], gmod[GX * GY], gn[GX * GY];
	/* smoothed drivers */
	float width, speed, swell_env, wind_t, flow_t, ice;
	float rock_x[MAX_ROCKS], rock_y[MAX_ROCKS];
	float fwt[FWN + 1];
	/* life on and over the water */
	ring_t rg[MAX_RING];
	int nrg;
	float rise_acc, leap_cd, startle_cd;
	float flyv[MAX_FLY];
	weed_t wd[MAX_WEED];
	float weed_t_, weed_amp;
	float dk_u, dk_s, dk_dir, dk_hist_t, dk_spread;
	float dkh[DHIST][2]; /* (u, s) of the mother, newest at dkh_i */
	int dkh_i;
	float sun; /* how far the phrase swell has thinned the clouds */
	float kglow, lvl_env, flap; /* kick light in the water body, eased loudness, the duck's startled flap */
	glit_t gt[MAX_GLIT];
	int ngt;
	float hi_env, lm_env; /* eased highs (mayflies) and low-mids + sub (weed) */
	/* the flow, per frame: gust lean (rolls down the reach, see gust_at), ripple flutter, the music clock, the
	 * eased gust / ripple / shimmer (0..1 above idle) and the wind's direction over the map */
	float bow, rat, drift, gu, gk, gslow, ri, shm, wdx, wdy;
	float drip_acc, glit_acc, startle; /* drops off the leaves (ripple), glitter (shimmer), the duck's fright */
	/* a kingfisher on a dead branch reaching out over the water from one bankside tree */
	int kf_tree, kf_mode; /* 0 perched, 1 diving, 2 under, 3 back to the branch, 4 away (roosting) */
	float kf_x, kf_y, kf_ang, kf_R, kf_t, kf_tx, kf_ty, kf_fish, kf_bob, kf_look, kf_look_t, kf_cd, kf_beat, kf_hd;
	/* a grey heron fishing the shallows; it lifts off on big wings when the snares pile up */
	int hn_mode; /* 0 standing, 1 flying off, 2 away, 3 flying in */
	float hn_px, hn_py, hn_pa; /* where she stands and faces, held between steps */
	int hn_pin;
	float hn_scd; /* strike cooldown */
	float hn_u, hn_side, hn_hd, hn_neck, hn_strike, hn_t, hn_x0, hn_y0, hn_x1, hn_y1, hn_step, hn_cd, hn_alarm, hn_gulp;
	/* dragonflies hawking over the margins: hover, dart, hover */
	float dr_x[NDRAG], dr_y[NDRAG], dr_x0[NDRAG], dr_y0[NDRAG], dr_tx[NDRAG], dr_ty[NDRAG], dr_hd[NDRAG], dr_t[NDRAG],
		dr_dart[NDRAG], dr_glint[NDRAG];
	uint8_t dr_on[NDRAG];
	/* where the moving animals were drawn last frame (wiped like the floaters, so they fly instead of smear) */
	float wp_x[8], wp_y[8], wp_r[8];
	uint8_t wp_m[8];
	int nwp;
} st_t;

static float fish_w(float l);
static float hsh(float a, float b);

static void *create(uint32_t seed)
{
	st_t *s = calloc(1, sizeof(*s));
	us_rng_seed(&s->rng, seed ^ 0x72697672u);
	us_rng_seed(&s->crng, seed ^ 0x6c696665u);
	s->seed_off = us_rand(&s->rng) * 100.0f;
	return s;
}

static void destroy(void *p)
{
	st_t *st = p;
	free(st->lc_ink);
	free(st->lc_mat);
	free(st->wf);
	free(st->wcol);
	free(st->cz);
	free(st);
}

/* ---- fast hairlines ------------------------------------------------------
 * Ink canvases: Xiaolin-Wu style 1px anti-aliased line (two pixels per step, no sqrt) — the core
 * us_line is a general AA thick-line rasteriser and is ~5x the cost for the thousands of fine
 * strokes this scene draws. Crisp canvases: the core's Bresenham path. */
/* us_put, inlined: the hairlines below call it tens of thousands of times a frame */
static inline void put1(us_canvas *c, int x, int y, float v, uint8_t mat)
{
	if ((unsigned)x >= (unsigned)c->w || (unsigned)y >= (unsigned)c->h)
		return;
	int iv = (int)(v * 255.0f + 0.5f);
	if (iv <= 0)
		return;
	if (iv > 255)
		iv = 255;
	size_t i = (size_t)y * c->w + x;
	int old = c->ink[i];
	if (c->blend == US_BLEND_ADD) {
		int n = old + iv;
		c->ink[i] = (uint8_t)(n > 255 ? 255 : n);
		if (iv * 2 >= old)
			c->mat[i] = mat;
	} else if (iv > old) {
		c->ink[i] = (uint8_t)iv;
		c->mat[i] = mat;
	}
}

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
	/* keep perceived brightness of diagonals close to axis-aligned lines */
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
			put1(c, j, i, e * (1.0f - f), mat);
			put1(c, j + 1, i, e * f, mat);
		} else {
			put1(c, i, j, e * (1.0f - f), mat);
			put1(c, i, j + 1, e * f, mat);
		}
	}
}

static void hpoly(us_canvas *c, const float *xy, int n, float v, uint8_t mat)
{
	for (int i = 0; i + 1 < n; i++)
		hl(c, xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], v, mat);
}

/* ---- channel ------------------------------------------------------------ */

static float center_at(const st_t *st, float x, float t)
{
	float so = st->seed_off;
	return 0.5f + 0.13f * sinf(1.75f * x + so) + 0.075f * us_noise2(x * 0.85f + so, t * 0.006f) +
	       0.02f * us_noise2(x * 2.7f, so + 3.0f);
}

static void build_channel(st_t *st, float A, float t)
{
	st->A = A;
	for (int i = 0; i < NX; i++) {
		float x = A * i / (NX - 1);
		st->cy[i] = center_at(st, x, t);
		float nz = 1.0f + 0.16f * us_noise2(x * 1.9f, st->seed_off + 9.0f);
		st->hw[i] = st->width * nz;
		st->hb[i] = st->bank_w * nz;
	}
	for (int i = 0; i < NX; i++) {
		int a = i > 0 ? i - 1 : 0, b = i < NX - 1 ? i + 1 : NX - 1;
		st->sl[i] = (st->cy[b] - st->cy[a]) / (A * (b - a) / (NX - 1));
	}
	/* curvature, smoothed: > 0 bends the inside toward the top bank (y down), < 0 toward the bottom */
	float tmp[NX], dx = A / (NX - 1);
	for (int i = 0; i < NX; i++) {
		int a = i > 1 ? i - 2 : 0, b = i < NX - 2 ? i + 2 : NX - 1, m = (a + b) / 2;
		float hh = dx * (b - a) * 0.5f;
		tmp[i] = (st->cy[b] - 2.0f * st->cy[m] + st->cy[a]) / (hh * hh);
	}
	for (int i = 0; i < NX; i++) {
		float sm = 0;
		int n = 0;
		for (int k = i - 4; k <= i + 4; k++)
			if (k >= 0 && k < NX) {
				sm += tmp[k];
				n++;
			}
		st->cv[i] = -sm / n; /* y grows downward: flip so + means the inside is the top bank */
	}
}

/* how much the bank on `side` (-1 top, +1 bottom) is the inside of a bend at x: slack water, a sandbar */
static float inside_at(const st_t *st, float x, float side)
{
	float f = us_clampf(x / st->A, 0, 1) * (NX - 1.001f);
	int i = (int)f;
	float cv = us_lerp(st->cv[i], st->cv[i + 1], f - i);
	return us_smooth(0.05f, 0.35f, -side * cv);
}

/* sample channel at x: centre, half-width, slope */
static void chan(const st_t *st, float x, float *c, float *h, float *s)
{
	float f = x / st->A * (NX - 1);
	if (f < 0)
		f = 0;
	if (f > NX - 1.001f)
		f = NX - 1.001f;
	int i = (int)f;
	float t = f - i;
	*c = us_lerp(st->cy[i], st->cy[i + 1], t);
	*h = us_lerp(st->hw[i], st->hw[i + 1], t);
	*s = us_lerp(st->sl[i], st->sl[i + 1], t);
}

static float surge_at(const st_t *st, float x)
{
	float f = us_clampf(x / st->A, 0, 1) * (NX - 1.001f);
	int i = (int)f;
	return us_lerp(st->sgx[i], st->sgx[i + 1], f - i);
}

static void build_grid(st_t *st, float A, float t)
{
	float nf = 3.2f, tt = st->flow_t * 0.35f;
	for (int j = 0; j < GY; j++)
		for (int i = 0; i < GX; i++) {
			float x = A * i / (GX - 1), y = (float)j / (GY - 1);
			int k = j * GX + i;
			st->gn[k] = us_noise3(x * nf, y * nf, tt);
			st->gmod[k] = us_noise2(x * 2.5f - t * 0.25f, y * 2.5f);
		}
	/* curl of the noise by central differences on the grid itself (one noise per node, not three) */
	float ix = (GX - 1) / A, iy = (float)(GY - 1);
	for (int j = 0; j < GY; j++)
		for (int i = 0; i < GX; i++) {
			int i0 = i > 0 ? i - 1 : i, i1 = i < GX - 1 ? i + 1 : i;
			int j0 = j > 0 ? j - 1 : j, j1 = j < GY - 1 ? j + 1 : j;
			int k = j * GX + i;
			st->gcx[k] = (st->gn[j1 * GX + i] - st->gn[j0 * GX + i]) * iy / (j1 - j0);
			st->gcy[k] = -(st->gn[j * GX + i1] - st->gn[j * GX + i0]) * ix / (i1 - i0);
		}
}

static void grid_sample(const st_t *st, float x, float y, float *cx, float *cy, float *md)
{
	float fx = us_clampf(x / st->A, 0, 1) * (GX - 1.001f), fy = us_clampf(y, 0, 1) * (GY - 1.001f);
	int i = (int)fx, j = (int)fy;
	float tx = fx - i, ty = fy - j;
	int k = j * GX + i;
	float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
	*cx = st->gcx[k] * w00 + st->gcx[k + 1] * w10 + st->gcx[k + GX] * w01 + st->gcx[k + GX + 1] * w11;
	*cy = st->gcy[k] * w00 + st->gcy[k + 1] * w10 + st->gcy[k + GX] * w01 + st->gcy[k + GX + 1] * w11;
	*md = st->gmod[k] * w00 + st->gmod[k + 1] * w10 + st->gmod[k + GX] * w01 + st->gmod[k + GX + 1] * w11;
}

/* flow velocity at (x, y) in normalized units / s */
static void flow(const st_t *st, float x, float y, float t, float *vx, float *vy, float *foam)
{
	float c, h, s;
	chan(st, x, &c, &h, &s);
	float lat = (y - c) / h;
	float inv = 1.0f / sqrtf(1.0f + s * s);
	float dx = inv, dy = s * inv;
	float prof = us_sat(1.0f - 0.8f * lat * lat);
	float cx, cyv, md;
	grid_sample(st, x, y, &cx, &cyv, &md);
	float U = st->speed * (0.2f + 0.8f * prof) * (0.85f + 0.3f * md);
	float ux = dx * U, uy = dy * U;
	/* the curl wobble: the ripple sets the whole surface trembling into little whorls */
	float wob = 0.006f * (0.4f + st->speed * 3.0f) * (1.0f + 2.6f * st->ri);
	ux += cx * wob;
	uy += cyv * wob;
	*foam = 0;
	/* stones: potential flow around a cylinder in the local flow direction */
	for (int k = 0; k < st->nrocks; k++) {
		float rx = x - st->rock_x[k], ry = y - st->rock_y[k];
		float R = st->rk[k].r;
		float r2 = rx * rx + ry * ry;
		if (r2 > 25.0f * R * R)
			continue;
		if (r2 < R * R * 0.9f)
			r2 = R * R * 0.9f;
		/* rotate into flow frame */
		float zx = rx * dx + ry * dy, zy = -rx * dy + ry * dx;
		/* 1 - R^2 / z^2 */
		float zr2 = zx * zx - zy * zy, zi2 = 2 * zx * zy;
		float d2 = r2 * r2;
		float qx = 1.0f - R * R * zr2 / d2, qy = R * R * zi2 / d2;
		/* velocity = conj(U q) in rotated frame */
		float wx = U * qx, wy = -U * qy;
		float fade = us_smooth(25.0f * R * R, 6.0f * R * R, r2);
		float bx = dx * wx - dy * wy, by = dy * wx + dx * wy;
		ux = us_lerp(ux, bx + (ux - dx * U), fade);
		uy = us_lerp(uy, by + (uy - dy * U), fade);
		*foam += us_smooth(4.0f * R * R, R * R, r2);
	}
	/* eddies */
	for (int k = 0; k < st->nv; k++) {
		const vort_t *v = &st->vt[k];
		float rx = x - v->x, ry = y - v->y;
		float r2 = rx * rx + ry * ry + 1e-6f;
		float c2 = v->core * v->core;
		if (r2 > 30.0f * c2)
			continue;
		float env = us_sat(v->age / 0.4f) * us_sat((v->life - v->age) / 1.5f);
		float f = v->g * env / (US_TAU * r2) * (1.0f - expf(-r2 / c2));
		ux += -ry * f;
		uy += rx * f;
		*foam += env * expf(-r2 / (2.0f * c2)) * 0.6f;
	}
	/* keep off the banks */
	if (lat > 0.85f)
		uy -= (lat - 0.85f) * 0.6f * h * 4.0f;
	else if (lat < -0.85f)
		uy -= (lat + 0.85f) * 0.6f * h * 4.0f;
	*vx = ux;
	*vy = uy;
}

static void respawn(st_t *st, prt_t *q, float edge)
{
	us_rng *r = &st->rng;
	float x = us_rand(r) * st->A;
	if (edge > 0 && us_rand(r) < edge)
		x = us_rand(r) * 0.05f * st->A;
	float c, h, s;
	chan(st, x, &c, &h, &s);
	float lim = 0.97f - 0.3f * st->ice;
	float lat = us_randr(r, -lim, lim);
	q->u = x / st->A;
	q->y = c + lat * h;
	q->pu = q->u;
	q->py = q->y;
	q->age = 0;
	q->life = us_randr(r, 1.5f, 5.0f);
	for (int k = 0; k < st->nrocks; k++) {
		float dx = x - st->rock_x[k], dy = q->y - st->rock_y[k];
		if (dx * dx + dy * dy < st->rk[k].r * st->rk[k].r * 1.2f)
			q->life = 0.01f;
	}
}

static void init_scene(st_t *st, const us_ctx *ctx)
{
	us_rng *r = &st->rng;
	us_world *w = ctx->w;
	st->width = 0.085f + 0.13f * w->water_level;
	st->bank_w = st->width + 0.03f;
	st->speed = 0.06f + 0.1f * w->water_level;
	st->ice = us_smooth(0.55f, 0.95f, us_world_winter(w));
	build_channel(st, ctx->aspect, ctx->t);
	build_grid(st, ctx->aspect, ctx->t);
	st->nrocks = 0;
	for (int k = 0; k < MAX_ROCKS; k++) {
		rock_t *rk = &st->rk[k];
		/* golden-ratio spacing: however many stones the density shows, they spread along the river */
		float gu = 0.18f + 0.618034f * k;
		rk->u = 0.06f + 0.86f * (gu - floorf(gu)) + us_randr(r, -0.03f, 0.03f);
		rk->s = us_randr(r, -0.55f, 0.55f);
		rk->r = us_randr(r, 0.012f, 0.03f);
		/* smooth pebble outline: a couple of low harmonics */
		float a2 = us_randr(r, 0.05f, 0.16f), p2 = us_rand(r) * US_TAU;
		float a3 = us_randr(r, 0.02f, 0.08f), p3 = us_rand(r) * US_TAU;
		for (int v = 0; v < ROCK_V; v++) {
			float th = US_TAU * v / ROCK_V;
			rk->shape[v] = 1.0f + a2 * cosf(2 * th + p2) + a3 * cosf(3 * th + p3);
		}
		rk->shed_t = us_rand(r) * 3.0f;
		rk->sign = us_rand(r) < 0.5f ? -1.0f : 1.0f;
	}
	for (int i = 0; i < MAX_REEDS; i++) {
		reed_t *d = &st->rd[i];
		d->u = (i + us_rand(r)) / MAX_REEDS;
		d->side = us_rand(r) < 0.5f ? 1.0f : -1.0f;
		d->off = us_randr(r, 0.0f, 0.012f);
		d->len = us_randr(r, 0.022f, 0.05f);
		d->ph = us_rand(r) * 20.0f;
		d->lean = us_randr(r, -0.5f, 0.5f);
	}
	for (int i = 0; i < MAX_TUFTS; i++) {
		st->tf[i].u = us_rand(r);
		st->tf[i].y = us_rand(r);
		st->tf[i].sz = us_randr(r, 0.4f, 1.0f);
	}
	for (int i = 0; i < MAX_FISH; i++) {
		fish_t *f = &st->fish[i];
		f->hu = f->u = (i + us_randr(r, 0.2f, 0.8f)) / MAX_FISH;
		f->hs = f->s = us_randr(r, -0.45f, 0.45f);
		f->len = us_randr(r, 0.065f, 0.095f);
		f->ph = us_rand(r) * US_TAU;
		f->hd = 0;
	}
	/* the great willow: the focal point, a little downstream of the middle of the reach */
	st->wl_u = us_randr(r, 0.56f, 0.66f);
	for (int k = 0; k < MAX_ROCKS; k++) /* no stone right under its curtain */
		if (fabsf(st->rk[k].u - st->wl_u) < 0.05f)
			st->rk[k].u += st->rk[k].u < st->wl_u ? -0.05f : 0.05f;
	for (int i = 0; i < MAX_TREES; i++) {
		tree_t *tr = &st->tree[i];
		/* alternate banks, spread along the river; every other riverside tree stands with a neighbour,
		 * so the banks carry clumps and open stretches rather than a row */
		float gu = 0.41f + 0.618034f * (i / 2 * 2);
		tr->u = gu - floorf(gu);
		tr->side = ((i / 2) & 1) ? 1.0f : -1.0f;
		int far = (i % 8) == 5 || (i % 8) == 7; /* a few stand back in the fields */
		if (i & 1)
			tr->u += us_randr(r, 0.035f, 0.06f) * (i & 2 ? 1.0f : -1.0f);
		if (fabsf(tr->u - st->wl_u) < 0.07f && !far) /* leave the willow room */
			tr->u += tr->u < st->wl_u ? -0.06f : 0.06f;
		tr->off = far ? us_randr(r, 0.1f, 0.42f) : us_randr(r, -0.028f, 0.0f);
		tr->r = far ? us_randr(r, 0.035f, 0.055f) : us_randr(r, 0.045f, 0.075f) * ((i & 1) ? 0.8f : 1.0f);
		tr->ph = us_rand(r) * 20.0f;
		/* the crown: a high central dome, a ring of big clumps around it, then small clumps along the rim
		 * (a leafy, broken edge) and a few on top */
		lobe_t *L = tr->lb;
		int n = 0;
		L[n++] = (lobe_t){us_randr(r, -0.1f, 0.1f), us_randr(r, -0.1f, 0.1f), us_randr(r, 0.4f, 0.5f), 0.45f};
		int ring = 5 + (int)(us_rand(r) * 3.0f);
		float a0 = us_rand(r) * US_TAU;
		for (int k = 0; k < ring && n < NLOBE; k++) {
			float th = a0 + US_TAU * (k + us_randr(r, -0.25f, 0.25f)) / ring;
			float lr = us_randr(r, 0.28f, 0.4f), dd = us_randr(r, 0.78f, 0.92f) - lr;
			L[n++] = (lobe_t){cosf(th) * dd, sinf(th) * dd, lr, us_randr(r, 0.1f, 0.32f)};
		}
		int rim = 7;
		for (int k = 0; k < rim && n < NLOBE - 2; k++) {
			float th = a0 + US_TAU * (k + us_randr(r, 0.2f, 0.8f)) / rim;
			float lr = us_randr(r, 0.13f, 0.2f), dd = us_randr(r, 0.88f, 1.02f) - lr;
			L[n++] = (lobe_t){cosf(th) * dd, sinf(th) * dd, lr, us_randr(r, 0.1f, 0.28f)};
		}
		while (n < NLOBE) {
			float th = us_rand(r) * US_TAU, dd = us_randr(r, 0.2f, 0.42f);
			L[n++] = (lobe_t){cosf(th) * dd, sinf(th) * dd, us_randr(r, 0.18f, 0.26f), us_randr(r, 0.38f, 0.52f)};
		}
		tr->nl = n;
	}
	/* lily pads: a raft or two in the slack water of the strongest inside bends */
	st->npad = 0;
	for (int g = 0; g < 2; g++) {
		float best = -1.0f, bu = 0.0f;
		for (int i = NX / 7; i < NX - NX / 7; i++) {
			float u = (float)i / (NX - 1);
			if (fabsf(u - st->wl_u) < 0.08f || (g && fabsf(u - st->pad[0].u) < 0.25f))
				continue;
			if (fabsf(st->cv[i]) > best) {
				best = fabsf(st->cv[i]);
				bu = u;
			}
		}
		int side = st->cv[(int)(bu * (NX - 1))] > 0 ? -1 : 1;
		int n = g ? 5 : 8;
		for (int k = 0; k < n && st->npad < MAX_PAD; k++) {
			pad_t *pd = &st->pad[st->npad++];
			pd->u = bu + us_randn(r) * 0.03f;
			pd->side = side;
			pd->lat = us_randr(r, 0.62f, 0.9f);
			pd->r = us_randr(r, 0.011f, 0.017f) * (k < 2 ? 1.2f : 1.0f);
			pd->notch = us_rand(r) * US_TAU;
			pd->ph = us_rand(r) * US_TAU;
			pd->flower = k == 1 || k == 4;
		}
	}
	/* countryside: hedgerows run back from the river, splitting each bank into columns of fields */
	float A0 = ctx->aspect;
	for (int sd = 0; sd < 2; sd++) {
		float x = -us_randr(r, 0.02f, 0.2f);
		int n = 0;
		while (n <= MAX_COL) {
			st->hx[sd][n] = x;
			st->hlean[sd][n] = us_randr(r, -0.18f, 0.18f);
			st->hgap[sd][n] = us_randr(r, 0.08f, 0.5f);
			st->hk[sd][n] = hsh(n * 5.7f + sd, st->seed_off) > 0.5f; /* about half the boundaries are hedged */
			n++;
			if (x > A0 + 0.05f)
				break;
			x += us_randr(r, 0.22f, 0.38f);
		}
		st->ncol[sd] = n - 1;
		for (int k = 0; k < st->ncol[sd]; k++) {
			float b1 = us_randr(r, 0.14f, 0.24f), b2 = b1 + us_randr(r, 0.13f, 0.21f);
			float t1 = us_randr(r, -0.05f, 0.05f), t2 = us_randr(r, -0.05f, 0.05f);
			st->bd[sd][k][0][0] = st->bd[sd][k][0][1] = D0;
			st->bd[sd][k][1][0] = b1 - t1;
			st->bd[sd][k][1][1] = b1 + t1;
			st->bd[sd][k][2][0] = b2 - t2;
			st->bd[sd][k][2][1] = b2 + t2;
			st->bd[sd][k][3][0] = st->bd[sd][k][3][1] = DFAR;
			for (int b = 0; b < NBAND; b++) {
				field_t *f = &st->fd[sd][k][b];
				float u = us_rand(r);
				f->kind = u < 0.55f ? F_MEADOW : F_ROUGH;
				/* rows mostly along or across the field, sometimes on the slant */
				float ar = us_rand(r);
				f->ang = ar < 0.4f ? 0.0f : ar < 0.75f ? US_PI * 0.5f : us_randr(r, -0.9f, 0.9f);
				f->ang += us_randr(r, -0.12f, 0.12f);
				f->ca = cosf(f->ang);
				f->sa = sinf(f->ang);
				f->sp = us_randr(r, 0.85f, 1.2f);
				f->ph = us_rand(r) * 50.0f;
				f->tone = us_randr(r, 0.78f, 1.25f);
				u = us_rand(r);
				/* most just run into each other; some are divided by a line of scrub */
				f->edge = u < 0.3f ? 1 : 0;
			}
		}
	}
	/* a small herd of red deer in each stretch of rough grass near the river */
	st->nde = 0;
	for (int sd = 0; sd < 2; sd++)
		for (int k = 0; k < st->ncol[sd]; k++)
			for (int b = 0; b < 2; b++) {
				if (st->fd[sd][k][b].kind != F_ROUGH)
					continue;
				int n = 3 + (int)(us_rand(r) * 4.0f);
				float cp = us_randr(r, 0.3f, 0.7f), cq = us_randr(r, 0.3f, 0.7f);
				for (int i = 0; i < n && st->nde < MAX_DEER; i++) {
					deer_t *q = &st->de[st->nde++];
					q->side = sd;
					q->col = k;
					q->band = b;
					q->p = us_clampf(cp + us_randn(r) * 0.12f, 0.1f, 0.9f);
					q->q = us_clampf(cq + us_randn(r) * 0.15f, 0.12f, 0.88f);
					q->hd = us_rand(r) * US_TAU;
					q->ph = us_rand(r) * 30.0f;
					q->step = 0;
					q->sz = i == 0 ? 1.15f : us_randr(r, 0.7f, 1.0f);
				}
			}
	for (int i = 0; i < MAX_WEED; i++) {
		weed_t *wb = &st->wd[i];
		float gu = 0.07f + 0.618034f * i;
		wb->u = 0.03f + 0.9f * (gu - floorf(gu));
		wb->s = us_randr(r, -0.55f, 0.45f);
		wb->len = us_randr(r, 0.05f, 0.09f);
		wb->ph = us_rand(r) * US_TAU;
		wb->n = 3 + (int)(us_rand(r) * 3.0f);
	}
	st->dk_u = us_randr(r, 0.3f, 0.7f);
	st->dk_s = us_rand(r) < 0.5f ? -0.62f : 0.62f;
	st->dk_dir = -1.0f;
	for (int k = 0; k < DHIST; k++) { /* a wake already trailing downstream of her */
		st->dkh[(DHIST - k) % DHIST][0] = st->dk_u + 0.0015f * k;
		st->dkh[(DHIST - k) % DHIST][1] = st->dk_s;
	}
	for (int i = 0; i <= FWN; i++)
		st->fwt[i] = fish_w(fminf(-1.0f + 2.0f * i / FWN, 0.999f)); /* sin(pi) < 0 at the snout: powf NaN */
	st->np = 0;
	/* the kingfisher's tree: the biggest bankside crown among the first few (always drawn), clear of the willow */
	st->kf_tree = 0;
	{
		float best = -1.0f;
		for (int i = 0; i < 5; i++) {
			const tree_t *tr = &st->tree[i];
			if (tr->off > 0.05f || fabsf(tr->u - st->wl_u) < 0.1f || tr->u < 0.08f || tr->u > 0.92f)
				continue;
			if (tr->r > best) {
				best = tr->r;
				st->kf_tree = i;
			}
		}
	}
	st->kf_cd = 3.0f;
	/* the heron's first spot, and her heading (hashed from the seed: the scene's random stream stays as it was) */
	st->hn_u = 0.15f + 0.7f * hsh(st->seed_off, 1.0f);
	st->hn_side = hsh(st->seed_off, 2.0f) < 0.5f ? -1.0f : 1.0f;
	st->hn_hd = hsh(st->seed_off, 3.0f) - 0.5f;
	st->hn_step = 3.0f + 5.0f * hsh(st->seed_off, 4.0f);
	st->hn_cd = 20.0f;
	st->inited = 1;
}

/* closed blob outline for a stone */
static void draw_rock(us_canvas *c, int crisp, const rock_t *rk, float x, float y, float v, float shrink)
{
	float pts[2 * (ROCK_V + 1)];
	for (int i = 0; i <= ROCK_V; i++) {
		int j = i % ROCK_V;
		float a = US_TAU * j / ROCK_V;
		float rr = rk->r * rk->shape[j] * shrink;
		pts[2 * i] = x + cosf(a) * rr * 1.15f;
		pts[2 * i + 1] = y + sinf(a) * rr;
	}
	if (crisp) {
		for (int i = 0; i < ROCK_V; i++)
			us_tri(c, x, y, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], v * 0.45f, US_MAT_EARTH);
		us_polyline(c, pts, ROCK_V + 1, 0.0015f, v, US_MAT_EARTH);
	} else {
		hpoly(c, pts, ROCK_V + 1, v, US_MAT_EARTH);
	}
}

/* wipe last frame's drawing of a floating thing (only its own material, so the streamlines beneath
 * survive) — floaters then glide cleanly instead of smearing into chevron chains under the trails */
static void wipe_disc(us_canvas *c, float x, float y, float r, uint8_t mat)
{
	int x0 = (int)floorf((x - r) * c->s), x1 = (int)ceilf((x + r) * c->s);
	int y0 = (int)floorf((y - r) * c->s), y1 = (int)ceilf((y + r) * c->s);
	float r2 = r * r * c->s * c->s;
	for (int j = y0 < 0 ? 0 : y0; j <= y1 && j < c->h; j++)
		for (int i = x0 < 0 ? 0 : x0; i <= x1 && i < c->w; i++) {
			float dx = i + 0.5f - x * c->s, dy = j + 0.5f - y * c->s;
			size_t o = (size_t)j * c->w + i;
			if (dx * dx + dy * dy <= r2 && c->mat[o] == mat) {
				c->ink[o] = 0;
				c->mat[o] = US_MAT_WATER; /* else the ink bloom would relight it in the floater's colour */
			}
		}
}

static const uint8_t flt_mat[3] = {US_MAT_ACCENT, US_MAT_BLOOM, US_MAT_ACCENT};

static void leaf_shape(us_canvas *c, int crisp, float cx, float cy, float ang, float len, float wid, float v, uint8_t mat)
{
	float dx = cosf(ang), dy = sinf(ang);
	float tx = cx + dx * len, ty = cy + dy * len;
	float bx = cx - dx * len, by = cy - dy * len;
	float nx = -dy * wid, ny = dx * wid;
	us_tri(c, bx, by, cx + nx, cy + ny, tx, ty, crisp ? v : v * 0.55f, mat);
	us_tri(c, bx, by, cx - nx, cy - ny, tx, ty, crisp ? v : v * 0.55f, mat);
	if (!crisp) {
		float pts[] = {bx, by, cx + nx, cy + ny, tx, ty, cx - nx, cy - ny, bx, by};
		hpoly(c, pts, 5, v, mat);
	}
}

/* fish body half-width at axial position l (-1 tail .. +1 snout), in units of body length */
static float fish_w(float l)
{
	if (l > -0.62f) {
		float q = (l + 0.62f) / 1.62f; /* 0 at the tail root .. 1 at the snout */
		float w = 0.15f * powf(sinf(US_PI * (0.08f + 0.92f * q)), 0.7f) * (0.35f + 0.65f * us_smooth(0.0f, 0.45f, q));
		if (l > 0.18f && l < 0.42f) /* pectoral fins, swept back */
			w += 0.14f * (0.42f - l) / 0.24f;
		if (l > -0.42f && l < -0.26f) /* pelvic fins */
			w += 0.06f * (-0.26f - l) / 0.16f;
		return w;
	}
	return 0.02f + 0.11f * us_smooth(-0.62f, -1.0f, l); /* tail fin flares out */
}

static inline float fish_wt(const float *tab, float l)
{
	float f = (l + 1.0f) * (0.5f * FWN);
	int i = (int)f;
	if (i >= FWN)
		i = FWN - 1;
	return us_lerp(tab[i], tab[i + 1], f - i);
}

/* a trout seen from above, as a shadow carved out of the water lines (plus a faint rim in ink) */
static void fish_draw(us_canvas *c, const float *ftab, float x, float y, float ang, float L, float wag, float vis)
{
	float ax = cosf(ang), ay = sinf(ang);
	float R = L * 0.62f;
	int x0 = (int)floorf((x - R) * c->s), x1 = (int)ceilf((x + R) * c->s);
	int y0 = (int)floorf((y - R) * c->s), y1 = (int)ceilf((y + R) * c->s);
	float keep = c->crisp ? 0.0f : 0.1f;
	keep = us_lerp(1.0f, keep, vis);
	float inv = 1.0f / c->s;
	for (int j = y0 < 0 ? 0 : y0; j <= y1 && j < c->h; j++)
		for (int i = x0 < 0 ? 0 : x0; i <= x1 && i < c->w; i++) {
			float px = (i + 0.5f) * inv - x, py = (j + 0.5f) * inv - y;
			float l = (px * ax + py * ay) / (L * 0.5f);
			if (l < -1.0f || l > 1.0f)
				continue;
			float d = (-px * ay + py * ax) / L;
			d -= wag * (1.0f - l) * (1.0f - l) * 0.05f; /* the tail sweeps */
			float hw = fish_wt(ftab, l);
			/* forked tail */
			if (fabsf(d) > hw || (l < -0.9f && fabsf(d) < 0.05f * us_smooth(-0.88f, -1.0f, l)))
				continue;
			size_t o = (size_t)j * c->w + i;
			c->ink[o] = (uint8_t)(c->ink[o] * keep);
		}
	if (!c->crisp) {
		float pl[2 * 42], pr[2 * 42];
		for (int k = 0; k <= 40; k++) {
			float l = 1.0f - 2.0f * k / 40.0f;
			float hw = fish_wt(ftab, l) * L;
			float sp = wag * (1.0f - l) * (1.0f - l) * 0.05f * L;
			float cxp = x + ax * l * L * 0.5f - ay * sp, cyp = y + ay * l * L * 0.5f + ax * sp;
			pl[2 * k] = cxp - ay * hw;
			pl[2 * k + 1] = cyp + ax * hw;
			pr[2 * k] = cxp + ay * hw;
			pr[2 * k + 1] = cyp - ax * hw;
		}
		hpoly(c, pl, 41, 0.38f * vis, US_MAT_STEM);
		hpoly(c, pr, 41, 0.38f * vis, US_MAT_STEM);
	}
}

/* zero the ink inside a lobed crown (so the water does not show through the canopy) */
/* atan2 in [-pi, pi], ~0.01 rad accurate: plenty for picking a lobe */
/* hairline arc (cheap: a few Wu segments) */
static void harc(us_canvas *c, float x, float y, float r, float a0, float a1, float v, uint8_t mat)
{
	int n = 2 + (int)(r * c->s * fabsf(a1 - a0) / 4.0f);
	if (n > 32)
		n = 32;
	float px = x + cosf(a0) * r, py = y + sinf(a0) * r;
	for (int i = 1; i <= n; i++) {
		float a = a0 + (a1 - a0) * i / n;
		float qx = x + cosf(a) * r, qy = y + sinf(a) * r;
		hl(c, px, py, qx, qy, v, mat);
		px = qx;
		py = qy;
	}
}

/* darken the canvas inside a disc (keep = what remains): shade under a floating thing */
static void carve_crown(us_canvas *c, float x, float y, float R, float keep)
{
	float r2 = R * R, inv = 1.0f / c->s;
	int y0 = (int)floorf((y - R) * c->s), y1 = (int)ceilf((y + R) * c->s);
	int k8 = (int)(keep * 256.0f);
	for (int j = y0 < 0 ? 0 : y0; j <= y1 && j < c->h; j++) {
		float dy = (j + 0.5f) * inv - y, dy2 = dy * dy;
		if (dy2 > r2)
			continue;
		float ho = sqrtf(r2 - dy2);
		int i0 = (int)ceilf((x - ho) * c->s - 0.5f), i1 = (int)floorf((x + ho) * c->s - 0.5f);
		if (i0 < 0)
			i0 = 0;
		if (i1 > c->w - 1)
			i1 = c->w - 1;
		uint8_t *row = c->ink + (size_t)j * c->w;
		if (k8 == 0 && i1 >= i0)
			memset(row + i0, 0, (size_t)(i1 - i0 + 1));
		else
			for (int i = i0; i <= i1; i++)
				row[i] = (uint8_t)((row[i] * k8) >> 8);
	}
}

/* foliage seen from above: a cluster of overlapping domed clumps. Each pixel shows the highest clump over
 * it, lit from the upper left, so every clump has a bright shoulder and a shaded underside and the low ones
 * sit in the shade of the high ones; the whole crown first casts its shadow down and to the right (skeep:
 * what the shadow leaves of whatever is under it). Lobes in units of R around (x, y); wob nudges the high
 * clumps with the wind. Overwrites what is under it (alpha: how solid). */
static float dome_z[256], dome_n[256];
static int dome_ready;

/* leaf bunches: a tiling texture of overlapping little domes (a jittered cell pattern) that breaks every
 * clump into bunches of leaves: it raises their tops, notches the rim between them and shades the crevices,
 * so a crown reads as foliage seen from above rather than as smooth balls. Gradients light each bunch. */
#define LTN 64
static float leaf_t[LTN * LTN], leaf_gx[LTN * LTN], leaf_gy[LTN * LTN];
static int leaf_ready;

static void leaf_init(void)
{
	float px[160], py[160], pr[160], pk[160];
	int np = 0;
	uint32_t h = 0x9e3779b9u;
	for (int cy = 0; cy < 8; cy++)
		for (int cx = 0; cx < 8; cx++)
			for (int k = 0; k < 2 && np < 160; k++) {
				float f[4];
				for (int q = 0; q < 4; q++) {
					h ^= h << 13;
					h ^= h >> 17;
					h ^= h << 5;
					f[q] = (h & 0xffff) / 65536.0f;
				}
				if (k == 1 && f[3] < 0.45f)
					continue;
				px[np] = (cx + f[0]) * 8.0f;
				py[np] = (cy + f[1]) * 8.0f;
				pr[np] = 4.2f + 2.6f * f[2];
				pk[np] = 0.65f + 0.35f * f[3];
				np++;
			}
	for (int j = 0; j < LTN; j++)
		for (int i = 0; i < LTN; i++) {
			float best = 0.0f;
			for (int q = 0; q < np; q++) {
				float dx = fabsf(i + 0.5f - px[q]), dy = fabsf(j + 0.5f - py[q]);
				if (dx > LTN * 0.5f)
					dx = LTN - dx;
				if (dy > LTN * 0.5f)
					dy = LTN - dy;
				float b = 1.0f - (dx * dx + dy * dy) / (pr[q] * pr[q]);
				if (b > 0) {
					float z = sqrtf(b) * pk[q];
					if (z > best)
						best = z;
				}
			}
			leaf_t[j * LTN + i] = best;
		}
	for (int j = 0; j < LTN; j++)
		for (int i = 0; i < LTN; i++) {
			int ip = (i + 1) & (LTN - 1), im = (i - 1) & (LTN - 1), jp = (j + 1) & (LTN - 1), jm = (j - 1) & (LTN - 1);
			leaf_gx[j * LTN + i] = 0.5f * (leaf_t[j * LTN + ip] - leaf_t[j * LTN + im]);
			leaf_gy[j * LTN + i] = 0.5f * (leaf_t[jp * LTN + i] - leaf_t[jm * LTN + i]);
		}
	leaf_ready = 1;
}

static void canopy(us_canvas *c, st_t *st, const lobe_t *lb, int n, float x, float y, float R, float wx, float wy, float v,
		   float alpha, uint8_t mat, float sx, float sy, float skeep)
{
	float s = c->s, inv = 1.0f / s;
	float lx[NLOBE], ly[NLOBE], lr[NLOBE], lh[NLOBE];
	if (n > NLOBE)
		n = NLOBE;
	float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f, hmin = 1e9f, hmax = -1e9f;
	for (int k = 0; k < n; k++) {
		lx[k] = x + (lb[k].x + wx * lb[k].h) * R;
		ly[k] = y + (lb[k].y + wy * lb[k].h) * R;
		lr[k] = lb[k].r * R;
		lh[k] = lb[k].h * R;
		float re = lr[k] * 1.14f; /* leaf bunches stand out past the clump's rim */
		bx0 = fminf(bx0, lx[k] - re);
		by0 = fminf(by0, ly[k] - re);
		bx1 = fmaxf(bx1, lx[k] + re + (skeep < 1.0f ? sx : 0));
		by1 = fmaxf(by1, ly[k] + re + (skeep < 1.0f ? sy : 0));
		hmin = fminf(hmin, lh[k]);
		hmax = fmaxf(hmax, lh[k]);
	}
	int i0 = (int)floorf(bx0 * s) - 1, j0 = (int)floorf(by0 * s) - 1, i1 = (int)ceilf(bx1 * s) + 1, j1 = (int)ceilf(by1 * s) + 1;
	if (i0 < 0) i0 = 0;
	if (j0 < 0) j0 = 0;
	if (i1 > c->w - 1) i1 = c->w - 1;
	if (j1 > c->h - 1) j1 = c->h - 1;
	if (i1 < i0 || j1 < j0)
		return;
	int bw = i1 - i0 + 1, bh = j1 - j0 + 1, N = bw * bh;
	if (N > st->cz_n) {
		float *nz = realloc(st->cz, sizeof(float) * 4 * (size_t)N);
		if (!nz)
			return;
		st->cz = nz;
		st->cz_n = N;
	}
	float *zb = st->cz, *sh = zb + N, *cov = sh + N, *msk = cov + N;
	for (int k = 0; k < N; k++) {
		zb[k] = -1e9f;
		cov[k] = 0;
		msk[k] = 0;
	}
	if (!dome_ready) {
		for (int q = 0; q < 256; q++) {
			float z = sqrtf(fmaxf(0.0f, 1.0f - (q + 0.5f) / 255.0f));
			dome_z[q] = q == 255 ? 0.0f : z;
			/* normal (x, y, 1.6 z) / |.|, with x^2 + y^2 = q: the domes are flattened a little */
			dome_n[q] = 1.0f / sqrtf((q + 0.5f) / 255.0f + 2.56f * dome_z[q] * dome_z[q]);
		}
		dome_ready = 1;
	}
	if (!leaf_ready)
		leaf_init();
	float hr = 1.0f / fmaxf(hmax - hmin, 1e-4f);
	int crisp = c->crisp;
	/* texels per unit: a bunch is ~10 texels across, ~a fifth of the crown radius (coarser on the pixel grid) */
	float lsc = (crisp ? 26.0f : 46.0f) / fmaxf(R, 1e-3f);
	if (lsc * inv < 0.35f) /* never finer than ~3 px a bunch */
		lsc = 0.35f * s;
	for (int k = 0; k < n; k++) {
		float r = lr[k], r2 = r * r, ir = 1.0f / r, re = r * 1.14f + inv;
		/* the shadow of this clump */
		if (skeep < 1.0f && lb[k].r > 0.22f) { /* the big clumps make the silhouette of the shadow */
			float cx = lx[k] + sx, cy = ly[k] + sy;
			int a0 = (int)floorf((cx - r) * s) - i0, a1 = (int)ceilf((cx + r) * s) - i0;
			int b0 = (int)floorf((cy - r) * s) - j0, b1 = (int)ceilf((cy + r) * s) - j0;
			for (int j = b0 < 0 ? 0 : b0; j <= b1 && j < bh; j++) {
				float dy = (j + j0 + 0.5f) * inv - cy;
				for (int i = a0 < 0 ? 0 : a0; i <= a1 && i < bw; i++) {
					float dx = (i + i0 + 0.5f) * inv - cx;
					if (dx * dx + dy * dy < r2)
						msk[j * bw + i] = 1.0f;
				}
			}
		}
		float ao = 0.62f + 0.38f * (lh[k] - hmin) * hr; /* the low clumps sit in the shade of the high */
		float re2 = re * re, ir2 = ir * ir;
		float toff = k * 13.7f + lb[k].r * 91.0f; /* each clump its own patch of the leaf texture */
		/* pinned to where the clump sits at rest, in whole pixels: as the wind sways the clumps the bunches
		 * stay put under them instead of shimmering */
		float lpx = floorf((x + lb[k].x * R) * s + 0.5f), lpy = floorf((y + lb[k].y * R) * s + 0.5f), tsc = lsc * inv;
		int a0 = (int)floorf((lx[k] - re) * s) - i0, a1 = (int)ceilf((lx[k] + re) * s) - i0;
		int b0 = (int)floorf((ly[k] - re) * s) - j0, b1 = (int)ceilf((ly[k] + re) * s) - j0;
		for (int j = b0 < 0 ? 0 : b0; j <= b1 && j < bh; j++) {
			float dy = (j + j0 + 0.5f) * inv - ly[k];
			int tj = ((int)floorf((j + j0 - lpy) * tsc + toff * 0.7f)) & (LTN - 1);
			for (int i = a0 < 0 ? 0 : a0; i <= a1 && i < bw; i++) {
				float dx = (i + i0 + 0.5f) * inv - lx[k];
				float d2 = dx * dx + dy * dy;
				if (d2 > re2)
					continue;
				int ti = tj * LTN + (((int)floorf((i + i0 - lpx) * tsc + toff)) & (LTN - 1));
				float tq = leaf_t[ti];
				/* the rim follows the bunches: proud where a bunch sits, notched between them */
				float rf = crisp ? 0.9f + 0.17f * tq : 0.8f + 0.34f * tq, qe = d2 * ir2 / (rf * rf);
				if (qe >= 1.0f && crisp)
					continue;
				float cv = 1.0f;
				if (qe > 0.8f) { /* only the rim needs a distance */
					if (!crisp) {
						cv = us_sat((1.0f - sqrtf(qe)) * r * rf * s + 0.5f);
						if (cv <= 0)
							continue;
					}
				}
				int o = j * bw + i;
				if (cv > cov[o])
					cov[o] = cv;
				/* dome height and normal from a table over (d / r)^2, the bunch standing proud of it */
				int qi = qe < 1.0f ? (int)(qe * 255.0f) : 255;
				float hz = lh[k] + r * (dome_z[qi] + 0.16f * tq);
				if (hz > zb[o]) {
					zb[o] = hz;
					float nl = dome_n[qi];
					float df = us_sat(0.25f + 0.75f * ((-0.5f * dx - 0.62f * dy) * ir * nl + 0.96f * dome_z[qi] * nl));
					/* each bunch lit on its upper left, its lower right in shade, dark crevices between */
					float tl = (-0.5f * leaf_gx[ti] - 0.62f * leaf_gy[ti]) * 4.0f;
					float bl = crisp ? us_clampf(0.84f + 0.16f * tq + 0.25f * tl, 0.75f, 1.08f)
							 : us_clampf(0.42f + 0.58f * tq + tl, 0.2f, 1.25f);
					sh[o] = (0.14f + 0.86f * df * df) * ao * bl;
					if (crisp && sh[o] < 0.3f) /* the pixel palette: a lone bunch on the shaded rim, never a black hole */
						sh[o] = 0.3f;
				}
			}
		}
	}
	int k8 = (int)(skeep * 256.0f);
	for (int j = 0; j < bh; j++) {
		uint8_t *ink = c->ink + (size_t)(j + j0) * c->w + i0, *mt = c->mat + (size_t)(j + j0) * c->w + i0;
		for (int i = 0; i < bw; i++) {
			int o = j * bw + i;
			if (msk[o] > 0) {
				int sv = (ink[i] * k8) >> 8;
				if (crisp && sv < 34) /* the pixel palette: shade a step down, never to the ground colour */
					sv = ink[i] < 34 ? ink[i] : 34;
				ink[i] = (uint8_t)sv;
			}
			float a = cov[o] * alpha;
			if (a <= 0.0f)
				continue;
			float val = v * sh[o];
			if (!crisp) { /* leaf grain: a fixed speckle, brighter on the lit side */
				uint32_t hh = (uint32_t)(i + i0) * 0x9E3779B1u ^ (uint32_t)(j + j0) * 0x85EBCA77u;
				hh ^= hh >> 13;
				hh *= 0x5bd1e995u;
				hh ^= hh >> 15;
				val *= 0.8f + 0.4f * (float)(hh & 255) / 255.0f;
			}
			float nv = val * 255.0f;
			if (crisp) {
				if (a >= 0.5f) {
					ink[i] = (uint8_t)(nv > 255 ? 255 : nv);
					mt[i] = mat;
				}
			} else {
				float o2 = ink[i] + (nv - ink[i]) * a;
				ink[i] = (uint8_t)(o2 > 255 ? 255 : o2 < 0 ? 0 : o2 + 0.5f);
				if (a > 0.4f)
					mt[i] = mat;
			}
		}
	}
}

/* ---- countryside ---------------------------------------------------------
 * Fields live in (x, d) space: d = distance back from the floodplain edge, so the patchwork follows the
 * river's meander the way real field boundaries follow a valley. A field is the quad between two
 * hedgerows and two band edges; (p, q) in [0,1]^2 are its local coordinates. */

static float hsh(float a, float b)
{
	uint32_t h = (uint32_t)(int32_t)(a * 1013.0f) * 0x9E3779B1u ^ (uint32_t)(int32_t)(b * 917.0f) * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return (h >> 8) * (1.0f / 16777216.0f);
}

static void bank_at(const st_t *st, float x, float *cc, float *hb)
{
	float f = us_clampf(x / st->A, 0, 1) * (NX - 1.001f);
	int i = (int)f;
	float t = f - i;
	*cc = us_lerp(st->cy[i], st->cy[i + 1], t);
	*hb = us_lerp(st->hb[i], st->hb[i + 1], t);
}

static void land_xy(const st_t *st, int sd, float x, float d, float *ox, float *oy)
{
	float cc, hb;
	bank_at(st, x, &cc, &hb);
	*ox = x;
	*oy = cc + (sd ? 1.0f : -1.0f) * (hb + d);
}

static void fgeo(const st_t *st, int sd, int k, int b, float p, float q, float *x, float *y)
{
	const float(*e)[2] = st->bd[sd][k];
	float da = us_lerp(e[b][0], e[b][1], p), db = us_lerp(e[b + 1][0], e[b + 1][1], p);
	float d = us_lerp(da, db, q);
	float xl = st->hx[sd][k] + st->hlean[sd][k] * d, xr = st->hx[sd][k + 1] + st->hlean[sd][k + 1] * d;
	land_xy(st, sd, us_lerp(xl, xr, p), d, x, y);
}

/* slow cloud shadows drifting over the land, and gusts running through the crops: coarse grids rebuilt
 * once per frame, sampled bilinearly (hundreds of noise calls instead of thousands) */
static void build_land_grids(st_t *st)
{
	for (int j = 0; j < LGH; j++)
		for (int i = 0; i < LGW; i++) {
			float x = st->A * i / (LGW - 1), y = (float)j / (LGH - 1);
			float n = us_noise2(x * 1.1f - st->shade_t, y * 1.5f + st->seed_off);
			/* the phrase swell thins the cloud: at the height of a phrase the sun breaks through */
			float c0 = -0.08f + 0.36f * st->sun;
			st->lshade[j * LGW + i] = 1.0f - 0.5f * us_smooth(c0, c0 + 0.45f, n);
			st->lgust[j * LGW + i] = us_noise2(x * 3.5f - st->wind_t * 0.8f, y * 3.5f);
		}
}

static float lgrid(const st_t *st, const float *g, float x, float y)
{
	float fx = us_clampf(x / st->A, 0, 1) * (LGW - 1.001f), fy = us_clampf(y, 0, 1) * (LGH - 1.001f);
	int i = (int)fx, j = (int)fy;
	float tx = fx - i, ty = fy - j;
	const float *q = g + j * LGW + i;
	return us_lerp(us_lerp(q[0], q[1], tx), us_lerp(q[LGW], q[LGW + 1], tx), ty);
}

static float shade_at(const st_t *st, float x, float y) { return lgrid(st, st->lshade, x, y); }


/* the gust lean at x: a front that rolls down the reach with the music clock, so the plants bow in a
 * travelling wave rather than all at once (as in the meadow) */
static float gust_at(const st_t *st, float x)
{
	return st->bow * (0.55f + 0.45f * sinf(x * 5.0f - st->drift * 4.0f));
}

/* an overwriting disc, one span per row (darker than what is behind it: the MAX blend can only brighten) */
static void fill_disc(us_canvas *c, float x, float y, float r, float v, uint8_t mat)
{
	int iv = (int)(us_sat(v) * 255.0f + 0.5f);
	float rr = r * c->s, cx = x * c->s, cy = y * c->s;
	if (!(rr > 0) || rr > 4096)
		return;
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

static void fill_poly(us_canvas *c, const float *xy, int n, float v, uint8_t mat);
static void patch_at(const st_t *st, float x, float y, float *pm, float *ph);
static float oxbow_at(const st_t *st, float x, float y);
static float ox_rad(const st_t *st, float an);

/* a clump of scrub from above (sallow, bramble, alder buckthorn): overlapping rounded masses, dark, each with
 * a scalloped lit rim on its upper left; it leans with the gust as the front rolls by */
static void scrub(us_canvas *c, const st_t *st, float x, float y, float R, float hj, float fill, float rim, uint8_t m)
{
	int nb = 3 + (int)(3.0f * hj);
	float cx[6], cy[6], cr[6];
	float g = gust_at(st, x) * 0.5f;
	for (int b = 0; b < nb; b++) {
		float hb = hsh(b * 1.9f, hj * 50.0f), hb2 = hsh(b * 3.3f, hj * 31.0f);
		float th = hj * 40.0f + b * 2.4f;
		float dd = b == 0 ? 0.0f : R * (0.45f + 0.35f * hb);
		cr[b] = R * (b == 0 ? 0.7f : 0.38f + 0.25f * hb2);
		float lean = g * R * (b == 0 ? 0.6f : 1.0f);
		cx[b] = x + cosf(th) * dd + st->wdx * lean;
		cy[b] = y + sinf(th) * dd * 0.85f + st->wdy * lean;
	}
	if (c->crisp) {
		for (int b = 0; b < nb; b++)
			us_disc(c, cx[b], cy[b], cr[b], fill, m);
		for (int b = 0; b < nb; b++)
			us_disc(c, cx[b] - cr[b] * 0.3f, cy[b] - cr[b] * 0.3f, cr[b] * 0.45f, rim, m);
		return;
	}
	for (int b = 0; b < nb; b++)
		fill_disc(c, cx[b], cy[b], cr[b], fill, m);
	float flick = 0.1f * st->shm;
	for (int b = 0; b < nb; b++) {
		enum { NSC = 11 };
		float pl[2 * NSC];
		for (int k = 0; k < NSC; k++) { /* the upper-left rim, scalloped into leaves that flicker with the shimmer */
			float an = US_PI * (0.8f + 0.95f * k / (NSC - 1));
			float rk = cr[b] * (1.0f + ((k & 1) ? 0.08f + flick * sinf(st->drift * 6.0f + k + b * 2.0f) : -0.03f));
			pl[2 * k] = cx[b] + cosf(an) * rk;
			pl[2 * k + 1] = cy[b] + sinf(an) * rk;
		}
		hpoly(c, pl, NSC, rim, m);
	}
}

static void draw_land(us_canvas *c, st_t *st, const us_ctx *ctx, float wind, float bloom)
{
	const us_world *w = ctx->w;
	int crisp = ctx->crisp;
	float dens = ctx->p->density, t = (float)ctx->t;
	float winter = us_world_winter(w), autumn = us_world_season_w(w, 2), spring = us_world_season_w(w, 0),
	      summer = us_world_season_w(w, 1);
	float snow = us_smooth(0.5f, 0.85f, winter);
	uint8_t hedge_m = snow > 0.5f ? US_MAT_STEM : US_MAT_LEAF;
	float lush = 1.0f - 0.5f * snow;
	uint8_t tm = snow > 0.5f ? US_MAT_STEM : autumn > 0.6f ? US_MAT_EARTH : US_MAT_LEAF;

	/* the floodplain's growth, scattered by hash over the land and chosen by the patch it falls in: tussocks
	 * everywhere (thickest in the sedge and rough grass), flowers in the wet meadow, scrub clumps, copses of
	 * alder and willow, and reeds round the oxbow. All of it leans with the gust front as it rolls by. */
	float tv = (crisp ? 0.4f : 0.27f) * (1.0f - 0.6f * snow);
	if (snow < 0.8f) {
		int nt = (int)((crisp ? 220.0f : 320.0f) + (crisp ? 440.0f : 620.0f) * dens);
		for (int i = 0; i < nt; i++) {
			float hx = hsh(i * 1.13f, st->seed_off + 5.1f), hy = hsh(i * 0.91f, 8.3f), hz = hsh(i * 2.3f, 1.9f);
			float x = hx * st->A, y = hy, cc, hb;
			bank_at(st, x, &cc, &hb);
			if (fabsf(y - cc) < hb + 0.012f || oxbow_at(st, x, y) > -0.004f)
				continue;
			float pm, ph;
			patch_at(st, x, y, &pm, &ph);
			if (hz > 0.45f + 0.5f * us_sat(pm + 0.3f) + 0.3f * us_sat(-pm)) /* thinner in the open meadow */
				continue;
			float sh = shade_at(st, x, y);
			float r = (0.0026f + 0.0032f * hz) * (1.0f + 0.5f * us_sat(pm));
			float g = gust_at(st, x) * 2.2f + 0.25f * wind * lgrid(st, st->lgust, x, y);
			float lx = st->wdx * g * r * 2.0f, ly = st->wdy * g * r * 2.0f;
			uint8_t m = ph > 0.3f ? US_MAT_LEAF : tm;
			if (crisp) {
				us_put(c, (int)((x + lx * 0.5f) * c->s), (int)((y + ly * 0.5f) * c->s), (pm > 0.15f ? 0.5f : tv) * sh, m);
				continue;
			}
			fill_disc(c, x, y, r, 0.03f * sh, m);
			int nbl = pm > 0.15f ? 6 : 4; /* sedge: a fuller fan */
			for (int q = 0; q < nbl; q++) {
				float an = hz * 9.0f + q * (US_TAU / nbl);
				float L = r * (1.3f + 0.3f * (q & 3));
				hl(c, x, y, x + cosf(an) * L + lx, y + sinf(an) * L * 0.8f + ly, tv * sh * (0.7f + 0.3f * hx), m);
			}
		}
		/* the wet meadow's flowers: buttercups, campion, ox-eye daisies, meadowsweet; the bass opens them */
		float fl = (1.0f - snow) * (0.4f + 0.6f * (spring + summer));
		int nf = (int)((400.0f + 900.0f * dens) * fl);
		for (int i = 0; i < nf; i++) {
			float hx = hsh(i * 1.71f, st->seed_off + 2.2f), hy = hsh(i * 1.31f, 4.1f), hk = hsh(i * 0.7f, 6.6f);
			float x = hx * st->A, y = hy, cc, hb;
			bank_at(st, x, &cc, &hb);
			if (fabsf(y - cc) < hb + 0.006f || oxbow_at(st, x, y) > -0.003f)
				continue;
			float pm, ph;
			patch_at(st, x, y, &pm, &ph);
			if (pm < -0.15f || ph > 0.3f) /* not in the rough grass or the hollows */
				continue;
			uint8_t fm = hk < 0.35f ? US_MAT_LIGHT : hk < 0.65f ? US_MAT_BLOOM : US_MAT_ACCENT;
			float sh = shade_at(st, x, y);
			float rr = (0.0011f + 0.0013f * hy) * (0.8f + 0.5f * bloom);
			float v = (0.36f + 0.26f * hx) * sh * (0.75f + 0.25f * bloom);
			float g = gust_at(st, x) * 0.004f;
			if (crisp) {
				if ((i & 1) == 0)
					us_put(c, (int)(x * c->s), (int)(y * c->s), 0.62f + 0.3f * hx, fm);
			} else
				us_point(c, x + st->wdx * g, y + st->wdy * g, rr, v, fm);
		}
		/* clumps of scrub (sallow, bramble, alder buckthorn), most at the edges of the hollows */
		uint8_t sm = autumn > 0.6f ? US_MAT_EARTH : US_MAT_LEAF;
		int nsc = (int)(26 + 60 * dens), placed = 0;
		for (int i = 0; i < 260 && placed < nsc; i++) {
			float hx = hsh(i * 2.71f, st->seed_off + 13.0f), hy = hsh(i * 1.61f, 21.0f), hj = hsh(i * 0.53f, 3.3f);
			float x = hx * st->A, y = hy, cc, hb;
			bank_at(st, x, &cc, &hb);
			if (fabsf(y - cc) < hb + 0.03f || oxbow_at(st, x, y) > -0.01f)
				continue;
			float pm, ph;
			patch_at(st, x, y, &pm, &ph);
			if (fabsf(ph - 0.2f) > 0.28f && pm > -0.1f) /* by the hollows or out in the rough */
				continue;
			placed++;
			float sh = shade_at(st, x, y);
			float R = (0.009f + 0.012f * hj) * (1.0f - 0.3f * snow);
			scrub(c, st, x, y, R, hj, crisp ? 0.42f * sh : 0.035f * sh, (crisp ? 0.58f : 0.42f) * sh * lush, sm);
		}
		/* reeds fringing the oxbow, leaning over its water */
		if (st->ox_on) {
			int nr = (int)(40 + 50 * dens);
			uint8_t rm = winter > 0.6f ? US_MAT_STEM : US_MAT_LEAF;
			for (int i = 0; i < nr; i++) {
				float h1 = hsh(i * 3.3f, 7.0f), h2 = hsh(i * 1.9f, 2.0f);
				float an = st->ox_a0 + (st->ox_a1 - st->ox_a0) * (0.06f + 0.88f * (i + h1) / nr);
				if (us_noise2(an * 2.5f, st->seed_off + 3.0f) < -0.25f) /* gaps of open water between the beds */
					continue;
				float side = (i & 1) ? 1.0f : -1.0f, rr = 1.0f + side * (st->ox_w / fminf(st->ox_ax, st->ox_ay)) * (0.7f + 0.9f * h2);
				rr *= ox_rad(st, an);
				float x = st->ox_x + cosf(an) * st->ox_ax * rr, y = st->ox_y + sinf(an) * st->ox_ay * rr;
				if (crisp) {
					float tx = x - cosf(an) * side * 0.008f, ty = y - sinf(an) * side * 0.008f;
					us_line(c, x, y, tx + st->wdx * gust_at(st, x) * 0.01f, ty, 0.001f, 0.5f * lush, winter > 0.6f ? US_MAT_STEM : US_MAT_LEAF);
					continue;
				}
				float inward = an + (side > 0 ? US_PI : 0.0f); /* toward the water */
				float g = gust_at(st, x) * 2.0f;
				float pts[2 * 7];
				int n = 0;
				pts[2 * n] = x, pts[2 * n + 1] = y, n++;
				float bl[5][4];
				for (int b = 0; b < 5; b++) {
					float a0 = inward + (b / 4.0f - 0.5f) * 2.6f + (hsh(i + b, 3.0f) - 0.5f) * 0.6f;
					float L = (0.007f + 0.018f * hsh(i * 1.3f + b * 0.37f, 9.0f) * hsh(i * 0.7f + b, 4.0f)) * (1.0f - 0.4f * winter);
					float tx = x + cosf(a0) * L + st->wdx * g * L, ty = y + sinf(a0) * L + st->wdy * g * L;
					bl[b][0] = x, bl[b][1] = y, bl[b][2] = tx, bl[b][3] = ty;
					pts[2 * n] = us_lerp(x, tx, 0.6f), pts[2 * n + 1] = us_lerp(y, ty, 0.6f), n++;
				}
				fill_poly(c, pts, n, 0.03f, rm);
				for (int b = 0; b < 5; b++)
					hl(c, bl[b][0], bl[b][1], bl[b][2], bl[b][3], (0.26f + 0.12f * h2) * lush, rm);
				if (h1 > 0.8f) /* a cattail */
					us_line(c, bl[2][2], bl[2][3], bl[2][2] + (bl[2][2] - x) * 0.25f, bl[2][3] + (bl[2][3] - y) * 0.25f, 0.0026f, 0.45f, US_MAT_STEM);
			}
		}
	}

	/* copses of alder and willow standing out on the floodplain: a huddle of leafy crowns, lit on the upper left,
	 * leaning a little with the gust */
	{
		float br = 0.0093f, bv = (crisp ? 0.8f : 0.46f) * (0.8f + 0.2f * lush);
		if (crisp && snow > 0.5f)
			bv = 0.8f;
		int ncp = (int)(4 + 4 * dens), placed = 0;
		for (int i = 0; i < 80 && placed < ncp; i++) {
			float x0 = hsh(i * 4.3f, st->seed_off + 31.0f) * st->A, y0 = hsh(i * 2.9f, 17.0f), cc, hb;
			bank_at(st, x0, &cc, &hb);
			if (fabsf(y0 - cc) < hb + 0.09f || oxbow_at(st, x0, y0) > -0.04f || y0 < 0.03f || y0 > 0.97f)
				continue;
			placed++;
			int nt = 3 + (int)(3.0f * hsh(i, 5.0f));
			for (int k = 0; k < nt; k++) {
				float hj = hsh(i * 7.0f + k, 2.0f), hj2 = hsh(k * 1.7f + i, 9.0f);
				float x = x0 + (hj - 0.5f) * 0.07f, y = y0 + (hj2 - 0.5f) * 0.05f;
				float sh = shade_at(st, x, y);
				float rr = br * (1.8f + 1.4f * hj2) * (k == 0 ? 1.3f : 1.0f);
				/* each crown: a huddle of dark leaf masses, scalloped lit rims, its shadow down-right */
				if (!crisp)
					fill_disc(c, x + rr * 0.45f, y + rr * 0.4f, rr * 1.05f, 0.02f * sh, US_MAT_EARTH);
				scrub(c, st, x, y, rr, hj, crisp ? 0.5f * sh : 0.04f * sh, (crisp ? 0.7f : 0.5f) * bv / 0.46f * sh * lush, hedge_m);
				if (snow > 0.3f && !crisp)
					harc(c, x - rr * 0.2f, y - rr * 0.2f, rr * 0.6f, 3.4f, 5.6f, 0.5f * snow, US_MAT_ACCENT);
			}
		}
	}

	/* red deer grazing: they drift a step at a time, heads down; the low end sets them trotting and a sharp
	 * hit can make a herd bolt */
	{
		int nde = (int)(st->nde * (0.4f + 0.6f * dens) + 0.5f);
		float trot = us_sat((ctx->a->gust - 0.06f) * 0.9f);
		for (int i = 0; i < nde; i++) {
			deer_t *q = &st->de[i];
			q->step = us_approach(q->step, us_sat(0.5f + 0.5f * sinf(t * 0.4f + q->ph)) * 0.3f + trot, 0.6f, ctx->dt);
			q->hd += ctx->dt * 0.5f * us_noise2(t * 0.15f, q->ph) * (1.0f - q->flee);
			q->flee = us_approach(q->flee, 0.0f, 0.5f, ctx->dt);
			/* a startled herd bolts a few lengths away from the water, then settles */
			float spd = (0.004f * q->step + 0.05f * q->flee * q->flee) * ctx->dt;
			const float(*e)[2] = st->bd[q->side][q->col];
			float W = st->hx[q->side][q->col + 1] - st->hx[q->side][q->col];
			float D = 0.5f * ((e[q->band + 1][0] - e[q->band][0]) + (e[q->band + 1][1] - e[q->band][1]));
			q->p += cosf(q->hd) * spd / fmaxf(W, 0.05f);
			q->q += sinf(q->hd) * spd / fmaxf(D, 0.05f);
			if (q->p < 0.1f || q->p > 0.9f || q->q < 0.12f || q->q > 0.88f) {
				q->hd += US_PI * ctx->dt * 2.0f;
				q->p = us_clampf(q->p, 0.1f, 0.9f);
				q->q = us_clampf(q->q, 0.12f, 0.88f);
			}
			float x, y;
			fgeo(st, q->side, q->col, q->band, q->p, q->q, &x, &y);
			if (y < -0.02f || y > 1.02f)
				continue;
			float ax = cosf(q->hd), ay = sinf(q->hd) * (q->side ? 1.0f : -1.0f);
			float sh = 0.7f + 0.3f * shade_at(st, x, y), S = q->sz;
			/* grazing: head down near the forelegs; alert: neck up and forward */
			float hf = (0.0068f + 0.0022f * us_sat(q->flee * 2.0f + 0.3f * q->step)) * S;
			float hx = x + ax * hf, hy = y + ay * hf;
			if (crisp) {
				us_disc(c, x, y, 0.0055f * S, 0.5f * sh, US_MAT_EARTH);
				us_put(c, (int)(hx * c->s), (int)(hy * c->s), 0.62f * sh, US_MAT_EARTH);
				continue;
			}
			float pts[2 * 15];
			for (int v = 0; v < 14; v++) {
				float a = US_TAU * v / 14.0f, ca = cosf(a);
				/* a deer's back from above: broad haunches, narrower shoulders */
				float ex = ca * 0.0062f * S, ey = sinf(a) * (ca < 0 ? 0.0031f : 0.0025f) * S;
				pts[2 * v] = x + ax * ex - ay * ey;
				pts[2 * v + 1] = y + ay * ex + ax * ey;
			}
			fill_poly(c, pts, 14, 0.07f * sh, US_MAT_EARTH);
			pts[28] = pts[0];
			pts[29] = pts[1];
			hpoly(c, pts, 15, 0.55f * sh, US_MAT_EARTH);
			hl(c, x + ax * 0.0055f * S, y + ay * 0.0055f * S, hx, hy, 0.5f * sh, US_MAT_EARTH); /* the neck */
			fill_disc(c, hx, hy, 0.0018f * S, 0.1f * sh, US_MAT_EARTH);
			us_ring(c, hx, hy, 0.0019f * S, 0.0009f, 0.6f * sh, US_MAT_EARTH);
			for (int sdd = -1; sdd <= 1; sdd += 2) /* the ears */
				hl(c, hx, hy, hx - ax * 0.0014f * S - ay * sdd * 0.0024f * S, hy - ay * 0.0014f * S + ax * sdd * 0.0024f * S, 0.55f * sh,
				   US_MAT_EARTH);
			us_point(c, x - ax * 0.0058f * S, y - ay * 0.0058f * S, 0.0011f * S, 0.75f * sh, US_MAT_ACCENT); /* pale rump */
		}
	}
}

/* ---- the wild floodplain --------------------------------------------------- */

/* the patch map: pm (wet meadow ~0, sedge > 0, rough grass < 0) and ph (> ~0.2: a marshy hollow) */
static void build_patches(st_t *st, float A)
{
	if (st->pg_A == A)
		return;
	st->pg_A = A;
	float so = st->seed_off;
	for (int j = 0; j < PGH; j++)
		for (int i = 0; i < PGW; i++) {
			float x = A * i / (PGW - 1), y = (float)j / (PGH - 1);
			/* elongated a little along the valley, like ground laid down by floods */
			st->pg_m[j * PGW + i] = us_noise2(x * 2.6f + so, y * 4.2f) * 0.75f + us_noise2(x * 7.0f, y * 9.0f + so) * 0.3f;
			st->pg_h[j * PGW + i] = us_noise2(x * 3.3f - so, y * 5.5f + 11.0f) * 0.8f + us_noise2(x * 9.0f + 4.0f, y * 12.0f) * 0.25f;
		}
}

static void patch_at(const st_t *st, float x, float y, float *pm, float *ph)
{
	float fx = us_clampf(x / st->A, 0, 1) * (PGW - 1.001f), fy = us_clampf(y, 0, 1) * (PGH - 1.001f);
	int i = (int)fx, j = (int)fy;
	float tx = fx - i, ty = fy - j;
	const float *a = st->pg_m + j * PGW + i, *b = st->pg_h + j * PGW + i;
	*pm = us_lerp(us_lerp(a[0], a[1], tx), us_lerp(a[PGW], a[PGW + 1], tx), ty);
	*ph = us_lerp(us_lerp(b[0], b[1], tx), us_lerp(b[PGW], b[PGW + 1], tx), ty);
}

/* the oxbow's radius factor along its loop: an old meander is never a true ellipse */
static float ox_rad(const st_t *st, float an)
{
	return 1.0f + 0.09f * sinf(an * 2.0f + st->seed_off) + 0.05f * sinf(an * 5.0f + 2.0f * st->seed_off);
}

/* the oxbow's water: > 0 inside (how far in from its edge), < 0 outside (the distance to it) */
static float oxbow_at(const st_t *st, float x, float y)
{
	if (!st->ox_on)
		return -1.0f;
	float u = (x - st->ox_x) / st->ox_ax, w = (y - st->ox_y) / st->ox_ay;
	float e = sqrtf(u * u + w * w);
	if (e < 0.6f || e > 1.5f)
		return -1.0f;
	float an = atan2f(w, u);
	e /= ox_rad(st, an);
	float rel = an - st->ox_a0;
	while (rel < 0)
		rel += US_TAU;
	float span = st->ox_a1 - st->ox_a0, f = rel / span;
	if (f > 1.0f)
		return -1.0f;
	/* silted up at both ends, wider and narrower along the loop */
	float wd = st->ox_w * us_smooth(0.0f, 0.18f, f) * us_smooth(1.0f, 0.82f, f) * (0.8f + 0.35f * sinf(f * 9.0f + st->seed_off));
	float dd = fabsf(e - 1.0f) * fminf(st->ox_ax, st->ox_ay);
	return wd - dd;
}

/* place the oxbow on whichever bank has more room at the middle of the reach */
static void place_oxbow(st_t *st, float A)
{
	us_rng *r = &st->crng;
	float x = A * us_randr(r, 0.3f, 0.7f), cc, hb;
	bank_at(st, x, &cc, &hb);
	float top = cc - hb - 0.04f, bot = 1.0f - (cc + hb) - 0.04f;
	int up = top > bot;
	float gap = up ? top : bot;
	st->ox_on = gap > 0.12f;
	if (!st->ox_on)
		return;
	st->ox_x = x;
	st->ox_ay = fminf(gap * 0.36f, 0.1f);
	st->ox_ax = us_randr(r, 0.13f, 0.19f);
	st->ox_y = up ? cc - hb - 0.04f - gap * 0.5f : cc + hb + 0.04f + gap * 0.5f;
	st->ox_w = 0.011f;
	/* the old meander's cut faces the river: the crescent opens toward it */
	float face = up ? US_PI * 0.5f : -US_PI * 0.5f, open = us_randr(r, 1.2f, 1.6f);
	st->ox_a0 = face + open * 0.5f;
	st->ox_a1 = st->ox_a0 + US_TAU - open;
	while (st->ox_a0 > US_PI) {
		st->ox_a0 -= US_TAU;
		st->ox_a1 -= US_TAU;
	}
}

/* the land filled per pixel, softly: every stretch of floodplain its own tone, a faint grain of grass, no
 * outlines; the riverside grass strip, and sand on the inside of each bend. The fields barely move (the channel drifts over minutes), so the classification is cached and a
 * quarter of the columns are refreshed each frame; only the water edge is exact every frame. Cloud shadows
 * slide over the cached tone. */
static void land_fill(us_canvas *c, st_t *st, const us_ctx *ctx)
{
	int crisp = c->crisp;
	float winter = us_world_winter(ctx->w), autumn = us_world_season_w(ctx->w, 2), summer = us_world_season_w(ctx->w, 1);
	float snow = us_smooth(0.5f, 0.85f, winter);
	float ripe = us_smooth(0.3f, 0.7f, 0.6f * summer + autumn);
	float inv = 1.0f / c->s;
	/* tone scale: the pixel palette needs a few steps of headroom, ink sits low and dark */
	float K = crisp ? 0.82f : 0.4f;
	int full = 0;
	if (!st->lc_ink || st->lc_w != c->w || st->lc_h != c->h) {
		free(st->lc_ink);
		free(st->lc_mat);
		st->lc_ink = malloc((size_t)c->w * c->h);
		st->lc_mat = malloc((size_t)c->w * c->h);
		if (!st->lc_ink || !st->lc_mat) {
			free(st->lc_ink);
			free(st->lc_mat);
			st->lc_ink = st->lc_mat = NULL;
			return;
		}
		st->lc_w = c->w;
		st->lc_h = c->h;
		full = 1;
	}
	st->lc_phase = (st->lc_phase + 1) & 15;
	build_patches(st, st->A);
	if (!st->ox_on && st->ox_w == 0.0f) {
		place_oxbow(st, st->A);
		st->ox_w = st->ox_w > 0 ? st->ox_w : -1.0f; /* placed (or no room): only once */
	}
	for (int px = 0; px < c->w; px++) {
		if (!(full || ((px + st->lc_phase) & 15) == 0))
			continue;
		float x = (px + 0.5f) * inv, cc, h, sl, hb;
		chan(st, x, &cc, &h, &sl);
		bank_at(st, x, &cc, &hb);
		float ins[2] = {inside_at(st, x, -1.0f), inside_at(st, x, 1.0f)};
		float sn = us_noise2(x * 9.0f, st->seed_off + 2.0f);
		uint8_t *ci = st->lc_ink + px, *cm = st->lc_mat + px;
		for (int py = 0; py < c->h; py++, ci += c->w, cm += c->w) {
			float v;
			uint8_t m;
			float y = (py + 0.5f) * inv;
			int sd = y > cc;
			/* the cloud shadows are baked in: they drift slowly next to the refresh */
			float shf = 0.62f + 0.38f * shade_at(st, x, y);
			float dist = sd ? y - cc : cc - y;
			float d = dist - hb, dw = dist - h;
			if (dw < 0) { /* the water, as it was when this column was refreshed: left to the water fill */
				*ci = crisp ? 23 : 0;
				*cm = US_MAT_WATER;
				continue;
			}
			/* sand and shingle on the inside of the bend, a muddy lip elsewhere */
			float sw = (0.006f + 0.032f * ins[sd]) * (0.8f + 0.3f * sn);
			if (dw < sw && snow < 0.5f) {
				float f = dw / sw;
				if (crisp)
					v = ins[sd] > 0.25f ? 0.58f - 0.14f * f : 0.2f;
				else {
					uint32_t hh = (uint32_t)px * 0x9E3779B1u ^ (uint32_t)py * 0x85EBCA77u;
					hh ^= hh >> 13;
					hh *= 0x5bd1e995u;
					hh ^= hh >> 15;
					/* sand and shingle: pale, grainy, fading into the grass */
					v = (0.08f + 0.17f * ins[sd]) * (0.8f + 0.4f * (float)(hh & 255) / 255.0f);
					/* grass creeps over the top of the bar */
					float g = us_smooth(0.45f, 1.0f, f + 0.25f * ((float)((hh >> 8) & 255) / 255.0f - 0.5f));
					v = us_lerp(v, 0.26f * K, g);
					if (g > 0.6f) {
						*ci = (uint8_t)(v * shf * 255.0f + 0.5f);
						*cm = US_MAT_LEAF;
						continue;
					}
				}
				m = US_MAT_EARTH;
			} else {
				/* the wild floodplain: soft-edged patches following noise, no field lines */
				float pm, ph;
				patch_at(st, x, y, &pm, &ph);
				float ox = oxbow_at(st, x, y); /* > 0 inside the oxbow's water, its margin just outside */
				uint32_t hh = (uint32_t)px * 0x9E3779B1u ^ (uint32_t)(py >> 1) * 0x85EBCA77u;
				hh ^= hh >> 13;
				hh *= 0x5bd1e995u;
				hh ^= hh >> 15;
				float gr = (float)(hh & 255) * (1.0f / 255.0f); /* the grass grain */
				if (snow > 0.5f) {
					v = (ox > 0 ? 0.4f : 0.62f - 0.1f * ph) * (crisp ? 1.0f : 0.5f);
					m = US_MAT_ACCENT;
				} else if (ox > 0) { /* the oxbow's still water, dark, a lighter rim of shallows */
					v = crisp ? (ox < 0.35f * st->ox_w ? 0.2f : 0.12f) : (0.02f + 0.05f * us_sat(1.0f - ox / st->ox_w * 1.5f));
					m = US_MAT_WATER;
				} else {
					float sedge = us_smooth(0.12f, 0.42f, pm), rough = us_smooth(-0.08f, -0.38f, pm);
					float hollow = us_smooth(0.18f, 0.45f, ph) + 0.8f * us_smooth(-0.025f, 0.0f, ox);
					hollow = us_sat(hollow);
					if (crisp) {
						/* palette steps: rough grass, meadow, sedge a step lighter, hollows a step darker */
						v = sedge > 0.5f ? 0.3f : 0.22f;
						uint32_t h2 = (uint32_t)px * 0x85EBCA77u ^ (uint32_t)py * 0x9E3779B1u;
						h2 ^= h2 >> 15;
						h2 *= 0x2C1B3C6Du;
						h2 ^= h2 >> 12;
						if (rough > 0.5f && (h2 & 255) < 80) /* tussocky grass */
							v = 0.27f;
						if (hollow > 0.5f)
							v = 0.15f;
					} else {
						v = (0.24f + 0.05f * sedge - 0.02f * rough + 0.025f * (gr - 0.5f) * (1.0f + rough)) * K;
						v *= 1.0f - 0.45f * hollow;
					}
					m = (ripe > 0.5f && sedge > 0.5f) ? US_MAT_LIGHT : US_MAT_LEAF;
					if (d < D0 && !crisp) /* the riverside strip: a touch brighter, fresh growth by the water */
						v *= 1.0f + 0.12f * (1.0f - d / D0);
				}
			}
			*ci = (uint8_t)(v * shf * 255.0f + 0.5f);
			*cm = m;
		}
	}
	/* composite, row by row, with the cloud shadows */
	int W = c->w;
	for (int py = 0; py < c->h; py++) {
		uint8_t *restrict ink = c->ink + (size_t)py * W, *restrict mt = c->mat + (size_t)py * W;
		const uint8_t *restrict li = st->lc_ink + (size_t)py * W, *restrict lm = st->lc_mat + (size_t)py * W;
		for (int px = 0; px < W; px++) { /* branch-free so it vectorises */
			uint8_t iv = li[px], o = ink[px];
			uint8_t gt = (uint8_t)-(iv > o);
			ink[px] = (uint8_t)((iv & gt) | (o & ~gt));
			mt[px] = (uint8_t)((lm[px] & gt) | (mt[px] & ~gt));
		}
	}
}

/* the body of the water, under the streamlines: dark in the deep channel, lighter over the shallows, under
 * the slow cloud shadows; a sheen of sky drifts along it as the music swells, and every kick lifts the light
 * in the whole reach (most mid-stream, where the surge runs). Per column, only the rows of the channel. */
static void water_fill(us_canvas *c, st_t *st, const us_ctx *ctx)
{
	float inv = 1.0f / c->s;
	int crisp = c->crisp, W = c->w;
	float deep = crisp ? 0.08f : 0.02f, shal = crisp ? 0.18f : 0.095f;
	float lift = 0.35f + 1.15f * st->lvl_env;
	float ice = st->ice, icel2 = (0.86f - 0.28f * ice) * (0.86f - 0.28f * ice), icev = 0.25f * ice;
	float kg = st->kglow * (crisp ? 3.2f : 1.0f); /* the pixel palette steps coarsely: lift it further */
	float t = (float)ctx->t;
	if (!st->wf || st->wf_w != c->w || st->wf_h != c->h) {
		free(st->wf);
		free(st->wcol);
		st->wf = calloc((size_t)c->w * c->h, 1);
		st->wcol = malloc(sizeof(float) * 7 * (size_t)c->w);
		if (!st->wf || !st->wcol) {
			free(st->wf);
			free(st->wcol);
			st->wf = NULL;
			st->wcol = NULL;
			st->wf_w = st->wf_h = 0;
			return;
		}
		st->wf_w = c->w;
		st->wf_h = c->h;
	}
	uint8_t *wf = st->wf;
	float *col = st->wcol; /* per column: deep-line row, 1 / half-width in rows, a + b lat^2, margin, rows, centre row */
	int ymin = c->h, ymax = -1;
	for (int px = 0; px < W; px++) {
		float x = (px + 0.5f) * inv, cc, h, sl;
		chan(st, x, &cc, &h, &sl);
		float sh = shade_at(st, x, cc);
		float sg = surge_at(st, x);
		/* sky sheen: a soft brighter reach sliding slowly downstream, wider when the music swells */
		float sheen = us_smooth(0.15f - 0.35f * st->lvl_env, 0.85f, us_noise2(x * 1.3f - t * 0.03f, st->seed_off + 5.0f));
		float g = lift * (0.45f + 0.55f * sh) * (1.0f + 0.5f * sheen * st->lvl_env);
		float d0 = deep * g, d1 = shal * g;
		/* the kick: light swells through the body, strongest mid-stream */
		float k0 = (0.08f + 0.1f * st->lvl_env) * kg + 0.08f * sg, k1 = (crisp ? 0.11f : 0.035f) * kg + 0.02f * sg;
		int yt = (int)ceilf((cc - h) * c->s - 0.5f), yb = (int)floorf((cc + h) * c->s - 0.5f);
		if (yt < 0)
			yt = 0;
		if (yb > c->h - 1)
			yb = c->h - 1;
		/* rows that were water last frame but are bank now (the channel drifts) forget their fill */
		for (int k = 1; k <= 6; k++) {
			if (yt - k >= 0)
				wf[(size_t)(yt - k) * W + px] = 0;
			if (yb + k < c->h)
				wf[(size_t)(yb + k) * W + px] = 0;
		}
		float *q = col + 7 * px;
		/* the deep channel swings to the outside of each bend; the inside shelves into a wide shallow */
		float fi = us_clampf(x / st->A, 0, 1) * (NX - 1.001f);
		int ii = (int)fi;
		float cvx = us_lerp(st->cv[ii], st->cv[ii + 1], fi - ii);
		q[0] = (cc + 0.38f * h * us_clampf(cvx / 0.3f, -1.0f, 1.0f)) * c->s - 0.5f;
		q[1] = 1.0f / (h * c->s);
		q[2] = (d0 + k0) * 255.0f;
		q[3] = ((d1 - d0) + (k1 - k0)) * 255.0f;
		q[4] = (crisp ? 0.04f : 0.035f) * g * 255.0f; /* the sandy margin, lit through a few inches of water */
		q[5] = (float)(yt | (yb << 16));
		q[6] = cc * c->s - 0.5f; /* the true centre: shelf ice grows evenly from both banks */
		if (yb >= yt) {
			if (yt < ymin)
				ymin = yt;
			if (yb > ymax)
				ymax = yb;
		}
	}
	/* row-major, so the writes stream through memory */
	for (int py = ymin; py <= ymax; py++) {
		uint8_t *ink = c->ink + (size_t)py * W, *mat = c->mat + (size_t)py * W, *wr = wf + (size_t)py * W;
		for (int px = 0; px < W; px++) {
			const float *q = col + 7 * px;
			int rows = (int)q[5], yt = rows & 0xffff, yb = rows >> 16;
			if (py < yt || py > yb)
				continue;
			float lat = (py - q[0]) * q[1], l2 = fminf(lat * lat * 0.85f, 1.0f);
			float v = q[2] + q[3] * l2;
			if (l2 > 0.72f) {
				float m = us_sat((l2 - 0.72f) * (1.0f / 0.18f));
				v += q[4] * m * m * (3.0f - 2.0f * m);
			}
			float li0 = (py - q[6]) * q[1];
			if (ice > 0.05f && li0 * li0 > icel2)
				v = fmaxf(v, icev * 255.0f); /* shelf ice */
			int iv = (int)(v + 0.5f);
			if (iv > 255)
				iv = 255;
			/* a pixel still holding only last frame's (faded) body takes the new value even when it is darker:
			 * the kick's light ebbs at its own pace, not the trails' */
			if (iv > ink[px] || (ink[px] <= wr[px] && mat[px] == US_MAT_WATER)) {
				ink[px] = (uint8_t)iv;
				mat[px] = US_MAT_WATER;
			}
			wr[px] = (uint8_t)iv;
		}
	}
}

/* hat glitter: the sun flashing off ripple crests. Each flash lasts a few frames and is wiped before the next
 * frame (only its own material), so it twinkles instead of smearing under the trails. */
static void glitter_wipe(us_canvas *c, st_t *st)
{
	for (int i = 0; i < st->ngt; i++)
		if (st->gt[i].dr_ > 0)
			wipe_disc(c, st->gt[i].dx_, st->gt[i].dy_, st->gt[i].dr_, US_MAT_LIGHT);
}

static void glitter_step(us_canvas *c, st_t *st, const us_ctx *ctx)
{
	float A = st->A;
	for (int i = 0; i < st->ngt;) {
		glit_t *g = &st->gt[i];
		g->age += ctx->real_dt;
		if (g->age >= g->life) {
			st->gt[i] = st->gt[--st->ngt];
			continue;
		}
		i++;
		float x = g->u * A, y = g->y;
		float e = sinf(US_PI * g->age / g->life); /* in and out: a glint, never a one-frame flash */
		float v = g->v * e;
		float L = g->sz * (0.5f + 0.5f * e);
		g->dx_ = x;
		g->dy_ = y;
		g->dr_ = L * 1.1f + 1.5f / c->s;
		if (c->crisp) {
			int ix = (int)(x * c->s), iy = (int)(y * c->s);
			put1(c, ix, iy, fmaxf(v, 0.8f), US_MAT_LIGHT);
			if (e > 0.4f) { /* a little cross of light */
				put1(c, ix - 1, iy, v * 0.75f, US_MAT_LIGHT);
				put1(c, ix + 1, iy, v * 0.75f, US_MAT_LIGHT);
				if (g->sz > 0.008f) {
					put1(c, ix, iy - 1, v * 0.6f, US_MAT_LIGHT);
					put1(c, ix, iy + 1, v * 0.6f, US_MAT_LIGHT);
				}
			}
		} else {
			/* a four-point star, long across the current (ripple crests run across it) */
			hl(c, x - L, y, x + L, y, v, US_MAT_LIGHT);
			hl(c, x, y - L * 0.55f, x, y + L * 0.55f, v * 0.8f, US_MAT_LIGHT);
		}
	}
}

/* ---- life on the water ----------------------------------------------------- */

static void ring_add(st_t *st, float x, float y, float r1, float life, float v, int kind, float delay)
{
	if (st->nrg >= MAX_RING)
		return;
	ring_t *g = &st->rg[st->nrg++];
	g->u = x / st->A;
	g->y = y;
	g->age = -delay;
	g->life = life;
	g->r1 = r1;
	g->v = v;
	g->kind = (uint8_t)kind;
	g->ph = us_rand(&st->rng) * US_TAU;
}

/* rings spread and ease out while the current carries them; a leap also throws a crown of spray */
static void rings_step(us_canvas *c, st_t *st, const us_ctx *ctx)
{
	float dt = ctx->dt, A = st->A, t = (float)ctx->t;
	for (int i = 0; i < st->nrg;) {
		ring_t *g = &st->rg[i];
		g->age += dt;
		if (g->age >= g->life) {
			*g = st->rg[--st->nrg];
			continue;
		}
		i++;
		float x = g->u * A, vx, vy, fo;
		flow(st, x, g->y, t, &vx, &vy, &fo);
		g->u += vx * 0.85f * dt / A;
		g->y += vy * 0.85f * dt;
		if (g->age < 0)
			continue;
		float p = g->age / g->life, q = 1.0f - p;
		float q3 = q * q * q;
		/* a slap's ring starts wide and runs out fast */
		float r = g->kind == 2 ? g->r1 * (0.45f + 0.55f * (1.0f - q3 * q3))
			  : g->kind == 3 ? g->r1 * (0.3f + 0.7f * (1.0f - q3 * q3))
					 : 0.0015f + g->r1 * (1.0f - q3);
		float v = g->v * powf(q, 1.6f) * us_sat(g->age / (g->kind == 2 ? 0.05f : g->kind == 3 ? 0.12f : 0.1f));
		/* the disturbed water inside the ring is smoothed flat for a moment: a darker disc that lets the
		 * bright crest read against the streamlines */
		float calm = (g->kind == 2 ? 0.9f : g->kind == 1 ? 0.6f : g->kind == 3 ? 0.0f : 0.4f) * q * q;
		if (g->kind == 2) { /* the slap: a white crown of spray stands up at once, then the rings run out */
			if (g->age < 0.2f) {
				float e = 1.0f - g->age / 0.2f, cr = g->r1 * (0.3f + 0.2f * (1.0f - e));
				if (ctx->crisp)
					us_disc(c, x, g->y, cr * 0.95f, 0.95f * e, US_MAT_WATER);
				else {
					us_disc(c, x, g->y, cr * 0.85f, 0.6f * e, US_MAT_WATER); /* white water where it went in */
					for (int k = 0; k < 14; k++) {
						float a = g->ph + k * (US_TAU / 14.0f);
						float ca = cosf(a), sa = sinf(a);
						hl(c, x + ca * cr * 0.35f, g->y + sa * cr * 0.35f, x + ca * cr, g->y + sa * cr, e, US_MAT_WATER);
					}
				}
			}
			if (r > g->r1 * 0.45f && !ctx->crisp) /* a second, slower ring inside the first */
				harc(c, x, g->y, r * 0.62f, 0.0f, US_TAU, v * 0.6f, US_MAT_WATER);
		}
		if (calm > 0.05f)
			carve_crown(c, x, g->y, r * 0.92f, 1.0f - calm);
		if (ctx->crisp) {
			us_ring(c, x, g->y, r, 0.001f, v, US_MAT_WATER);
			if (g->kind == 2 && r * c->s > 3.0f) /* a slap's crest: two pixels deep */
				us_ring(c, x, g->y, r - 1.0f / c->s, 0.001f, v * 0.7f, US_MAT_WATER);
			if (g->kind == 1 && g->age < 0.3f)
				us_disc(c, x, g->y, 0.004f, 0.9f * (1.0f - g->age / 0.3f), US_MAT_WATER);
		} else {
			harc(c, x, g->y, r, 0.0f, US_TAU, v, US_MAT_WATER);
			harc(c, x, g->y, r + 1.0f / c->s, 0.0f, US_TAU, v * (g->kind == 2 ? 0.75f : 0.4f), US_MAT_WATER);
			if (g->kind == 2) /* a slap's crest is a proper wave: wider, with a trough behind it */
				harc(c, x, g->y, r - 1.0f / c->s, 0.0f, US_TAU, v * 0.5f, US_MAT_WATER);
			if ((g->kind == 0 || g->kind == 3) && r > 0.004f)
				harc(c, x, g->y, r * 0.55f, 0.0f, US_TAU, v * 0.55f, US_MAT_WATER);
		}
		/* spray: droplets flung outward from the leap, falling back within half a second */
		if ((g->kind == 1 || g->kind == 2) && g->age < 0.45f) {
			float sp = g->age / 0.45f, e = 1.0f - (1.0f - sp) * (1.0f - sp);
			float dv = 0.9f * (1.0f - sp) * us_sat(g->age / 0.08f);
			int nd = g->kind == 2 ? 18 : 11;
			for (int k = 0; k < nd; k++) {
				float hk = hsh(k * 1.7f, g->ph);
				float a = g->ph + k * (US_TAU / nd) + 0.4f * hk;
				float rr = g->r1 * (0.35f + 0.4f * hk) * e;
				float ca = cosf(a), sa = sinf(a);
				if (ctx->crisp)
					us_put(c, (int)((x + ca * rr) * c->s), (int)((g->y + sa * rr) * c->s), dv, US_MAT_WATER);
				else
					hl(c, x + ca * rr * 0.8f, g->y + sa * rr * 0.8f, x + ca * rr, g->y + sa * rr, dv, US_MAT_WATER);
			}
		}
	}
}

/* a duck from above: teardrop body, head forward, and the V of her wake */
static void duck_draw(us_canvas *c, int crisp, float x, float y, float hd, float L, float v, float wake, float flap)
{
	float ax = cosf(hd), ay = sinf(hd);
	/* startled: she rears up and beats her wings, slapping spray off the water either side */
	if (flap > 0.05f) {
		float beat = 0.5f + 0.5f * cosf((1.0f - flap) * 18.0f);
		for (int sd = -1; sd <= 1; sd += 2) {
			float wa = hd + sd * (1.25f + 0.5f * beat);
			float wl = L * (0.6f + 0.9f * flap);
			float bx = x + ax * L * 0.1f, by = y + ay * L * 0.1f;
			float ex = bx + cosf(wa) * wl, ey = by + sinf(wa) * wl;
			if (crisp)
				us_line(c, bx, by, ex, ey, 0.001f, v * flap, US_MAT_ACCENT);
			else {
				hl(c, bx, by, ex, ey, v * flap, US_MAT_ACCENT);
				hl(c, bx - ax * L * 0.2f, by - ay * L * 0.2f, ex - ax * L * 0.3f, ey - ay * L * 0.3f, 0.6f * v * flap, US_MAT_ACCENT);
			}
			for (int k = 0; k < 4; k++) { /* droplets thrown off the wingtip */
				float dd = wl * (1.15f + 0.25f * k) * (1.3f - 0.3f * flap);
				float da = wa - sd * 0.25f * k;
				us_point(c, bx + cosf(da) * dd, by + sinf(da) * dd, crisp ? 0.001f : 0.0012f, 0.8f * flap, US_MAT_WATER);
			}
		}
	}
	/* wake: two arms opening behind, a fainter second chevron further back */
	for (int k = 0; k < 2; k++) {
		float back = L * (0.45f + 1.3f * k), arm = L * (1.3f + 0.6f * k) * (0.6f + 0.6f * wake);
		float bx = x - ax * back, by = y - ay * back;
		float wv = (0.42f - 0.18f * k) * (0.5f + 0.5f * wake);
		for (int sd = -1; sd <= 1; sd += 2) {
			float a = hd + US_PI + sd * 0.42f;
			float ex = bx + cosf(a) * arm, ey = by + sinf(a) * arm;
			if (crisp)
				us_line(c, bx, by, ex, ey, 0.001f, wv * 0.8f, US_MAT_WATER);
			else
				hl(c, bx, by, ex, ey, wv, US_MAT_WATER);
		}
	}
	/* she sits on the water: clear the streamlines under her so a bright surge cannot swallow her */
	carve_crown(c, x + ax * L * 0.08f, y + ay * L * 0.08f, L * 0.42f, 0.0f);
	if (crisp) {
		us_disc(c, x, y, L * 0.6f, v, US_MAT_ACCENT);
		us_put(c, (int)((x + ax * L * 0.75f) * c->s), (int)((y + ay * L * 0.75f) * c->s), v, US_MAT_STEM);
		return;
	}
	float pts[2 * 13];
	for (int k = 0; k <= 12; k++) {
		float a = US_TAU * k / 12.0f, ca = cosf(a);
		float ex = ca * L * 0.5f, ey = sinf(a) * L * 0.3f * (ca > 0 ? 1.0f : 0.8f + 0.2f * (1.0f + ca));
		pts[2 * k] = x + ax * ex - ay * ey;
		pts[2 * k + 1] = y + ay * ex + ax * ey;
	}
	hpoly(c, pts, 13, v, US_MAT_ACCENT);
	us_point(c, x - ax * L * 0.05f, y - ay * L * 0.05f, L * 0.16f, v * 0.45f, US_MAT_ACCENT);
	us_point(c, x + ax * L * 0.52f, y + ay * L * 0.52f, L * 0.13f, v * 0.9f, US_MAT_STEM);
}

/* lily pads in the slack water of an inside bend: notched discs lying flat, a rim catching the light, veins
 * fanning from the notch; a couple in flower. They ride the surface (a slow bob) over the streamlines. */
static void pads_draw(us_canvas *c, st_t *st, const us_ctx *ctx)
{
	float alive = (1.0f - us_smooth(0.4f, 0.8f, us_world_winter(ctx->w))) * (1.0f - st->ice);
	if (alive < 0.05f)
		return;
	float A = st->A, t = (float)ctx->t, s = c->s, inv = 1.0f / s;
	int crisp = c->crisp;
	int n = (int)(st->npad * (0.45f + 0.55f * ctx->p->density) + 0.5f);
	float bloom = us_world_season_w(ctx->w, 1) + 0.6f * us_world_season_w(ctx->w, 0);
	for (int k = 0; k < n; k++) {
		pad_t *pd = &st->pad[k];
		float x = pd->u * A + 0.0015f * sinf(t * 0.31f + pd->ph), cc, h, sl;
		chan(st, x, &cc, &h, &sl);
		float y = cc + pd->side * pd->lat * h * 0.97f + 0.0012f * sinf(t * 0.4f + pd->ph * 2.0f);
		float r = pd->r * (0.6f + 0.4f * alive);
		int clear = 1;
		for (int m = 0; m < st->nrocks && clear; m++) {
			float ddx = x - st->rock_x[m], ddy = y - st->rock_y[m], rr = st->rk[m].r * 1.4f + r;
			if (ddx * ddx + ddy * ddy < rr * rr)
				clear = 0;
		}
		if (!clear)
			continue;
		carve_crown(c, x + r * 0.2f, y + r * 0.25f, r * 1.12f, 0.35f);
		float nx = cosf(pd->notch + 0.2f * sinf(t * 0.1f + pd->ph)), ny = sinf(pd->notch + 0.2f * sinf(t * 0.1f + pd->ph));
		/* the kick's swell lifts the pads and the light under them */
		float base = (crisp ? 0.5f : 0.3f) * (0.6f + 0.4f * alive) * (1.0f + 0.5f * st->kglow);
		int i0 = (int)floorf((x - r) * s) - 1, i1 = (int)ceilf((x + r) * s) + 1;
		int j0 = (int)floorf((y - r) * s) - 1, j1 = (int)ceilf((y + r) * s) + 1;
		for (int j = j0 < 0 ? 0 : j0; j <= j1 && j < c->h; j++)
			for (int i = i0 < 0 ? 0 : i0; i <= i1 && i < c->w; i++) {
				float dx = (i + 0.5f) * inv - x, dy = (j + 0.5f) * inv - y;
				float d = sqrtf(dx * dx + dy * dy);
				float cov = crisp ? (d < r ? 1.0f : 0.0f) : us_sat((r - d) * s + 0.5f);
				if (cov <= 0)
					continue;
				float cs = (dx * nx + dy * ny) / (d + 1e-6f);
				if (cs > 0.94f && d > r * 0.1f) /* the notch */
					continue;
				float v = base * (0.9f - 0.25f * (dx + dy) / r);
				if (!crisp) {
					if (d > r - 1.3f * inv) /* the rim, turned up a little */
						v *= 1.45f;
					else {
						/* veins radiate from the centre */
						float an = atan2f(dy, dx) * (9.0f / US_TAU);
						float fv = an - floorf(an);
						if (fv < 0.14f && d > r * 0.2f)
							v *= 1.22f;
					}
				} else if (d > r - 1.0f * inv && dx + dy > 0)
					v *= 0.75f;
				size_t o = (size_t)j * c->w + i;
				float nv = v * 255.0f;
				c->ink[o] = (uint8_t)(c->ink[o] + (nv - c->ink[o]) * cov);
				if (cov > 0.4f)
					c->mat[o] = US_MAT_LEAF;
			}
		if (pd->flower && bloom > 0.2f) {
			float fr = r * 0.42f;
			for (int p = 0; p < 7; p++) {
				float a = pd->ph + US_TAU * p / 7.0f;
				if (crisp)
					us_put(c, (int)((x + cosf(a) * fr) * s), (int)((y + sinf(a) * fr) * s), 0.9f, US_MAT_BLOOM);
				else
					us_disc(c, x + cosf(a) * fr * 0.8f, y + sinf(a) * fr * 0.8f, fr * 0.55f, 0.75f * bloom, US_MAT_BLOOM);
			}
			us_disc(c, x, y, fr * 0.45f, 0.95f, US_MAT_LIGHT);
		}
	}
}

/* ---- animals ------------------------------------------------------------------
 * Seen from above, drawn as solid silhouettes (they hide the water lines beneath) with a fine rim in ink,
 * from point lists in their own frame: x forward (the way they face), y to their right, in units of size. */

/* solid polygon (scanline, even-odd) that overwrites what is under it */
static void fill_poly(us_canvas *c, const float *xy, int n, float v, uint8_t mat)
{
	if (n < 3 || n > 40)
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
	int iv = (int)(us_sat(v) * 255.0f + 0.5f);
	for (int j = j0; j <= j1; j++) {
		float yc = (j + 0.5f) / c->s, xs[40];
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
			if (i0 < 0)
				i0 = 0;
			if (i1 > c->w - 1)
				i1 = c->w - 1;
			uint8_t *ink = c->ink + (size_t)j * c->w, *mt = c->mat + (size_t)j * c->w;
			for (int i = i0; i <= i1; i++) {
				ink[i] = (uint8_t)iv;
				mt[i] = mat;
			}
		}
	}
}

typedef struct {
	float x, y, ca, sa, s;
} xf_t;

static xf_t xf_make(float x, float y, float hd, float s)
{
	xf_t T = {x, y, cosf(hd), sinf(hd), s};
	return T;
}

static void xf_pt(const xf_t *T, float lx, float ly, float *ox, float *oy)
{
	*ox = T->x + (lx * T->ca - ly * T->sa) * T->s;
	*oy = T->y + (lx * T->sa + ly * T->ca) * T->s;
}

static void xf_line(us_canvas *c, const xf_t *T, float ax, float ay, float bx, float by, float v, uint8_t mat)
{
	float x0, y0, x1, y1;
	xf_pt(T, ax, ay, &x0, &y0);
	xf_pt(T, bx, by, &x1, &y1);
	hl(c, x0, y0, x1, y1, v, mat);
}

static void wipe_later(st_t *st, float x, float y, float r, unsigned mats)
{
	if (st->nwp >= 8)
		return;
	st->wp_x[st->nwp] = x;
	st->wp_y[st->nwp] = y;
	st->wp_r[st->nwp] = r;
	st->wp_m[st->nwp++] = (uint8_t)mats;
}

/* a silhouette: solid fill, then (ink) a closed hairline rim. mirror: the list is a half outline from the
 * nose round one side to the tail, and the other side is its reflection (points on the midline shared) */
static void shape(us_canvas *c, const xf_t *T, const float *loc, int n, int mirror, float fill, float line, uint8_t mat)
{
	float p[2 * 41];
	int m = 0;
	for (int i = 0; i < n && m < 40; i++, m++)
		xf_pt(T, loc[2 * i], loc[2 * i + 1], &p[2 * m], &p[2 * m + 1]);
	if (mirror)
		for (int i = n - 1; i >= 0 && m < 40; i--) {
			if (loc[2 * i + 1] == 0.0f)
				continue;
			xf_pt(T, loc[2 * i], -loc[2 * i + 1], &p[2 * m], &p[2 * m + 1]);
			m++;
		}
	fill_poly(c, p, m, fill, mat);
	if (!c->crisp && line > 0) {
		p[2 * m] = p[0];
		p[2 * m + 1] = p[1];
		hpoly(c, p, m + 1, line, mat);
	}
}

/* a ring from an animal: drawn from the animals' own random stream, so the scene's stays as it was */
static void ring_add_own(st_t *st, us_rng *r, float x, float y, float r1, float life, float v, int kind, float delay)
{
	us_rng keep = st->rng;
	int n0 = st->nrg;
	ring_add(st, x, y, r1, life, v, kind, delay);
	st->rng = keep;
	if (st->nrg > n0)
		st->rg[st->nrg - 1].ph = us_rand(r) * US_TAU;
}

/* the kingfisher from above: a big head on a dagger bill, a stubby body, short tail; electric blue with a
 * pale stripe down the back and orange cheeks. wing < 0: folded, else the flap phase (short whirring wings) */
static const float KF[] = {1.0f, 0.0f, 0.56f, 0.06f, 0.48f, 0.18f, 0.36f, 0.25f, 0.2f, 0.21f, 0.0f, 0.26f, -0.3f, 0.21f,
			   -0.5f, 0.11f, -0.8f, 0.08f, -0.8f, 0.0f};

static void kf_draw(us_canvas *c, float x, float y, float hd, float s, float wing, float fish, float v)
{
	int crisp = c->crisp;
	xf_t T = xf_make(x, y, hd, s);
	if (wing >= 0) {
		float sp = 0.45f + 0.55f * fabsf(cosf(wing));
		static const float W[] = {0.2f, 0.18f, 0.12f, 0.75f, -0.08f, 0.85f, -0.2f, 0.62f, -0.22f, 0.18f};
		for (int sd = -1; sd <= 1; sd += 2) {
			float wp[10];
			for (int i = 0; i < 5; i++) {
				wp[2 * i] = W[2 * i];
				wp[2 * i + 1] = sd * (W[2 * i + 1] > 0.2f ? 0.18f + (W[2 * i + 1] - 0.18f) * sp : W[2 * i + 1]);
			}
			shape(c, &T, wp, 5, 0, crisp ? 0.62f : 0.32f * v, 0.8f * v, US_MAT_WATER);
		}
	}
	shape(c, &T, KF, 10, 1, crisp ? 0.85f : 0.42f * v, 1.0f * v, US_MAT_WATER);
	/* the bill, dark; orange cheeks either side of the head; the pale stripe down the back */
	static const float BILL[] = {1.0f, 0.0f, 0.55f, 0.055f, 0.55f, 0.0f};
	shape(c, &T, BILL, 3, 1, crisp ? 0.25f : 0.08f, 0.55f * v, US_MAT_EARTH);
	float ax, ay;
	for (int sd = -1; sd <= 1; sd += 2) {
		xf_pt(&T, 0.42f, sd * 0.17f, &ax, &ay);
		if (crisp)
			us_put(c, (int)(ax * c->s), (int)(ay * c->s), 0.9f, US_MAT_BLOOM);
		else
			us_disc(c, ax, ay, 0.07f * s, 0.85f * v, US_MAT_BLOOM);
	}
	if (crisp) {
		float bx, by;
		xf_pt(&T, 0.2f, 0.0f, &ax, &ay);
		xf_pt(&T, -0.55f, 0.0f, &bx, &by);
		us_line(c, ax, ay, bx, by, 0.001f, 1.0f, US_MAT_LIGHT);
	} else {
		xf_line(c, &T, 0.25f, 0.0f, -0.62f, 0.0f, 1.0f * v, US_MAT_LIGHT);
		xf_line(c, &T, 0.1f, 0.02f, -0.5f, 0.02f, 0.6f * v, US_MAT_LIGHT);
	}
	if (fish > 0.05f) { /* a minnow crosswise in the bill, flashing silver */
		float fx, fy, gx, gy;
		xf_pt(&T, 0.86f, -0.22f, &fx, &fy);
		xf_pt(&T, 0.82f, 0.24f, &gx, &gy);
		if (crisp)
			us_line(c, fx, fy, gx, gy, 0.001f, 0.95f * fish, US_MAT_LIGHT);
		else {
			hl(c, fx, fy, gx, gy, 0.95f * fish * v, US_MAT_LIGHT);
			us_point(c, gx, gy, 0.0012f, 0.8f * fish * v, US_MAT_LIGHT);
		}
	}
}

/* the kingfisher's day: perched at the tip of its branch, bill over the water, head turning; it bobs on the
 * hats; a snare (sometimes) sends it plunging in a crown of spray, out again with a minnow that it beats
 * against the branch on the kicks before it swallows. At dusk it goes to roost. */
static void kingfisher(us_canvas *c, st_t *st, const us_ctx *ctx)
{
	const us_audio *a = ctx->a;
	us_rng *r = &st->crng; /* its own stream: the scene's stays as it was */
	float dt = ctx->dt, rdt = ctx->real_dt, t = (float)ctx->t;
	float day = ctx->w->daylight;
	float s = 0.026f;
	float px = st->kf_x, py = st->kf_y; /* the perch: the branch tip, set when the trees are drawn */
	float base = st->kf_ang;            /* the branch's direction, out over the water */
	st->kf_cd -= dt;
	st->kf_beat = us_approach(st->kf_beat, 0.0f, 0.3f, rdt);
	if (st->kf_R <= 0)
		return;
	float x = px, y = py, hd = base + st->kf_hd, wing = -1.0f, sz = s;
	switch (st->kf_mode) {
	case 0: {
		st->kf_look_t -= dt;
		if (st->kf_look_t <= 0) { /* scanning the water: the bill swings to a new bearing */
			st->kf_look_t = us_randr(r, 2.5f, 6.0f);
			st->kf_look = us_randr(r, -0.7f, 0.7f);
		}
		st->kf_hd = us_approach(st->kf_hd, st->kf_look, 0.12f, dt);
		/* it bobs with the shimmer, head dipping to the water; with a minnow it beats it against the branch
		 * as the low end swells */
		st->kf_bob = us_approach(st->kf_bob, us_sat(st->shm * 1.3f) * (0.5f + 0.5f * sinf(t * 5.0f)), 0.1f, rdt);
		if (st->kf_fish > 0.5f)
			st->kf_beat = us_approach(st->kf_beat, st->gu * (0.5f + 0.5f * sinf(t * 6.0f)), 0.08f, rdt);
		if (st->kf_fish > 0)
			st->kf_fish -= dt * 0.3f; /* beaten, then swallowed */
		int dive = st->ice < 0.6f && st->kf_cd <= 0 && st->kf_fish <= 0 &&
			   ((a->snare_hit && a->snare > 0.4f && us_rand(r) < 0.35f) || us_rand(r) < dt * 0.025f);
		if (dive) {
			st->kf_mode = 1;
			st->kf_t = 0;
			float da = base + us_randr(r, -0.5f, 0.5f), dd = us_randr(r, 0.035f, 0.07f);
			st->kf_tx = px + cosf(da) * dd;
			st->kf_ty = py + sinf(da) * dd;
			st->kf_cd = us_randr(r, 7.0f, 14.0f);
		}
		if (day < 0.07f) {
			st->kf_mode = 4;
			st->kf_t = 0;
		}
		hd = base + st->kf_hd + 0.5f * st->kf_beat;
		sz = s * (1.0f - 0.08f * st->kf_bob); /* a bob: it dips its head toward the water */
		x += cosf(hd) * s * 0.2f * st->kf_bob;
		y += sinf(hd) * s * 0.2f * st->kf_bob;
		break;
	}
	case 1: { /* the plunge: straight down at the water, shrinking away from us, wings swept back */
		st->kf_t += dt;
		float u = us_sat(st->kf_t / 0.28f);
		x = us_lerp(px, st->kf_tx, u * u);
		y = us_lerp(py, st->kf_ty, u * u);
		hd = atan2f(st->kf_ty - py, st->kf_tx - px);
		sz = s * (1.0f - 0.35f * u);
		wing = u < 0.4f ? t * 40.0f : -1.0f;
		if (u >= 1.0f) {
			ring_add_own(st, r, st->kf_tx, st->kf_ty, 0.045f + 0.02f * us_sat(a->snare), 0.6f, 1.0f, 2, 0.0f);
			st->kf_mode = 2;
			st->kf_t = 0;
		}
		break;
	}
	case 2: /* under: nothing to see but the rings */
		st->kf_t += dt;
		if (st->kf_t > 0.35f) {
			ring_add_own(st, r, st->kf_tx, st->kf_ty, 0.018f, 0.9f, 0.7f, 1, 0.0f);
			st->kf_mode = 3;
			st->kf_t = 0;
			st->kf_fish = us_rand(r) < 0.6f ? 1.0f : 0.0f;
		}
		return;
	case 3: { /* back up to the branch on whirring wings */
		st->kf_t += dt;
		float u = us_sat(st->kf_t / 0.55f);
		float e = 1.0f - (1.0f - u) * (1.0f - u);
		x = us_lerp(st->kf_tx, px, e);
		y = us_lerp(st->kf_ty, py, e);
		hd = atan2f(py - st->kf_ty, px - st->kf_tx);
		sz = s * (0.7f + 0.3f * u);
		wing = t * 45.0f;
		if (u >= 1.0f) { /* lands, then turns to face the water */
			st->kf_mode = 0;
			float rel = hd - base;
			st->kf_hd = atan2f(sinf(rel), cosf(rel));
			st->kf_look = 0;
		}
		break;
	}
	default: /* roosting */
		if (day > 0.12f)
			st->kf_mode = 0;
		return;
	}
	if (c->crisp) /* a few pixels more, or it is only a fleck */
		sz *= 1.35f;
	kf_draw(c, x, y, hd, sz, wing, st->kf_fish > 0 ? us_sat(st->kf_fish * 3.0f) : 0.0f, 0.7f + 0.3f * st->lvl_env);
	if (st->kf_mode != 0) /* only in flight: wiping under it as it sits would flicker the water lines */
		wipe_later(st, x, y, sz * 1.1f + 2.0f / c->s,
			   (1u << US_MAT_WATER) | (1u << US_MAT_EARTH) | (1u << US_MAT_BLOOM) | (1u << US_MAT_LIGHT));
}

/* the grey heron from above: folded grey wings with dark flight feathers, a neck that tucks in or reaches
 * out, a small head with a black plume and a long yellow bill. In flight: great broad wings, neck drawn in,
 * legs trailing. neck: 0 tucked .. 1 reaching (a strike goes past it) */
static const float HN_BODY[] = {0.26f, 0.0f, 0.2f, 0.15f, 0.02f, 0.22f, -0.3f, 0.2f, -0.55f, 0.1f, -0.64f, 0.0f};

static void heron_draw(us_canvas *c, float x, float y, float hd, float s, float neck, float flap, int flying, float v)
{
	int crisp = c->crisp;
	xf_t T = xf_make(x, y, hd, s);
	float gv = crisp ? 0.6f : 0.24f * v;
	if (flying) {
		/* broad fingered wings; from above they sweep forward and back and shorten on the upstroke */
		float sp = 0.62f + 0.38f * cosf(flap), sw = 0.12f * sinf(flap);
		for (int sd = -1; sd <= 1; sd += 2) {
			float wp[] = {0.12f, sd * 0.14f, 0.1f + sw, sd * (0.15f + 0.8f * sp), -0.08f + 2.0f * sw, sd * (0.15f + 1.45f * sp),
				      -0.3f + 2.0f * sw, sd * (0.15f + 1.55f * sp), -0.42f + sw, sd * (0.15f + 1.0f * sp), -0.36f, sd * 0.14f};
			shape(c, &T, wp, 6, 0, gv, 0.8f * v, US_MAT_ACCENT);
			/* the dark primaries along the outer trailing edge */
			float dk[] = {-0.08f + 2.0f * sw, sd * (0.15f + 1.45f * sp), -0.3f + 2.0f * sw, sd * (0.15f + 1.55f * sp),
				      -0.42f + sw, sd * (0.15f + 1.0f * sp), -0.2f + sw, sd * (0.15f + 1.0f * sp)};
			shape(c, &T, dk, 4, 0, crisp ? 0.3f : 0.06f, 0.0f, US_MAT_ACCENT);
		}
		xf_line(c, &T, -0.6f, 0.04f, -1.15f, 0.05f, 0.7f * v, US_MAT_EARTH); /* legs trailing */
		xf_line(c, &T, -0.6f, -0.04f, -1.15f, -0.05f, 0.7f * v, US_MAT_EARTH);
	}
	shape(c, &T, HN_BODY, 6, 1, gv, 0.6f * v, US_MAT_ACCENT);
	if (!flying)
		for (int sd = -1; sd <= 1; sd += 2) { /* folded primaries: dark wedges down the back */
			float dk[] = {0.02f, sd * 0.225f, -0.3f, sd * 0.2f, -0.6f, sd * 0.07f, -0.5f, sd * 0.03f, -0.25f, sd * 0.12f};
			shape(c, &T, dk, 5, 0, crisp ? 0.3f : 0.02f, 0.0f, US_MAT_ACCENT);
		}
	/* the neck: a pale column from the shoulders to the head */
	float hx = 0.36f + 0.62f * neck;
	float nk[] = {0.18f, 0.1f, hx - 0.04f, 0.05f, hx - 0.04f, -0.05f, 0.18f, -0.1f};
	shape(c, &T, nk, 4, 0, crisp ? 0.8f : 0.42f * v, 0.65f * v, US_MAT_ACCENT);
	float ox, oy;
	xf_pt(&T, hx, 0.0f, &ox, &oy);
	xf_t H = xf_make(ox, oy, atan2f(T.sa, T.ca), s);
	static const float HEAD[] = {0.07f, 0.0f, 0.04f, 0.06f, -0.04f, 0.065f, -0.08f, 0.0f};
	shape(c, &H, HEAD, 4, 1, crisp ? 0.85f : 0.5f * v, 0.95f * v, US_MAT_ACCENT);
	/* black plume trailing from the crown, the dagger bill */
	static const float PL[] = {0.05f, 0.02f, -0.45f, 0.035f, -0.45f, 0.005f, 0.05f, -0.02f};
	shape(c, &H, PL, 4, 0, crisp ? 0.25f : 0.03f, 0.0f, US_MAT_ACCENT);
	static const float BL[] = {0.43f, 0.0f, 0.06f, 0.035f, 0.06f, 0.0f};
	shape(c, &H, BL, 3, 1, crisp ? 0.85f : 0.55f * v, 1.0f * v, US_MAT_LIGHT);
	if (crisp) { /* on the pixel grid the neck and bill are single pixel lines */
		float ax, ay, bx, by;
		xf_pt(&T, 0.2f, 0.0f, &ax, &ay);
		us_line(c, ax, ay, ox, oy, 0.001f, 0.85f, US_MAT_ACCENT);
		xf_pt(&H, 0.45f, 0.0f, &bx, &by);
		us_line(c, ox, oy, bx, by, 0.001f, 0.9f, US_MAT_LIGHT);
	}
}

static void heron_fly(st_t *st, float x, float y, float x1, float y1)
{
	st->hn_mode = 1;
	st->hn_t = 0;
	st->hn_x0 = x;
	st->hn_y0 = y;
	st->hn_x1 = x1;
	st->hn_y1 = y1;
}

/* the heron's day: she stands in the shallows facing upstream, neck slowly reaching as she watches; a hard
 * kick is her strike (the bill stabs the water); the snares put her on edge, neck drawn in, and a run of
 * them sends her off downstream on slow wingbeats; she comes back up the river later and lands elsewhere */
static void heron(us_canvas *c, st_t *st, const us_ctx *ctx)
{
	const us_audio *a = ctx->a;
	us_rng *r = &st->crng; /* its own stream: the scene's stays as it was */
	float dt = ctx->dt, rdt = ctx->real_dt, t = (float)ctx->t, A = st->A;
	float s = 0.058f;
	st->hn_cd -= dt;
	st->hn_scd -= dt;
	st->hn_alarm = us_approach(st->hn_alarm, 0.0f, 6.0f, rdt);
	st->hn_gulp = us_approach(st->hn_gulp, 0.0f, 0.3f, rdt);
	if (st->hn_mode == 0) {
		float cc, h, sl;
		chan(st, st->hn_u * A, &cc, &h, &sl);
		/* just inside the water's edge. She stands still between steps; if the river rises or falls (or the
		 * channel shifts) far enough, she steps to keep to the margin */
		float ty = cc + st->hn_side * h * 0.84f;
		if (!st->hn_pin || fabsf(ty - st->hn_py) > 0.008f) {
			if (st->hn_pin)
				st->hn_step = 0;
			st->hn_pin = 1;
			st->hn_px = st->hn_u * A;
			st->hn_py = ty;
			st->hn_pa = US_PI + atanf(sl) - st->hn_side * 0.55f;
		}
		float x = st->hn_px, y = st->hn_py, hd = st->hn_pa + st->hn_hd;
		float reach = 0.06f + 0.42f * us_sat(0.5f + 0.5f * sinf(st->hn_u * 97.0f + st->hn_hd * 13.0f));
		int striking = st->hn_strike > 0;
		/* on edge: the neck snaps in at once; at ease it reaches out slowly again (it holds still in between) */
		st->hn_neck = us_approach(st->hn_neck, striking ? 1.4f : (st->hn_alarm > 0.35f ? 0.05f : reach), striking ? 0.04f : (st->hn_alarm > 0.35f || st->hn_scd > 1.0f ? 0.1f : 1.5f), dt);
		if (a->kick_hit && a->kick > 0.55f && !striking && st->hn_scd <= 0 && us_rand(r) < 0.35f) {
			st->hn_strike = 0.25f;
			st->hn_scd = us_randr(r, 1.5f, 4.0f);
		}
		if (striking) {
			st->hn_strike -= dt;
			if (st->hn_strike <= 0) {
				float bx = x + cosf(hd) * s * 1.45f, by = y + sinf(hd) * s * 1.45f;
				ring_add_own(st, r, bx, by, 0.018f, 0.5f, 0.75f, 1, 0.0f);
				if (us_rand(r) < 0.4f)
					st->hn_gulp = 1.0f;
			}
		}
		/* now and then a slow step along the margin; rings run out from her legs */
		st->hn_step -= dt;
		if (st->hn_step <= 0) {
			st->hn_step = us_randr(r, 6.0f, 14.0f);
			st->hn_u = us_clampf(st->hn_u + us_randr(r, -0.012f, 0.004f), 0.05f, 0.95f);
			st->hn_pin = 0; /* re-placed on the margin next frame */
			st->hn_hd = us_randr(r, -0.45f, 0.45f);
			ring_add_own(st, r, x - cosf(hd) * s * 0.2f, y - sinf(hd) * s * 0.2f, 0.016f, 1.4f, 0.5f, 0, 0.0f);
		}
		if (a->snare_hit) {
			if (st->hn_alarm > 0.7f && a->snare > 0.5f && st->hn_cd <= 0 && us_rand(r) < 0.15f) {
				heron_fly(st, x, y, A + 0.2f, y + us_randr(r, -0.25f, 0.25f));
				ring_add_own(st, r, x, y, 0.05f, 0.8f, 0.8f, 1, 0.0f);
			}
			st->hn_alarm = us_sat(st->hn_alarm + 0.45f + 0.4f * a->snare);
		}
		if (st->hn_mode == 0 && (ctx->w->daylight < 0.05f || st->ice > 0.8f) && us_rand(r) < dt * 0.05f)
			heron_fly(st, x, y, A + 0.2f, y - 0.2f); /* off to roost, or to open water */
		float gulp = st->hn_gulp;
		heron_draw(c, x, y, hd + 0.15f * gulp * sinf(t * 18.0f), s, st->hn_neck * (1.0f - 0.4f * gulp), 0.0f, 0, 0.65f + 0.35f * st->lvl_env);
		return;
	}
	if (st->hn_mode == 2) {
		st->hn_t -= dt;
		if (st->hn_t <= 0 && ctx->w->daylight > 0.08f && st->ice < 0.8f) {
			/* back upstream from the left, landing at a new spot */
			st->hn_u = us_randr(r, 0.15f, 0.85f);
			st->hn_side = us_rand(r) < 0.5f ? -1.0f : 1.0f;
			float cc, h, sl, x = st->hn_u * A;
			chan(st, x, &cc, &h, &sl);
			heron_fly(st, -0.2f, cc + us_randr(r, -0.3f, 0.3f), x, cc + st->hn_side * h * 0.84f);
			st->hn_mode = 3;
			st->hn_alarm = 0;
		}
		return;
	}
	/* flying: slow deep wingbeats */
	float dur = st->hn_mode == 1 ? 2.6f : 3.4f;
	st->hn_t += dt;
	float u = us_sat(st->hn_t / dur);
	float e = st->hn_mode == 1 ? u * u * (1.5f - 0.5f * u) : 1.0f - (1.0f - u) * (1.0f - u);
	float x = us_lerp(st->hn_x0, st->hn_x1, e), y = us_lerp(st->hn_y0, st->hn_y1, e);
	float hd = atan2f(st->hn_y1 - st->hn_y0, st->hn_x1 - st->hn_x0);
	float flap = t * 7.5f;
	float sz = s * (1.0f + 0.25f * sinf(US_PI * u)); /* higher (nearer) mid-flight */
	if (st->hn_mode == 3 && u > 0.85f) /* landing: wings spread wide, backpedalling */
		flap = 0.3f * sinf(t * 10.0f);
	carve_crown(c, x + 0.04f, y + 0.035f, s * 0.55f, 0.5f); /* her shadow, down and to the right */
	heron_draw(c, x, y, hd, sz, 0.1f, flap, 1, 0.95f);
	wipe_later(st, x, y, sz * 1.75f + 2.0f / c->s, (1u << US_MAT_ACCENT) | (1u << US_MAT_EARTH) | (1u << US_MAT_LIGHT));
	if (u >= 1.0f) {
		if (st->hn_mode == 1) {
			st->hn_mode = 2;
			st->hn_t = us_randr(r, 20.0f, 40.0f);
		} else {
			st->hn_mode = 0;
			st->hn_pin = 0;
			st->hn_hd = 0;
			st->hn_neck = 0;
			st->hn_cd = us_randr(r, 25.0f, 45.0f); /* settled: not easily flushed again */
			ring_add_own(st, r, x, y, 0.03f, 1.2f, 0.7f, 0, 0.0f);
		}
	}
}

/* dragonflies hawking along the margins: they hover, wings a shimmer, then dart to a new spot. A hat sends
 * one darting (its wings flash); a snare scatters them; more of them on warm summer days */
static void dragonflies(us_canvas *c, st_t *st, const us_ctx *ctx, float dens)
{
	const us_audio *a = ctx->a;
	us_rng *r = &st->crng; /* its own stream: the scene's stays as it was */
	us_world *w = ctx->w;
	float dt = ctx->dt, t = (float)ctx->t, A = st->A;
	float warm = (us_world_season_w(w, 1) + 0.6f * us_world_season_w(w, 0) + 0.3f * us_world_season_w(w, 2)) * (1.0f - st->ice);
	float day = us_smooth(0.08f, 0.35f, w->daylight);
	int want = (int)((0.6f + 3.4f * warm) * day * (0.5f + 0.7f * dens) * (0.6f + 0.4f * us_sat(w->insects + 0.4f)) + 0.35f);
	if (want > NDRAG)
		want = NDRAG;
	int hat_one = a->hat_hit ? (int)(us_rand(r) * NDRAG) : -1;
	for (int i = 0; i < NDRAG; i++) {
		/* the wings glint with the shimmer, each in its own phase, brighter mid-dart */
		float gt = us_sat(st->shm * (0.6f + 0.4f * sinf(t * 3.0f + i * 1.9f)) + 0.35f * us_sat(st->dr_dart[i] * 2.0f));
		st->dr_glint[i] = us_approach(st->dr_glint[i], gt, 0.1f, ctx->real_dt);
		if (!st->dr_on[i]) {
			if (i >= want)
				continue;
			st->dr_on[i] = 1;
			st->dr_x[i] = us_rand(r) < 0.5f ? -0.03f : A + 0.03f;
			st->dr_y[i] = us_randr(r, 0.2f, 0.8f);
			st->dr_t[i] = 0;
			st->dr_dart[i] = 0;
			st->dr_tx[i] = st->dr_x0[i] = st->dr_x[i];
			st->dr_ty[i] = st->dr_y0[i] = st->dr_y[i];
		}
		int dart = st->dr_dart[i] <= 0 && (st->dr_t[i] -= dt) <= 0;
		if (i == hat_one && us_rand(r) < 0.4f) /* a hat sometimes sends it darting */
			dart = 1;
		if (a->snare_hit && us_rand(r) < 0.7f)
			dart = 1;
		if (dart) {
			float nx, ny;
			if (i >= want) { /* leaving: off along the river */
				nx = st->dr_x[i] < A * 0.5f ? -0.1f : A + 0.1f;
				ny = st->dr_y[i];
			} else { /* somewhere over a margin */
				float ux = us_clampf(st->dr_x[i] + us_randr(r, -0.16f, 0.16f), 0.04f * A, 0.96f * A);
				float cc, h, sl;
				chan(st, ux, &cc, &h, &sl);
				nx = ux;
				ny = cc + (us_rand(r) < 0.5f ? -1.0f : 1.0f) * h * us_randr(r, 0.45f, 1.05f);
			}
			st->dr_x0[i] = st->dr_x[i];
			st->dr_y0[i] = st->dr_y[i];
			st->dr_tx[i] = nx;
			st->dr_ty[i] = ny;
			st->dr_dart[i] = 1.0f;
			st->dr_hd[i] = atan2f(ny - st->dr_y[i], nx - st->dr_x[i]);
			st->dr_t[i] = us_randr(r, 2.5f, 7.0f);
		}
		if (st->dr_dart[i] > 0) { /* a dart: quick, on a slight curve */
			float ddx = st->dr_tx[i] - st->dr_x0[i], ddy = st->dr_ty[i] - st->dr_y0[i];
			st->dr_dart[i] -= dt / fmaxf(0.07f, sqrtf(ddx * ddx + ddy * ddy) / 2.2f);
			float u = us_sat(1.0f - st->dr_dart[i]), e = u * u * (3.0f - 2.0f * u);
			st->dr_x[i] = us_lerp(st->dr_x0[i], st->dr_tx[i], e) - ddy * 0.15f * sinf(US_PI * u);
			st->dr_y[i] = us_lerp(st->dr_y0[i], st->dr_ty[i], e) + ddx * 0.15f * sinf(US_PI * u);
			if (st->dr_dart[i] <= 0 && i >= want) {
				st->dr_on[i] = 0;
				continue;
			}
		} else { /* hovering: a tiny drift, the body yawing */
			st->dr_x[i] = st->dr_tx[i] + 0.0012f * us_noise2(t * 0.6f, i * 4.0f);
			st->dr_y[i] = st->dr_ty[i] + 0.0012f * us_noise2(i * 4.0f, t * 0.5f);
			st->dr_hd[i] += 0.3f * us_noise2(t * 0.5f, i * 7.0f) * dt;
		}
		float x = st->dr_x[i], y = st->dr_y[i];
		if (x < -0.05f || x > A + 0.05f)
			continue;
		float s = 0.024f, hd = st->dr_hd[i], gl = st->dr_glint[i];
		xf_t T = xf_make(x, y, hd, s);
		float lv = 0.6f + 0.4f * st->lvl_env;
		float wv = ((c->crisp ? 0.45f : 0.3f) + 0.6f * gl) * lv;
		for (int sd = -1; sd <= 1; sd += 2) {
			if (c->crisp) {
				float ax, ay, bx, by;
				xf_pt(&T, 0.15f, 0.0f, &ax, &ay);
				xf_pt(&T, 0.22f, sd * 0.75f, &bx, &by);
				us_line(c, ax, ay, bx, by, 0.001f, wv, US_MAT_LIGHT);
				xf_pt(&T, -0.06f, sd * 0.78f, &bx, &by);
				us_line(c, ax, ay, bx, by, 0.001f, wv * 0.8f, US_MAT_LIGHT);
				continue;
			}
			float fw[] = {0.2f, sd * 0.03f, 0.3f, sd * 0.4f, 0.22f, sd * 0.78f, 0.1f, sd * 0.42f};
			float hw[] = {0.06f, sd * 0.03f, 0.08f, sd * 0.44f, -0.08f, sd * 0.8f, -0.1f, sd * 0.36f};
			shape(c, &T, fw, 4, 0, 0.12f + 0.35f * gl, wv, US_MAT_LIGHT);
			shape(c, &T, hw, 4, 0, 0.1f + 0.3f * gl, wv * 0.85f, US_MAT_LIGHT);
		}
		/* the long abdomen, the thorax, the big eyes */
		float ax, ay, bx, by;
		xf_pt(&T, 0.12f, 0.0f, &ax, &ay);
		xf_pt(&T, -1.0f, 0.0f, &bx, &by);
		if (c->crisp)
			us_line(c, ax, ay, bx, by, 0.001f, 0.85f, US_MAT_ACCENT);
		else {
			us_line(c, ax, ay, bx, by, 0.0024f, 0.6f, US_MAT_ACCENT);
			hl(c, ax, ay, bx, by, 0.9f, US_MAT_ACCENT);
		}
		us_disc(c, ax, ay, s * 0.1f, 0.85f, US_MAT_ACCENT);
		xf_pt(&T, 0.3f, 0.0f, &ax, &ay);
		us_disc(c, ax, ay, s * 0.09f, 0.95f, US_MAT_ACCENT);
		wipe_later(st, x, y, s * 1.05f + 2.0f / c->s, (1u << US_MAT_ACCENT) | (1u << US_MAT_LIGHT));
	}
}

/* ---- lush banks ---------------------------------------------------------------
 * Dense growth drawn as dark-filled masses with a fine lit rim (ink): the fill hides what lies under it, so the
 * layers read in depth. On the pixel grid: solid silhouettes a step above the ground. Everything leans with
 * the gust front as it rolls down the reach (gust_at) and flutters with the ripple. */

/* moss cushions along the lip of both banks: domes, dark, lit on their upper left */
static void moss_banks(us_canvas *c, st_t *st, const us_ctx *ctx, float dens)
{
	float winter = us_world_winter(ctx->w);
	if (st->ice > 0.85f)
		return;
	int crisp = c->crisp;
	float A = st->A;
	int n = (int)((90 + 120 * dens) * (crisp ? 0.6f : 1.0f));
	uint8_t m = winter > 0.6f ? US_MAT_STEM : US_MAT_LEAF;
	float lv = (crisp ? 0.5f : 0.3f) * (1.0f - 0.4f * winter) * (0.8f + 0.25f * st->lvl_env);
	for (int sd = -1; sd <= 1; sd += 2)
		for (int i = 0; i < n; i++) {
			float h1 = hsh(i * 1.37f + sd, 4.2f), h2 = hsh(i * 0.71f, sd * 3.0f + 9.1f), h3 = hsh(i * 2.9f, sd + 17.0f);
			float x = A * (i + h1) / n, cc, h, sl;
			chan(st, x, &cc, &h, &sl);
			float in = inside_at(st, x, (float)sd);
			if (h2 < 0.75f * in) /* the sand bars stay bare */
				continue;
			float r = (0.003f + 0.008f * h3 * h3) * (0.7f + 0.3f * (1.0f - in));
			float y = cc + sd * (h + r * 0.4f + 0.012f * h2 * h1);
			if (y < -0.02f || y > 1.02f)
				continue;
			float sh = 0.55f + 0.45f * shade_at(st, x, y);
			if (crisp) {
				us_disc(c, x, y, r, lv * 0.75f * sh, m);
				us_put(c, (int)((x - r * 0.4f) * c->s), (int)((y - r * 0.4f) * c->s), lv * sh, m);
				continue;
			}
			fill_disc(c, x, y, r, 0.035f * sh, m);
			harc(c, x, y, r, US_PI * (0.9f + 0.2f * h2), US_PI * (1.45f + 0.2f * h1), lv * sh * (0.6f + 0.4f * h3), m);
			if (h2 > 0.6f) /* a few spore capsules standing out of the cushion */
				us_point(c, x - r * 0.3f, y - r * 0.2f, 0.0009f, lv * 1.3f * sh, US_MAT_BLOOM);
		}
}

/* one frond from above: a tapering serrated blade from the crown out to its tip, bending downwind */
static void frond(us_canvas *c, float x, float y, float ang, float L, float bx, float by, float fill, float rim, uint8_t m)
{
	enum { NJ = 8 };
	float pts[2 * (2 * NJ + 1)];
	float dx = cosf(ang), dy = sinf(ang), nx = -dy, ny = dx;
	float sx[NJ], sy[NJ], wd[NJ];
	for (int j = 0; j < NJ; j++) {
		float f = (j + 1.0f) / NJ;
		sx[j] = x + dx * L * f + bx * f * f;
		sy[j] = y + dy * L * f + by * f * f;
		float s = sinf(US_PI * fminf(1.0f, f * 1.08f));
		wd[j] = L * 0.19f * sqrtf(fmaxf(s, 0.0f)) * ((j & 1) ? 1.0f : 0.6f);
	}
	int n = 0;
	pts[2 * n] = x;
	pts[2 * n + 1] = y;
	n++;
	for (int j = 0; j < NJ; j++, n++) {
		pts[2 * n] = sx[j] + nx * wd[j];
		pts[2 * n + 1] = sy[j] + ny * wd[j];
	}
	for (int j = NJ - 2; j >= 0; j--, n++) {
		pts[2 * n] = sx[j] - nx * wd[j];
		pts[2 * n + 1] = sy[j] - ny * wd[j];
	}
	fill_poly(c, pts, n, fill, m);
	if (rim > 0) {
		pts[2 * n] = pts[0];
		pts[2 * n + 1] = pts[1];
		hpoly(c, pts, n + 1, rim, m);
		if (!c->crisp) /* the midrib */
			hl(c, x, y, sx[NJ - 2], sy[NJ - 2], rim * 0.55f, m);
	}
}

/* fern rosettes (shuttlecocks from above) along both banks, under and between the trees */
static void ferns(us_canvas *c, st_t *st, const us_ctx *ctx, float dens)
{
	float winter = us_world_winter(ctx->w), autumn = us_world_season_w(ctx->w, 2);
	float alive = 1.0f - us_smooth(0.5f, 0.9f, winter);
	if (alive < 0.05f)
		return;
	int crisp = c->crisp;
	float A = st->A, t = (float)ctx->t;
	int n = (int)(10 + 18 * dens);
	uint8_t m = autumn > 0.6f ? US_MAT_EARTH : US_MAT_LEAF;
	float fill = crisp ? 0.46f : 0.03f, rim = (crisp ? 0.64f : 0.34f) * (0.8f + 0.3f * st->lvl_env) * (0.6f + 0.4f * alive);
	for (int sd = 0; sd < 2; sd++)
		for (int i = 0; i < n; i++) {
			float h1 = hsh(i * 3.1f + sd * 7.0f, 2.2f), h2 = hsh(i * 1.7f, sd + 5.5f), h3 = hsh(i * 0.37f, sd + 11.0f);
			float x0 = A * (i + 0.15f + 0.7f * h1) / n, x, y;
			land_xy(st, sd, x0, -0.004f + 0.034f * h2, &x, &y);
			if (y < -0.04f || y > 1.04f)
				continue;
			float L = (0.019f + 0.017f * h3) * (0.55f + 0.45f * alive);
			int K = 5 + (int)(3.0f * h2);
			float g = gust_at(st, x) * 1.7f;
			float sh = 0.6f + 0.4f * shade_at(st, x, y);
			for (int k = 0; k < K; k++) {
				float an = h1 * 30.0f + k * US_TAU / K + 0.3f * (hsh(k, i + 0.5f) - 0.5f);
				/* idle breathing, the gust's push downwind, and the ripple's flutter across the frond */
				float sw = 0.12f * sinf(st->drift * 1.3f + h3 * 20.0f + k) + 6.0f * st->rat * sinf(k * 2.3f + h1 * 9.0f);
				float bx = (st->wdx * g - sinf(an) * sw) * L, by = (st->wdy * g + cosf(an) * sw) * L;
				frond(c, x, y, an, L, bx, by, fill * sh, rim * sh, m);
			}
			(void)t;
		}
}

/* a weeping willow from above: a domed crown of leaf clumps with curtains of hanging strands spilling out all
 * round it, longest on the water side, where the tips trail in the current. The gust front sweeps the
 * curtains downwind as it passes; the ripple sets the strands trembling. */
static void willow(us_canvas *c, st_t *st, const us_ctx *ctx, float x, float y, float R, float side, float seed)
{
	int crisp = c->crisp;
	float winter = us_world_winter(ctx->w), autumn = us_world_season_w(ctx->w, 2);
	float leafy = 1.0f - us_smooth(0.55f, 0.9f, winter);
	uint8_t m = autumn > 0.6f ? US_MAT_LIGHT : leafy < 0.4f ? US_MAT_STEM : US_MAT_LEAF;
	enum { NS = 34, NSEG = 5 };
	float lit = (crisp ? 0.66f : 0.4f) * (0.75f + 0.25f * ctx->w->daylight) * (0.82f + 0.3f * st->lvl_env) * (1.0f + 0.2f * st->ri);
	float sp = st->speed;
	float gx = gust_at(st, x) * 1.1f;
	/* the crown sways as one with the gust: the strands hang from where it is now */
	float cx = x + st->wdx * gx * R * 0.25f, cy = y + st->wdy * gx * R * 0.25f;
	carve_crown(c, x + R * 0.36f, y + R * 0.32f, R * 0.9f, crisp ? 0.8f : 0.5f); /* its shadow, down-right */
	float env[2 * NS];
	float sx[NS][NSEG + 1], sy[NS][NSEG + 1];
	for (int k = 0; k < NS; k++) {
		float hk = hsh(k * 1.3f, seed), hk2 = hsh(k * 2.7f, seed + 3.0f), hk3 = hsh(k * 0.77f, seed + 5.0f);
		float th = (k + 0.7f * (hk - 0.5f)) * (US_TAU / NS);
		float dx = cosf(th), dy = sinf(th);
		float water = us_sat(-dy * side); /* how much this strand reaches out over the water */
		float r0 = R * (0.38f + 0.2f * hk2);
		float L = R * (0.42f + 0.38f * hk) * (1.0f + 0.7f * water) * (0.6f + 0.4f * leafy);
		float curl = (hk3 - 0.5f) * 0.6f; /* each curtain hangs with its own twist */
		for (int j = 0; j <= NSEG; j++) {
			float f = (float)j / NSEG, rr = r0 + L * f;
			float a2 = th + curl * f * f;
			float px = cx + cosf(a2) * rr, py = cy + sinf(a2) * rr;
			float g = gust_at(st, px) * R * 1.4f * f * f;
			float sw = R * f * (0.05f * sinf(st->drift * 1.4f + th * 3.0f + hk * 7.0f) + 1.6f * st->rat * sinf(k * 2.1f + f * 3.0f));
			px += st->wdx * g - dy * sw;
			py += st->wdy * g + dx * sw;
			/* over the water the tips are dragged downstream by the current */
			float cc, h, sl;
			chan(st, px, &cc, &h, &sl);
			if (fabsf(py - cc) < h)
				px += (0.01f + 0.5f * sp) * R * 2.0f * f * f * f;
			sx[k][j] = px;
			sy[k][j] = py;
		}
		env[2 * k] = us_lerp(cx, sx[k][NSEG], 0.8f);
		env[2 * k + 1] = us_lerp(cy, sy[k][NSEG], 0.8f);
	}
	/* the curtain: one dark mass under the strands, hiding what is beneath (lobed, one lobe per curtain) */
	fill_poly(c, env, NS, crisp ? 0.36f * (0.6f + 0.4f * leafy) : 0.028f, m);
	for (int k = 0; k < NS; k++)
		fill_disc(c, us_lerp(env[2 * k], sx[k][NSEG], 0.6f), us_lerp(env[2 * k + 1], sy[k][NSEG], 0.6f), R * 0.11f,
			  crisp ? 0.36f * (0.6f + 0.4f * leafy) : 0.028f, m);
	for (int k = 0; k < NS; k++) {
		float hk = hsh(k * 1.3f, seed);
		float pts[2 * (NSEG + 1)];
		for (int j = 0; j <= NSEG; j++) {
			pts[2 * j] = sx[k][j];
			pts[2 * j + 1] = sy[k][j];
		}
		float v = lit * (0.7f + 0.4f * hk);
		if (crisp) {
			if (k % 3 == 0)
				us_polyline(c, pts + 4, NSEG - 1, 0.001f, v, m);
			continue;
		}
		hpoly(c, pts, NSEG + 1, v, m);
		/* fine strands either side of the main one, the curtain's texture */
		for (int q = (k & 1) ? -1 : 1, nq = 0; nq < 1; nq++) {
			float o = q * R * 0.035f;
			float px = sx[k][1], py = sy[k][1];
			for (int j = 2; j <= NSEG; j++) {
				float ax = sx[k][j] - sx[k][j - 1], ay = sy[k][j] - sy[k][j - 1];
				float al = sqrtf(ax * ax + ay * ay) + 1e-6f;
				float qx = sx[k][j] - ay / al * o, qy = sy[k][j] + ax / al * o;
				hl(c, px, py, qx, qy, v * 0.55f, m);
				px = qx;
				py = qy;
			}
		}
		/* a tip trailing in the water draws a thin wake downstream */
		float cc, h, sl, tx = sx[k][NSEG], ty = sy[k][NSEG];
		chan(st, tx, &cc, &h, &sl);
		if (fabsf(ty - cc) < h * 0.95f && st->ice < 0.5f && (k & 1)) {
			float wl = 0.006f + 0.05f * sp;
			hl(c, tx, ty, tx + wl, ty - wl * 0.25f, 0.2f + 0.35f * st->kglow, US_MAT_WATER);
			hl(c, tx, ty, tx + wl, ty + wl * 0.25f, 0.2f + 0.35f * st->kglow, US_MAT_WATER);
		}
	}
	/* the crown: domed leaf clumps, lit from the upper left, swaying with the gust */
	if (leafy > 0.05f) {
		lobe_t lb[NLOBE];
		int nl = 0;
		lb[nl++] = (lobe_t){0.0f, 0.0f, 0.3f, 0.5f};
		for (int k = 0; k < 7 && nl < NLOBE; k++) {
			float th = seed + k * US_TAU / 7.0f, hk = hsh(k, seed + 1.0f);
			float lr = 0.18f + 0.07f * hk, dd = 0.42f - lr * 0.5f;
			lb[nl++] = (lobe_t){cosf(th) * dd, sinf(th) * dd, lr, 0.2f + 0.15f * hk};
		}
		for (int k = 0; k < 6 && nl < NLOBE; k++) {
			float th = seed * 1.7f + k * US_TAU / 6.0f + 0.4f, hk = hsh(k, seed + 2.0f);
			lb[nl++] = (lobe_t){cosf(th) * 0.22f, sinf(th) * 0.22f, 0.14f + 0.05f * hk, 0.42f + 0.1f * hk};
		}
		float gl = gust_at(st, x) * 0.9f;
		canopy(c, st, lb, nl, x, y, R, gl * st->wdx + 1.4f * st->rat, gl * st->wdy, lit * (crisp ? 1.45f : 1.15f) * leafy, leafy, m,
		       0, 0, 1.0f);
	}
}

/* the willows: the great old one leaning out over the reach (the focal point), and a few more along the banks */
static void willows(us_canvas *c, st_t *st, const us_ctx *ctx, float dens)
{
	float A = st->A;
	int n = 1 + (int)(0.6f + 2.6f * dens + 0.5f);
	for (int i = 0; i < n; i++) {
		float u, side, R;
		if (i == 0) {
			u = st->wl_u;
			side = hsh(st->seed_off, 7.0f) < 0.5f ? -1.0f : 1.0f;
			R = 0.105f;
		} else {
			float gu = 0.17f + 0.381966f * i;
			u = gu - floorf(gu);
			if (fabsf(u - st->wl_u) < 0.14f)
				u = u + (u < st->wl_u ? -0.14f : 0.14f);
			side = (i & 1) ? -1.0f : 1.0f;
			R = 0.055f + 0.025f * hsh(i, st->seed_off);
		}
		float x = u * A, cc, h, sl;
		chan(st, x, &cc, &h, &sl);
		float hbk = st->hb[(int)(us_clampf(u, 0, 1) * (NX - 1))];
		float y = cc + side * (hbk + R * (i == 0 ? 0.12f : 0.25f));
		if (x < -R || x > A + R)
			continue;
		willow(c, st, ctx, x, y, R, side, st->seed_off + i * 13.0f);
	}
}

static void frame(void *sp, const us_ctx *ctx, us_canvas *c)
{
	st_t *st = sp;
	const us_audio *a = ctx->a;
	us_world *w = ctx->w;
	float dt = ctx->dt, A = ctx->aspect, t = (float)ctx->t;
	float dens = ctx->p->density;
	float winter = us_world_winter(w), autumn = us_world_season_w(w, 2), spring = us_world_season_w(w, 0);
	us_rng *r = &st->rng;

	if (!st->inited)
		init_scene(st, ctx);

	/* ---- drivers ---- */
	st->ice = us_approach(st->ice, us_smooth(0.55f, 0.95f, winter), 6.0f, dt);
	/* the flow: gusts (kick + low end) lean every plant downwind in a front that rolls down the reach and
	 * lift the light in the water; ripples (snare + mids) flutter the leaves and shake drops onto the water;
	 * shimmer (hats + air) glitters on the ripple crests. All springs with momentum (core flow signals). */
	st->gu = us_sat((a->gust - 0.06f) * 1.06f);
	/* the gust's push: how far it has risen above its own running level (a kick's swell, easing off as the
	 * level catches up), so each new push stands out from the steady flow */
	st->gslow = us_approach(st->gslow, a->gust, 0.9f, ctx->real_dt);
	st->gk = us_approach(st->gk, us_sat((a->gust - st->gslow) * 3.0f), 0.1f, ctx->real_dt);
	st->ri = us_sat((a->ripple - 0.06f) * 1.06f);
	st->shm = us_sat((a->shimmer - 0.06f) * 1.06f);
	st->drift = (float)fmod(a->drift, 10000.0);
	st->bow = 0.24f * st->gu * (0.75f + 0.25f * fabsf(a->gust_dir));
	st->rat = 0.075f * st->ri * sinf(t * 7.0f) * (0.6f + 0.4f * sinf(t * 2.3f + 1.0f));
	{ /* the wind blows mostly down the valley, leaning toward one bank or the other */
		float th = 0.75f * a->gust_dir;
		st->wdx = cosf(th);
		st->wdy = sinf(th);
	}
	st->swell_env = us_approach(st->swell_env, us_sat(0.7f * a->bass + 0.6f * st->gu + 0.3f * a->sub), 0.35f, ctx->real_dt);
	float wl = w->water_level;
	/* the water edge only follows the slow phrase swell: bass is shown as current, not as a pulsing
	 * bank (a pulsing edge smears into a glow under the trails) */
	float w_target = 0.085f + 0.13f * wl + 0.02f * a->swell;
	st->width = us_approach(st->width, w_target, 4.0f, dt);
	/* the floodplain terraces follow the water level only slowly; bass swells the water over them */
	st->bank_w = us_approach(st->bank_w, 0.085f + 0.13f * wl + 0.03f, 25.0f, dt);
	float s_target = (0.05f + 0.09f * wl + 0.14f * us_sat(0.6f * a->mid + 0.4f * a->lowmid) + 0.06f * a->level +
			  0.05f * st->swell_env + 0.1f * us_sat(a->flow - 0.06f)) *
			 (1.0f - 0.35f * st->ice);
	st->speed = us_approach(st->speed, s_target, 0.8f, dt);
	st->flow_t += dt * (0.3f + 4.0f * st->speed);
	float wind = us_sat(0.2f * w->wind + 0.6f * a->high + 0.3f * a->air + 0.5f * (a->flow - 0.06f));
	st->wind_t += dt * (0.5f + 2.0f * wind);
	st->hi_env = us_approach(st->hi_env, us_sat(0.8f * a->high + 0.3f * a->air), 0.25f, ctx->real_dt);
	st->lm_env = us_approach(st->lm_env, us_sat(0.75f * a->lowmid + 0.5f * a->sub), 0.3f, ctx->real_dt);
	st->sun = us_approach(st->sun, a->swell, 2.5f, dt);
	/* the gust's light in the water: it swells with the low end and ebbs with it */
	st->kglow = us_approach(st->kglow, us_sat(0.9f * st->gu + 0.8f * st->gk), 0.08f, ctx->real_dt);
	st->lvl_env = us_approach(st->lvl_env, us_sat(1.05f * a->level + 0.1f * a->swell - 0.1f), 0.4f, ctx->real_dt);
	/* the duck's fright: a snare startles her; her wings beat up and settle (never a one-frame flash) */
	st->startle = us_approach(st->startle, 0.0f, 0.35f, ctx->real_dt);
	st->flap = us_approach(st->flap, st->startle, st->startle > st->flap ? 0.06f : 0.2f, ctx->real_dt);
	st->leap_cd -= dt;
	st->startle_cd -= dt;

	us_world_add(w, &w->moisture, 0.0012f * (0.25f + a->level) * (1.0f - 0.7f * st->ice), dt);

	build_channel(st, A, t);
	build_grid(st, A, t);

	/* ---- surges: every kick sends a pulse of faster, brighter water downstream ---- */
	if (a->kick_hit && st->nsg < MAX_SURGE) {
		surge_t *g = &st->sg[st->nsg++];
		/* the bore rises somewhere in the upper reach and rolls down from there */
		g->x = us_randr(r, -0.05f, 0.45f) * A;
		g->amp = us_sat(0.45f + 0.7f * a->kick);
		g->grow = 0.0f;
	}
	memset(st->sgx, 0, sizeof(st->sgx));
	for (int k = 0; k < st->nsg;) {
		surge_t *g = &st->sg[k];
		g->x += (0.45f + 2.6f * st->speed) * dt;
		g->amp *= expf(-dt * 1.6f * g->grow);
		g->grow = fminf(1.0f, g->grow + ctx->real_dt / 0.5f); /* it rises over half a second */
		if (g->x > A + 0.25f || g->amp < 0.04f) {
			*g = st->sg[--st->nsg];
			continue;
		}
		for (int i = 0; i < NX; i++) {
			float d = (A * i / (NX - 1) - g->x) / 0.085f;
			if (d > -3.0f && d < 3.0f)
				/* steep front, longer tail: a bore rolling downstream */
				st->sgx[i] += g->amp * g->grow * g->grow * (3.0f - 2.0f * g->grow) * expf(-d * d * (d > 0 ? 2.0f : 0.5f));
		}
		k++;
	}
	/* and the gust itself runs down the reach as broad current fronts on the surface */
	for (int i = 0; i < NX; i++) {
		float x = A * i / (NX - 1);
		float fr = 0.5f + 0.5f * sinf(x * 4.0f - st->drift * 3.0f);
		st->sgx[i] = us_sat(st->sgx[i] + 0.8f * st->gu * fr * fr);
	}
	st->nrocks = 2 + (int)(dens * 4.0f + 0.5f);
	if (st->nrocks > MAX_ROCKS)
		st->nrocks = MAX_ROCKS;
	for (int k = 0; k < st->nrocks; k++) {
		float x = st->rk[k].u * A, cc, h, s;
		chan(st, x, &cc, &h, &s);
		float lat = st->rk[k].s * (1.0f - 0.2f * st->ice);
		st->rock_x[k] = x;
		st->rock_y[k] = cc + lat * h;
	}

	/* ---- eddies: steady shedding + onset bursts ---- */
	float hit = fmaxf(a->onset, a->kick);
	/* each hit sheds a strong eddy pair behind one stone */
	int burst_rock = ((a->kick_hit || a->snare_hit) && us_rand(r) < 0.45f + 0.55f * hit) ? (int)(us_rand(r) * st->nrocks) : -1;
	for (int k = 0; k < st->nrocks; k++) {
		rock_t *rk = &st->rk[k];
		rk->shed_t -= dt * (0.25f + 3.0f * st->speed);
		int burst = k == burst_rock;
		if ((rk->shed_t <= 0 || burst) && st->nv < MAX_VORT) {
			float cc, h, s;
			chan(st, st->rock_x[k], &cc, &h, &s);
			float inv = 1.0f / sqrtf(1 + s * s), dx = inv, dy = s * inv;
			rk->sign = -rk->sign;
			float R = rk->r;
			vort_t *v = &st->vt[st->nv++];
			v->x = st->rock_x[k] + dx * R * 1.7f - dy * rk->sign * R * 0.7f;
			v->y = st->rock_y[k] + dy * R * 1.7f + dx * rk->sign * R * 0.7f;
			v->core = R * us_randr(r, 0.8f, 1.3f) * (burst ? 1.25f : 1.0f);
			float strength = burst ? (1.1f + 1.4f * hit) : 0.8f;
			v->g = rk->sign * 9.0f * st->speed * v->core * strength;
			v->life = burst ? us_randr(r, 2.5f, 4.5f) : us_randr(r, 2.0f, 3.5f);
			v->age = 0;
			if (rk->shed_t <= 0)
				rk->shed_t = us_randr(r, 0.8f, 1.6f);
		}
	}
	for (int k = 0; k < st->nv;) {
		vort_t *v = &st->vt[k];
		v->age += dt;
		float cc, h, s;
		chan(st, v->x, &cc, &h, &s);
		float inv = 1.0f / sqrtf(1 + s * s);
		v->x += inv * st->speed * 0.75f * dt;
		v->y += s * inv * st->speed * 0.75f * dt + (cc - v->y) * 0.05f * dt;
		v->core += dt * 0.0025f;
		if (v->age > v->life || v->x > A + 0.1f) {
			*v = st->vt[--st->nv];
			continue;
		}
		k++;
	}

	/* ---- floaters: wipe last frame's drawing so they glide instead of smearing ---- */
	for (int i = 0; i < st->nf; i++)
		if (st->fl[i].dr_ > 0)
			wipe_disc(c, st->fl[i].dx_, st->fl[i].dy_, st->fl[i].dr_, flt_mat[st->fl[i].kind]);
	glitter_wipe(c, st);
	for (int i = 0; i < st->nwp; i++)
		for (int m = 0; m < 8; m++)
			if (st->wp_m[i] & (1u << m))
				wipe_disc(c, st->wp_x[i], st->wp_y[i], st->wp_r[i], (uint8_t)m);
	st->nwp = 0;

	/* ---- land (crisp fill: a patchwork of fields) + water fill ---- */
	st->shade_t += dt * (0.012f + 0.04f * wind + 0.03f * a->swell);
	build_land_grids(st);
	land_fill(c, st, ctx);
	water_fill(c, st, ctx);

	/* ---- banks: water edge + terraced contours (the floodplain remembers higher water) ---- */
	{
		float top[2 * NX], bot[2 * NX];
		/* the water's edge: a soft lip, brighter where the sand shelves in */
		for (int i = 0; i < NX; i++) {
			float x = A * i / (NX - 1);
			top[2 * i] = x;
			top[2 * i + 1] = st->cy[i] - st->hw[i];
			bot[2 * i] = x;
			bot[2 * i + 1] = st->cy[i] + st->hw[i];
		}
		if (ctx->crisp) {
			us_polyline(c, top, NX, 0.0017f, 0.36f, US_MAT_EARTH);
			us_polyline(c, bot, NX, 0.0017f, 0.36f, US_MAT_EARTH);
		} else {
			hpoly(c, top, NX, 0.3f, US_MAT_EARTH);
			hpoly(c, bot, NX, 0.3f, US_MAT_EARTH);
		}
		/* pebbles and shingle: thick on the sandbars, a scatter along the muddy lip */
		if (st->ice < 0.7f)
			for (int i = 0; i < 3 * NX; i++) {
				float hx = hsh(i * 0.37f, st->seed_off), hy = hsh(i * 1.71f, 3.0f), hr = hsh(i * 2.9f, 8.0f);
				float side = (i & 1) ? 1.0f : -1.0f;
				float x = A * (i + hx) / (3 * NX), cc, h, sl;
				chan(st, x, &cc, &h, &sl);
				float in = inside_at(st, x, side);
				if (hr > 0.12f + 0.75f * in)
					continue;
				float dw = (0.004f + 0.038f * in) * hy * hy;
				float y = cc + side * (h + dw + 0.0015f);
				float pr = (0.0011f + 0.0016f * hr) * (1.0f - 0.5f * hy);
				float pv = (0.3f + 0.25f * hx) * (1.0f - st->ice);
				if (ctx->crisp)
					us_put(c, (int)(x * c->s), (int)(y * c->s), pv + 0.25f, US_MAT_EARTH);
				else {
					us_disc(c, x, y, pr, pv * 0.8f, US_MAT_EARTH);
					us_point(c, x - pr * 0.3f, y - pr * 0.3f, pr * 0.4f, pv * 1.3f, US_MAT_EARTH);
				}
			}
		/* shallow line just inside the water */
		for (int i = 0; i < NX; i++) {
			float x = A * i / (NX - 1);
			float o = st->hw[i] * (0.86f - 0.28f * st->ice) + 0.003f * us_noise2(x * 9.0f, t * 0.4f);
			top[2 * i] = x;
			top[2 * i + 1] = st->cy[i] - o;
			bot[2 * i] = x;
			bot[2 * i + 1] = st->cy[i] + o;
		}
		float sv = 0.12f + 0.5f * st->ice;
		hpoly(c, top, NX, sv, st->ice > 0.3f ? US_MAT_ACCENT : US_MAT_WATER);
		hpoly(c, bot, NX, sv, st->ice > 0.3f ? US_MAT_ACCENT : US_MAT_WATER);
		/* white water along the margins: broken foam lines drifting with the current, livelier when it runs */
		if (st->ice < 0.6f) {
			float fv = (0.12f + 0.9f * st->speed + (ctx->crisp ? 0.6f : 0.2f) * st->kglow) * (1.0f - st->ice);
			for (int side = -1; side <= 1; side += 2) {
				float px = 0, py = 0;
				for (int i = 0; i < NX; i++) {
					float x = A * i / (NX - 1);
					float o = st->hw[i] * (0.93f + 0.03f * us_noise2(x * 7.0f, side * 3.0f + t * 0.3f));
					float y = st->cy[i] + side * o;
					float n = us_noise2(x * 11.0f - st->flow_t * 0.9f, side * 5.3f + st->seed_off);
					float v = fv * us_smooth(0.1f, 0.6f, n) * (0.6f + 0.6f * st->sgx[i]);
					if (i > 0 && v > 0.03f)
						hl(c, px, py, x, y, fminf(v, 0.75f), US_MAT_WATER);
					px = x;
					py = y;
				}
			}
		}
		/* shelf ice hatching in winter */
		if (st->ice > 0.05f) {
			/* irregular frost fractures between the bank and the ice edge */
			for (int i = 0; i < NX; i++) {
				float x = A * i / (NX - 1);
				float h = st->hw[i];
				float d = h * 0.28f * st->ice;
				for (int side = -1; side <= 1; side += 2) {
					float h1 = sinf(i * 12.9898f + side * 4.1f) * 43758.5453f;
					h1 -= floorf(h1);
					if (h1 < 0.5f)
						continue;
					float h2 = h1 * 7.31f - floorf(h1 * 7.31f), h3 = h1 * 13.7f - floorf(h1 * 13.7f);
					float L = d * (0.3f + 0.7f * h2);
					float ang = (h3 - 0.5f) * 1.4f;
					float y0 = st->cy[i] + side * h;
					hl(c, x, y0, x + sinf(ang) * L, y0 - side * cosf(ang) * L, 0.32f * st->ice, US_MAT_ACCENT);
				}
			}
		}
	}

	/* ---- riverside grass tufts (snow-dusted in winter), then the fields beyond ---- */
	{
		int nt = (int)(MAX_TUFTS * (0.3f + 0.7f * dens));
		float leafy = 1.0f - 0.7f * winter;
		for (int i = 0; i < nt; i++) {
			tuft_t *q = &st->tf[i];
			float x, y;
			land_xy(st, i & 1, q->u * A, 0.004f + q->y * (D0 - 0.01f), &x, &y);
			float sz = 0.006f * q->sz;
			float sw = us_noise2(x * 2.0f - st->wind_t * 0.5f, y * 3.0f) * wind * 0.5f;
			uint8_t m = winter > 0.6f ? US_MAT_ACCENT : US_MAT_LEAF;
			float v = (0.2f + 0.12f * q->sz) * (0.6f + 0.4f * leafy) + 0.12f * winter;
			for (int b = -1; b <= 1; b++) {
				float ang = -US_PI * 0.5f + b * 0.55f + sw;
				hl(c, x, y, x + cosf(ang) * sz, y + sinf(ang) * sz, v, m);
			}
		}
	}
	/* a sharp, big hit startles one flock */
	if (a->beat && a->onset > 0.7f && st->startle_cd <= 0 && st->nde > 0 && us_rand(r) < 0.4f) {
		const deer_t *s0 = &st->de[(int)(us_rand(r) * st->nde * (0.4f + 0.6f * dens))];
		/* they bolt together, roughly toward open grass in the middle of their field */
		float bolt = atan2f(0.5f - s0->q, 0.5f - s0->p) + us_randr(r, -0.8f, 0.8f);
		for (int i = 0; i < st->nde; i++) {
			deer_t *q = &st->de[i];
			if (q->side == s0->side && q->col == s0->col && q->band == s0->band) {
				q->flee = 1.0f;
				q->hd = bolt + 0.35f * us_randn(r);
			}
		}
		st->startle_cd = 4.0f;
	}
	draw_land(c, st, ctx, wind, st->swell_env);
	moss_banks(c, st, ctx, dens);
	ferns(c, st, ctx, dens);

	/* ---- stones + bow waves ---- */
	for (int k = 0; k < st->nrocks; k++) {
		rock_t *rk = &st->rk[k];
		float x = st->rock_x[k], y = st->rock_y[k];
		float cc, h, s;
		chan(st, x, &cc, &h, &s);
		float ang = atanf(s);
		draw_rock(c, ctx->crisp, rk, x, y, 0.72f, 1.0f);
		if (!ctx->crisp)
			draw_rock(c, 0, rk, x - rk->r * 0.15f, y - rk->r * 0.15f, 0.3f, 0.55f);
		if (st->ice > 0.4f) /* snow cap */
			draw_rock(c, ctx->crisp, rk, x - rk->r * 0.1f, y - rk->r * 0.2f, 0.55f * st->ice, 0.5f);
		/* standing waves upstream: arcs facing into the current, brighter when fast */
		float sg = surge_at(st, x);
		float bw = us_sat(st->speed * 5.0f + sg + 0.6f * st->kglow);
		/* the pillow of water piled against the stone: more crests, pushed further out, when a surge hits */
		int nq = 3 + (int)(2.0f * sg + 0.5f);
		for (int q = 0; q < nq; q++) {
			float rr = rk->r * (1.35f + (0.38f + 0.12f * sg) * q) + 0.002f * sinf(t * (6.0f + 6.0f * sg) + q * 2.0f);
			float spread = 1.15f - 0.15f * q + 0.2f * sg;
			float av = (0.55f - 0.1f * q) * (0.4f + 0.6f * bw);
			if (ctx->crisp)
				us_arc(c, x, y, rr, ang + US_PI - spread, ang + US_PI + spread, 0.001f, av, US_MAT_WATER);
			else
				harc(c, x, y, rr, ang + US_PI - spread, ang + US_PI + spread, av * 1.1f, US_MAT_WATER);
		}
		/* white water: foam peels off both shoulders of the stone and rides the wake */
		float frate = (1.5f + 14.0f * st->speed + 30.0f * sg) * (0.4f + 0.8f * dens);
		st->foam_acc += frate * dt;
		while (st->foam_acc >= 1.0f) {
			st->foam_acc -= 1.0f;
			if (st->nfm >= MAX_FOAM)
				continue;
			foam_t *f = &st->fm[st->nfm++];
			float side = us_rand(r) < 0.5f ? -1.0f : 1.0f;
			float th = ang + US_PI + side * us_randr(r, 0.5f, 1.4f);
			float rr = rk->r * us_randr(r, 1.05f, 1.35f);
			f->u = (x + cosf(th) * rr * 1.15f) / A;
			f->y = y + sinf(th) * rr;
			f->pu = f->u;
			f->py = f->y;
			f->life = 1.0f;
			f->decay = us_randr(r, 0.35f, 0.9f);
		}
	}

	/* ---- foam flecks ---- */
	for (int i = 0; i < st->nfm;) {
		foam_t *f = &st->fm[i];
		float x = f->u * A, vx, vy, fo;
		flow(st, x, f->y, t, &vx, &vy, &fo);
		float sg = surge_at(st, x);
		f->pu = f->u;
		f->py = f->y;
		x += vx * (1.0f + 0.9f * sg) * dt;
		f->y += vy * (1.0f + 0.9f * sg) * dt;
		f->u = x / A;
		f->life -= dt * f->decay;
		if (f->life <= 0 || x > A + 0.02f) {
			*f = st->fm[--st->nfm];
			continue;
		}
		float v = (0.42f + 0.4f * st->kglow) * us_sat(f->life * 1.6f) * (1.0f - 0.3f * st->ice);
		if (ctx->crisp)
			us_point(c, x, f->y, 0.001f, v, US_MAT_WATER);
		else
			hl(c, f->pu * A, f->py, x, f->y, v, US_MAT_WATER);
		i++;
	}

	/* ---- water-crowfoot: weed beds streaming in the current, waving with the low-mids and sub ---- */
	{
		st->weed_amp = st->lm_env;
		st->weed_t_ += dt * (1.2f + 16.0f * st->speed);
		int nw = 3 + (int)(dens * (MAX_WEED - 3) + 0.5f);
		float fl = (1.0f - winter) * us_smooth(0.3f, 0.7f, spring + us_world_season_w(w, 1));
		float wamp = 0.0025f + 0.009f * st->weed_amp;
		float wv = 0.2f * (1.0f - 0.5f * st->ice);
		for (int i = 0; i < nw && i < MAX_WEED; i++) {
			weed_t *wb = &st->wd[i];
			float x0 = wb->u * A, cc, h, sl;
			chan(st, x0, &cc, &h, &sl);
			float inv = 1.0f / sqrtf(1.0f + sl * sl), dx = inv, dy = sl * inv;
			for (int k = 0; k < wb->n; k++) {
				float rx = x0 + (k - wb->n * 0.5f) * 0.011f, ry = cc + (wb->s + (k - wb->n * 0.5f) * 0.09f) * h;
				int clear = fabsf((ry - cc) / h) < 0.75f;
				for (int m = 0; m < st->nrocks && clear; m++) {
					float ddx = rx - st->rock_x[m], ddy = ry - st->rock_y[m];
					if (ddx * ddx + ddy * ddy < 9.0f * st->rk[m].r * st->rk[m].r)
						clear = 0;
				}
				if (!clear)
					continue;
				float pts[2 * 8], L = wb->len * (0.75f + 0.25f * sinf(wb->ph + k * 2.1f));
				for (int j = 0; j < 8; j++) {
					float f = j / 7.0f;
					float lat = wamp * f * sinf(st->weed_t_ - j * 0.95f + wb->ph + k * 1.3f);
					pts[2 * j] = rx + dx * L * f - dy * lat;
					pts[2 * j + 1] = ry + dy * L * f + dx * lat;
				}
				if (ctx->crisp)
					us_polyline(c, pts, 8, 0.001f, 0.3f * (1.0f - 0.5f * st->ice), US_MAT_LEAF);
				else
					hpoly(c, pts, 8, wv * (1.0f - 0.3f * (k & 1)), US_MAT_LEAF);
				/* in spring and summer the white flowers float on the surface */
				if (fl > 0.05f && (k & 1) == 0) {
					if (ctx->crisp)
						us_put(c, (int)(pts[10] * c->s), (int)(pts[11] * c->s), 0.55f * fl, US_MAT_BLOOM);
					else {
						us_point(c, pts[10], pts[11], 0.0011f, 0.42f * fl, US_MAT_BLOOM);
						us_point(c, pts[14], pts[15], 0.0009f, 0.32f * fl, US_MAT_BLOOM);
					}
				}
			}
		}
	}

	/* ---- streamline particles ---- */
	/* fewer, finer lines than a fill: the current reads as threads over the dark body of the water */
	int want = 320 + (int)(dens * 1500.0f);
	if (ctx->crisp) /* a 1px streak covers far more of a low-res canvas */
		want = (450 + (int)(dens * 2300.0f)) * 9 / 20;
	if (want > MAX_P)
		want = MAX_P;
	while (st->np < want) {
		prt_t *q = &st->p[st->np++];
		respawn(st, q, 0);
		q->age = us_rand(r) * q->life * 0.8f;
	}
	if (st->np > want)
		st->np = want;
	float vnorm = 1.0f / (0.05f + st->speed * 1.6f);
	float fl_lift = 0.45f + 0.6f * st->lvl_env + 0.45f * us_sat((a->flow - 0.06f) * 1.3f) + 0.2f * st->gu;
	float energy = us_smooth(0.06f, 0.3f, st->speed);
	float ice_lim = 0.98f - 0.28f * st->ice;
	for (int i = 0; i < st->np; i++) {
		prt_t *q = &st->p[i];
		float x = q->u * A, y = q->y;
		float vx, vy, foam;
		flow(st, x, y, t, &vx, &vy, &foam);
		float sg = surge_at(st, x);
		float vx2 = vx * (1.0f + 1.8f * sg), vy2 = vy * (1.0f + 1.8f * sg);
		float nxp = x + vx2 * dt, nyp = y + vy2 * dt;
		q->age += dt;
		float cc, h, s;
		chan(st, nxp, &cc, &h, &s);
		float lat = (nyp - cc) / h;
		int dead = q->age > q->life || nxp > A + 0.02f || nxp < -0.05f || fabsf(lat) > ice_lim;
		for (int k = 0; k < st->nrocks && !dead; k++) {
			float dx = nxp - st->rock_x[k], dy = nyp - st->rock_y[k];
			if (dx * dx + dy * dy < st->rk[k].r * st->rk[k].r * 0.85f)
				dead = 1;
		}
		if (dead) {
			respawn(st, q, nxp > A ? 0.7f : 0.0f);
			continue;
		}
		float sp = sqrtf(vx2 * vx2 + vy2 * vy2) * vnorm;
		float fade = us_sat(q->age / 0.35f) * us_sat((q->life - q->age) / 0.5f);
		float l2 = us_sat(lat * lat);
		float v;
		if (ctx->crisp)
			/* on the coarse grid the current is a calm grain: speed barely changes a streak's step, the eddies'
			 * white water and the drums still do */
			v = (0.14f + 0.1f * us_sat(sp) + 0.1f * energy + 0.45f * us_sat(foam) + 0.22f * sg + 0.47f * st->kglow + 0.3f * st->lvl_env) * fade;
		else /* the deep channel stays dark; the shallows, the surge and white water catch the light */
			v = (0.07f + 0.11f * us_sat(sp) + 0.08f * energy + 0.16f * st->lvl_env + 0.4f * us_sat(foam) + 0.42f * sg +
			     0.14f * st->kglow + 0.1f * st->ri) *
			    (0.55f + 0.45f * l2) * fade;
		v *= 0.25f + 0.75f * shade_at(st, x, y); /* cloud shadows slide over the water too */
		v *= fl_lift; /* the current catches more light as the music flows */
		v *= (1.0f - 0.35f * st->ice) * (ctx->crisp ? 0.85f : 1.0f);
		float px = q->u * A, py = q->y;
		q->pu = q->u;
		q->py = q->y;
		q->u = nxp / A;
		q->y = nyp;
		if (v > 0.02f)
			hl(c, px, py, nxp, nyp, v, US_MAT_WATER);
	}

	/* ---- shimmer: the sun flashes off a scatter of ripple crests, more of them the brighter the hats ---- */
	if (st->np > 0 && st->ice < 0.9f) {
		float sunv = 0.55f + 0.45f * w->daylight;
		st->glit_acc += dt * (6.0f + 520.0f * st->shm * st->shm + 60.0f * st->shm) * (0.45f + 0.9f * dens) * (ctx->crisp ? 1.6f : 1.0f);
		while (st->glit_acc >= 1.0f) {
			st->glit_acc -= 1.0f;
			if (st->ngt >= MAX_GLIT)
				continue;
			const prt_t *q = &st->p[(int)(us_rand(r) * st->np) % st->np];
			float x = q->u * A;
			if (x < 0 || x > A || shade_at(st, x, q->y) < 0.62f) /* no sun under a cloud */
				continue;
			glit_t *g = &st->gt[st->ngt++];
			g->u = q->u;
			g->y = q->y;
			g->age = 0;
			g->life = us_randr(r, 0.18f, 0.4f);
			g->v = us_randr(r, 0.6f, 1.0f) * sunv;
			g->sz = us_randr(r, 0.006f, 0.014f) * (0.75f + 0.6f * a->centroid);
			g->dr_ = 0;
		}
	}

	/* ---- snare: a trout rises somewhere on the reach (a spawn: its rings then spread at their own pace) and
	 *      the duck takes fright ---- */
	if (a->snare_hit && st->ice < 0.7f) {
		int n = 1 + ctx->crisp;
		for (int k = 0; k < n; k++) {
			float x = 0, y = 0;
			int ok = 0;
			for (int tries = 0; tries < 5 && !ok; tries++) {
				x = us_randr(r, 0.06f, 0.94f) * A;
				float cc, h, sl;
				chan(st, x, &cc, &h, &sl);
				y = cc + us_randr(r, -0.6f, 0.6f) * h;
				ok = 1;
				for (int m = 0; m < st->nrocks; m++) {
					float ddx = x - st->rock_x[m], ddy = y - st->rock_y[m];
					if (ddx * ddx + ddy * ddy < 16.0f * st->rk[m].r * st->rk[m].r)
						ok = 0;
				}
			}
			if (ok)
				ring_add(st, x, y, 0.03f + 0.02f * us_sat(a->snare), 1.5f, 0.75f, 0, 0.0f);
		}
		st->startle = fmaxf(st->startle, us_sat(0.7f + 0.4f * a->snare));
	}
	/* ---- ripple: a patter of drops off the overhanging leaves rings the margins, as thick as the ripple ---- */
	if (st->ice < 0.7f) {
		st->drip_acc += dt * (1.0f + 44.0f * st->ri + 40.0f * st->ri * st->ri) * (0.55f + 0.8f * dens) * (ctx->crisp ? 1.5f : 1.0f);
		while (st->drip_acc >= 1.0f) {
			st->drip_acc -= 1.0f;
			float x = us_randr(r, 0.02f, 0.98f) * A, cc, h, sl;
			chan(st, x, &cc, &h, &sl);
			float y = cc + (us_rand(r) < 0.5f ? -1.0f : 1.0f) * us_randr(r, 0.35f, 0.92f) * h;
			ring_add(st, x, y, us_randr(r, 0.012f, 0.026f), us_randr(r, 0.45f, 0.7f), us_randr(r, 0.45f, 0.75f), 3, 0.0f);
		}
	}

	/* ---- trout: shadows holding station against the current, darting upstream on hits ---- */
	{
		int nfish = 1 + (int)(dens * 3.0f + 0.5f);
		float vis = 1.0f - 0.65f * st->ice;
		/* a kick: a trout leaps clear and falls back in a splash */
		int leap = -1;
		if (a->kick_hit && st->leap_cd <= 0 && us_rand(r) < 0.35f + 0.4f * a->kick) {
			leap = (int)(us_rand(r) * (nfish < MAX_FISH ? nfish : MAX_FISH));
			st->leap_cd = 0.9f;
		}
		for (int i = 0; i < nfish && i < MAX_FISH; i++) {
			fish_t *f = &st->fish[i];
			/* each fish has a favourite lie it slips back to after a dart */
			float home = (i + 0.5f) / nfish + 0.12f * us_noise2(t * 0.02f, i * 7.1f);
			f->hu = us_approach(f->hu, home, 7.0f, dt);
			f->hs = us_clampf(f->hs + dt * 0.08f * us_noise2(t * 0.07f + i * 3.0f, 1.3f), -0.55f, 0.55f);
			if ((a->kick_hit || a->snare_hit) && us_rand(r) < 0.1f + 0.25f * a->onset) {
				f->dart = 1.0f;
				f->hu -= us_randr(r, 0.04f, 0.12f);
				f->hs = us_clampf(f->hs + us_randr(r, -0.3f, 0.3f), -0.55f, 0.55f);
			}
			if (f->hu < 0.05f)
				f->hu = 0.05f;
			if (f->hu > 0.93f)
				f->hu -= 0.002f;
			float tau = 0.3f + 2.5f * (1.0f - f->dart);
			float pu = f->u, ps = f->s;
			f->u = us_approach(f->u, f->hu, tau, dt);
			f->s = us_approach(f->s, f->hs, tau * 1.5f, dt);
			f->dart = us_approach(f->dart, 0.0f, 0.5f, dt);
			f->ph += dt * (4.0f + 14.0f * f->dart + 8.0f * st->speed);
			float x = f->u * A, cc, h, sl;
			chan(st, x, &cc, &h, &sl);
			float y = cc + f->s * h * 0.85f;
			/* never swim over a stone: slide aside (the body is a segment along the current) */
			for (int k = 0; k < st->nrocks; k++) {
				float dxr = x - st->rock_x[k], dyr = y - st->rock_y[k];
				float half = f->len * 0.5f;
				float dxs = dxr - us_clampf(dxr, -half, half);
				float dd = sqrtf(dxs * dxs + dyr * dyr);
				float need = st->rk[k].r * 1.3f + f->len * 0.16f + 0.004f;
				if (dd < need) {
					float sgn = dyr >= 0 ? 1.0f : -1.0f;
					if (fabsf(f->s + sgn * 0.15f) > 0.62f)
						sgn = -sgn;
					float push = (need - dd) / (h * 0.85f);
					f->hs = us_clampf(f->hs + sgn * push * 0.6f, -0.55f, 0.55f);
					f->s = us_clampf(f->s + sgn * push, -0.7f, 0.7f);
					y = cc + f->s * h * 0.85f;
				}
			}
			/* head into the current, turned a little by sideways motion */
			float vs = (f->s - ps) * h / fmaxf(dt, 1e-3f), vu = (f->u - pu) * A / fmaxf(dt, 1e-3f);
			float tgt = US_PI + atanf(sl) - us_clampf(atan2f(vs, fmaxf(0.02f, -vu + 0.02f)), -0.35f, 0.35f);
			f->hd = us_approach(f->hd, tgt, 0.25f, dt);
			if (i == leap && f->gone < 0.3f) {
				float k = us_sat(a->kick);
				ring_add(st, x, y, 0.03f + 0.025f * k, 1.9f, 0.8f, 1, 0.0f);
				ring_add(st, x, y, 0.02f + 0.015f * k, 1.5f, 0.55f, 0, 0.2f);
				f->gt = 1.0f;
				f->dart = 1.0f;
			}
			f->gt = us_approach(f->gt, 0.0f, 0.45f, dt);
			f->gone = us_approach(f->gone, f->gt, 0.06f, dt);
			float fv = vis * us_smooth(0.6f, 0.05f, f->gone);
			if (fv > 0.02f)
				fish_draw(c, st->fwt, x, y, f->hd, f->len, sinf(f->ph) * (0.6f + 0.8f * f->dart), fv);
		}
	}

	pads_draw(c, st, ctx);
	rings_step(c, st, ctx);

	/* ---- floating leaves (autumn), petals (spring), bits of ice (winter) ---- */
	{
		float rate = 0.1f + 0.9f * autumn + 0.5f * spring + 0.3f * st->ice;
		rate *= 0.4f + 0.9f * dens;
		if (st->nf < MAX_FLOAT && us_rand(r) < dt * rate) {
			flt_t *f = &st->fl[st->nf++];
			float x = us_randr(r, 0, 0.02f) * A;
			float cc, h, s;
			chan(st, x, &cc, &h, &s);
			f->u = x / A;
			f->y = cc + us_randr(r, -0.6f, 0.6f) * h;
			f->rot = us_rand(r) * US_TAU;
			f->vr = us_randr(r, -0.35f, 0.35f);
			f->size = us_randr(r, 0.009f, 0.016f);
			f->life = 1.0f;
			f->dr_ = 0;
			f->kind = (us_rand(r) * (autumn + spring + st->ice + 0.05f) < autumn + 0.05f) ? 0 : (spring > st->ice ? 1 : 2);
		}
		for (int i = 0; i < st->nf;) {
			flt_t *f = &st->fl[i];
			float x = f->u * A, vx, vy, foam;
			flow(st, x, f->y, t, &vx, &vy, &foam);
			x += vx * dt * 0.9f;
			f->y += vy * dt * 0.9f;
			f->u = x / A;
			f->rot += (f->vr + foam * 3.0f) * dt;
			if (x > A + 0.05f) {
				*f = st->fl[--st->nf];
				continue;
			}
			f->dx_ = x;
			f->dy_ = f->y;
			f->dr_ = f->size * 1.25f + 2.0f / c->s;
			if (f->kind == 0)
				leaf_shape(c, ctx->crisp, x, f->y, f->rot, f->size, f->size * 0.45f, 0.85f, US_MAT_ACCENT);
			else if (f->kind == 1) {
				/* a fallen blossom: soft disc + bright eye */
				us_disc(c, x, f->y, f->size * 0.45f, 0.6f, US_MAT_BLOOM);
				us_ring(c, x, f->y, f->size * 0.5f, 0.0012f, 0.85f, US_MAT_BLOOM);
				us_disc(c, x, f->y, f->size * 0.14f, 1.0f, US_MAT_BLOOM);
			} else {
				float pts[10];
				for (int p = 0; p < 5; p++) {
					float pa = f->rot + US_TAU * (p % 4) / 4 + 0.3f * (p & 1);
					pts[2 * p] = x + cosf(pa) * f->size * 0.8f;
					pts[2 * p + 1] = f->y + sinf(pa) * f->size * 0.6f;
				}
				pts[8] = pts[0];
				pts[9] = pts[1];
				us_polyline(c, pts, 5, 0.0012f, 0.7f, US_MAT_ACCENT);
			}
			i++;
		}
	}

	/* ---- a duck and her ducklings paddle the slack water by one bank; they turn at the ends of the
	 *      reach. Stereo width fans the ducklings out from single file ---- */
	if (st->ice < 0.6f) {
		float vel = 0.012f * (1.0f - st->ice) * (1.0f + 2.5f * st->flap);
		st->dk_u += st->dk_dir * vel * dt / A;
		if (st->dk_u < 0.07f)
			st->dk_dir = 1.0f;
		else if (st->dk_u > 0.93f)
			st->dk_dir = -1.0f;
		float side = st->dk_s >= 0 ? 1.0f : -1.0f;
		st->dk_s = side * (0.6f + 0.12f * us_noise2(t * 0.05f, st->seed_off));
		st->dk_spread = us_approach(st->dk_spread, a->width, 1.2f, dt);
		st->dk_hist_t += dt;
		if (st->dk_hist_t >= 0.1f) {
			st->dk_hist_t -= 0.1f;
			st->dkh_i = (st->dkh_i + 1) % DHIST;
			st->dkh[st->dkh_i][0] = st->dk_u;
			st->dkh[st->dkh_i][1] = st->dk_s;
		}
		float dv = (0.8f + 0.15f * w->daylight) * (1.0f - st->ice);
		int ndk = 2 + (int)(dens * (NDUCK - 2) + 0.5f);
		float hx[2], hy[2]; /* this duck's position, and a moment ago */
		for (int k = ndk - 1; k >= 0; k--) {
			for (int e = 0; e < 2; e++) {
				float off = k * 14.0f + e * 5.0f;
				int i0 = (int)off;
				float fr = off - i0;
				const float *p0 = st->dkh[(st->dkh_i - i0 + 2 * DHIST) % DHIST], *p1 = st->dkh[(st->dkh_i - i0 - 1 + 2 * DHIST) % DHIST];
				float u = k == 0 && e == 0 ? st->dk_u : us_lerp(p0[0], p1[0], fr);
				float sl = k == 0 && e == 0 ? st->dk_s : us_lerp(p0[1], p1[1], fr);
				/* ducklings to alternate sides, further out the wider the stereo image */
				if (k > 0)
					sl -= side * ((k & 1) ? 1.0f : -0.6f) * (0.02f + 0.16f * st->dk_spread) * ((k + 1) / 2);
				float cc, h, ss;
				chan(st, u * A, &cc, &h, &ss);
				hx[e] = u * A;
				hy[e] = cc + sl * h;
			}
			float hd = atan2f(hy[0] - hy[1], hx[0] - hx[1]);
			float L = k ? 0.0085f : 0.0145f;
			/* bob a little out of step; paddling harder (brighter wake) against the current */
			float bob = 1.0f + 0.04f * sinf(t * 3.0f + k * 1.7f);
			duck_draw(c, ctx->crisp, hx[0], hy[0], hd, L * bob, dv * (k ? 0.75f : 0.9f),
				  us_sat(0.5f + 0.5f * st->dk_dir * -1.0f + 3.0f * st->speed - 0.3f + st->flap),
				  k == 0 ? st->flap : 0.6f * st->flap);
		}
	}

	/* ---- sun glints: sparkles on the moving water, livelier with the highs ---- */
	{
		float sun = 0.25f + 0.75f * w->daylight;
		float grate = (4.0f + 18.0f * us_sat(0.5f * a->high + 0.6f * a->air) + 10.0f * energy) * sun *
			      (0.3f + 0.9f * dens) * (1.0f - 0.5f * st->ice);
		st->glint_acc += grate * dt;
		while (st->glint_acc >= 1.0f) {
			st->glint_acc -= 1.0f;
			if (st->ngl >= MAX_GLINT)
				continue;
			glint_t *g = &st->gl[st->ngl++];
			float x = us_rand(r) * A, cc, h, sl;
			chan(st, x, &cc, &h, &sl);
			g->u = x / A;
			g->y = cc + us_randr(r, -0.75f, 0.75f) * h;
			g->age = 0;
			g->life = us_randr(r, 0.15f, 0.45f);
			/* bright, airy music sharpens the sparkle into bigger stars */
			g->sz = us_randr(r, 0.003f, 0.009f) * (0.7f + 0.7f * a->centroid);
			if (shade_at(st, x, g->y) < 0.8f) /* no sun on the water under a cloud */
				st->ngl--;
		}
		for (int i = 0; i < st->ngl;) {
			glint_t *g = &st->gl[i];
			g->age += ctx->real_dt;
			if (g->age >= g->life) {
				*g = st->gl[--st->ngl];
				continue;
			}
			float x = g->u * A, cc, h, sl, vx, vy, fo;
			flow(st, x, g->y, t, &vx, &vy, &fo);
			g->u += vx * dt / A;
			g->y += vy * dt;
			float v = sinf(US_PI * g->age / g->life);
			v = v * v * (0.75f + 0.25f * sun);
			(void)cc, (void)h, (void)sl;
			if (ctx->crisp) {
				us_point(c, x, g->y, 0.001f, v, US_MAT_LIGHT);
				if (g->sz > 0.006f && v > 0.5f) {
					float q = 1.5f / c->s;
					us_line(c, x - q, g->y, x + q, g->y, 0.001f, v * 0.6f, US_MAT_LIGHT);
					us_line(c, x, g->y - q, x, g->y + q, 0.001f, v * 0.6f, US_MAT_LIGHT);
				}
			} else {
				float L = g->sz * (0.5f + 0.5f * v);
				hl(c, x - L, g->y, x + L, g->y, v, US_MAT_LIGHT);
				hl(c, x, g->y - L * 0.7f, x, g->y + L * 0.7f, v, US_MAT_LIGHT);
				hl(c, x - L * 0.3f, g->y - L * 0.3f, x + L * 0.3f, g->y + L * 0.3f, v * 0.5f, US_MAT_LIGHT);
				hl(c, x - L * 0.3f, g->y + L * 0.3f, x + L * 0.3f, g->y - L * 0.3f, v * 0.5f, US_MAT_LIGHT);
			}
			i++;
		}
	}

	glitter_step(c, st, ctx);

	/* ---- reed clumps on the banks: fans of blades seen from above, swaying with highs ---- */
	{
		int nr = (int)(MAX_REEDS * (0.3f + 0.7f * dens));
		float green = 1.0f - 0.6f * winter;
		uint8_t rm = winter > 0.6f ? US_MAT_STEM : US_MAT_LEAF;
		for (int i = 0; i < nr; i++) {
			reed_t *d = &st->rd[i];
			float x = d->u * A, cc, h, s;
			chan(st, x, &cc, &h, &s);
			/* rooted on the (slow) bank, not the water edge: in a flood they stand in the shallows */
			float fi = us_clampf(x / A, 0, 1) * (NX - 1);
			float hbk = st->hb[(int)fi];
			float by = cc + d->side * (hbk - 0.014f + d->off);
			/* each clump answers its own band of the mids: the melody runs along the bank as the reeds
			 * nod downstream one after another (quick to bow, slow to stand back up) */
			float nb_ = a->bands[12 + (i * 7) % 11];
			d->bavg = us_approach(d->bavg, nb_, 2.5f, ctx->real_dt);
			float nt = us_sat((nb_ - 0.65f * d->bavg) * 1.6f); /* a new note bows them; a held one lets them half rise */
			d->nod = us_approach(d->nod, nt, nt > d->nod ? 0.16f : 0.5f, ctx->real_dt);
			float sway = us_noise2(x * 2.5f - st->wind_t * 0.5f, d->ph) * (0.08f + 0.4f * wind) +
				     0.06f * sinf(st->wind_t * 1.6f + d->ph) * wind;
			sway += d->side * 0.5f * d->nod;
			/* the gust front leans the bed downwind as it passes, the ripple flutters the blades */
			{
				float gl = gust_at(st, x) * 2.4f, ba = d->side > 0 ? -US_PI * 0.5f : US_PI * 0.5f;
				sway += gl * (st->wdx * -sinf(ba) + st->wdy * cosf(ba)) + 3.0f * st->rat * sinf(d->ph);
			}
			float base = (d->side > 0 ? -US_PI * 0.5f : US_PI * 0.5f) + d->lean * 0.5f;
			if (ctx->crisp) {
				/* at pixel scale: a few long blades from roots spread along the bank, leaning apart */
				float span = 0.01f + 0.016f * hsh(i * 3.7f, 1.9f);
				for (int b = 0; b < 4; b++) {
					float h1 = hsh(i * 13.1f + b, 4.4f);
					float rx = x + (b / 3.0f - 0.5f) * span;
					float L = d->len * (0.7f + 0.5f * h1) * (0.75f + 0.25f * green);
					float a0 = base + (b / 3.0f - 0.5f) * 0.7f + (h1 - 0.5f) * 0.3f + sway * 0.8f;
					us_line(c, rx, by, rx + cosf(a0) * L, by + sinf(a0) * L, 0.001f, 0.5f + 0.12f * green + 0.1f * h1, rm);
					if (b == 2 && (i % 2) == 0)
						us_point(c, rx + cosf(a0) * L * 0.8f, by + sinf(a0) * L * 0.8f, 0.0012f, 0.7f, US_MAT_STEM);
				}
				continue;
			}
			/* a reed bed from above: blades rooted along a stretch of the bank, leaning out over the water,
			 * a few dark cattail heads among them; the bed itself a dark mass the blades stand out of */
			int nb = 12 + (i % 7);
			float span = 0.012f + 0.022f * hsh(i * 3.7f, 1.9f);
			float bl[20][6], hull[2 * 22];
			int nh = 0;
			for (int b = 0; b < nb; b++) {
				float h1 = hsh(i * 13.1f + b, 4.4f), h2 = hsh(i * 5.3f + b * 1.7f, 9.1f);
				float rx = x + (b / (float)(nb - 1) - 0.5f) * span + (h2 - 0.5f) * 0.003f;
				float ry = by + s * (rx - x) + d->side * 0.004f * h2;
				float L = d->len * (0.45f + 0.55f * h1) * (0.75f + 0.25f * green) * 0.85f;
				float a0 = base + (h2 - 0.5f) * 1.1f + sway * (0.6f + 0.4f * h1);
				float bend = 0.3f * (h2 > 0.5f ? 1.0f : -1.0f) * h1 + sway * 0.5f;
				float mx = rx + cosf(a0) * L * 0.55f, my = ry + sinf(a0) * L * 0.55f;
				float tx = mx + cosf(a0 + bend) * L * 0.45f, ty = my + sinf(a0 + bend) * L * 0.45f;
				float *q = bl[b];
				q[0] = rx, q[1] = ry, q[2] = mx, q[3] = my, q[4] = tx, q[5] = ty;
				if (b == 0) {
					hull[2 * nh] = rx;
					hull[2 * nh + 1] = ry;
					nh++;
				}
				/* the bed's mass reaches most of the way up the blades */
				hull[2 * nh] = us_lerp(mx, tx, 0.4f);
				hull[2 * nh + 1] = us_lerp(my, ty, 0.4f);
				nh++;
				if (b == nb - 1) {
					hull[2 * nh] = rx;
					hull[2 * nh + 1] = ry;
					nh++;
				}
			}
			fill_poly(c, hull, nh, 0.03f, rm);
			for (int b = 0; b < nb; b++) {
				float h1 = hsh(i * 13.1f + b, 4.4f);
				hpoly(c, bl[b], 3, 0.24f + 0.12f * green + 0.14f * h1, rm);
				if (h1 > 0.82f && (i % 3) != 1) { /* a cattail head */
					float ax = bl[b][2] - bl[b][0], ay = bl[b][3] - bl[b][1], al = sqrtf(ax * ax + ay * ay) + 1e-6f;
					float hx = bl[b][0] + ax * 1.1f, hy = bl[b][1] + ay * 1.1f;
					us_line(c, hx, hy, hx + ax / al * 0.006f, hy + ay / al * 0.006f, 0.0026f, 0.5f, US_MAT_STEM);
				}
			}
		}
	}

	/* ---- mayflies: little swarms dancing over the water by the banks; the highs quicken the dance and
	 *      bring more out, each fly lit by its own treble band; a fly that touches down brings a rise ---- */
	{
		float he = st->hi_env;
		int nfly = 5 + (int)((MAX_FLY - 5) * us_sat(0.1f + 0.9f * he) * (0.4f + 0.6f * dens));
		if (st->ice > 0.5f)
			nfly = 0;
		float tw = t * (0.8f + 2.2f * he);
		float rr = 0.15f + 0.7f * he; /* rises per second */
		st->rise_acc += rr * dt * (nfly > 0);
		int rise = -1;
		if (st->rise_acc >= 1.0f) {
			st->rise_acc -= 1.0f;
			rise = (int)(us_rand(r) * nfly);
		}
		for (int i = 0; i < nfly && i < MAX_FLY; i++) {
			int sw = i % 3;
			float su = 0.2f + 0.3f * sw + 0.08f * us_noise2(t * 0.03f, sw * 5.0f + st->seed_off);
			float cx0 = su * A, cc, h, sl;
			chan(st, cx0, &cc, &h, &sl);
			float cy0 = cc + ((sw & 1) ? 0.62f : -0.62f) * h;
			float h1 = hsh(i, 3.3f), h2 = hsh(i, 7.7f), h3 = hsh(i, 1.1f);
			float x = cx0 + 0.05f * sinf(tw * (0.7f + 0.6f * h1) + h2 * 20.0f) + 0.012f * sinf(tw * 2.3f + h3 * 9.0f);
			float y = cy0 + 0.026f * sinf(tw * (0.5f + 0.5f * h2) + h1 * 20.0f) + 0.006f * cosf(tw * 3.1f + h2 * 7.0f);
			float bnd = a->bands[22 + i % 9];
			st->flyv[i] = us_approach(st->flyv[i], 0.35f + 0.65f * bnd, bnd > st->flyv[i] ? 0.12f : 0.3f, ctx->real_dt);
			/* the up-and-down dance shows from above as wings catching the light */
			float v = st->flyv[i] * (0.55f + 0.45f * sinf(tw * 4.0f + h3 * 30.0f)) * (i < nfly - 1 ? 1.0f : 0.5f);
			if (ctx->crisp) { /* a low-res pixel is a big fly: half of them, and dimmer */
				if ((i & 1) == 0 && v > 0.3f)
					us_put(c, (int)(x * c->s), (int)(y * c->s), 0.3f + 0.45f * v, US_MAT_LIGHT);
			}
			else {
				float wl = 1.6f / c->s;
				hl(c, x - wl, y, x + wl, y, v * 0.5f, US_MAT_LIGHT);
			}
			if (i == rise)
				ring_add(st, x, y, 0.012f + 0.01f * h2, 1.3f, 0.5f, 0, 0.0f);
		}
	}

	willows(c, st, ctx, dens);

	/* ---- trees on the banks, seen from above: lobed crowns overhanging the water, casting shade;
	 *      golden in autumn, bare branches in winter ---- */
	{
		int ntree = 5 + (int)(dens * 11.0f + 0.5f);
		if (ntree > MAX_TREES)
			ntree = MAX_TREES;
		float bare = us_smooth(0.45f, 0.85f, winter);
		float gold = us_smooth(0.35f, 0.8f, autumn);
		uint8_t cm = gold > 0.5f ? US_MAT_LIGHT : US_MAT_LEAF;
		for (int i = 0; i < ntree; i++) {
			tree_t *tr = &st->tree[i];
			float x = tr->u * A, cc, h, sl;
			chan(st, x, &cc, &h, &sl);
			float hbk = st->hb[(int)(us_clampf(tr->u, 0, 1) * (NX - 1))];
			float y = cc + tr->side * (hbk + tr->off);
			float sw = 0.12f * (0.3f + wind);
			float ox = sw * us_noise2(st->wind_t * 0.6f, tr->ph), oy = sw * 0.6f * us_noise2(tr->ph, st->wind_t * 0.6f);
			/* the gust front leans the crown downwind as it rolls by; the ripple flutters its leaves */
			float gl = gust_at(st, x) * 0.9f;
			ox += gl * st->wdx + 1.6f * st->rat * sinf(tr->ph * 3.0f);
			oy += gl * st->wdy + 1.2f * st->rat * cosf(tr->ph * 5.0f);
			float R = tr->r * (0.75f + 0.25f * (1.0f - bare));
			float crown = 1.0f - bare;
			if (crown > 0.05f) {
				/* sun from the upper left: the shadow falls down and to the right, on the water too */
				float lit = ctx->crisp ? 1.0f : 0.46f;
				canopy(c, st, tr->lb, tr->nl, x, y, R, ox, oy, lit * (0.75f + 0.25f * w->daylight) * (0.82f + 0.3f * st->lvl_env) * (1.0f + 0.22f * st->ri + 0.1f * st->shm), crown, cm, R * 0.42f,
				       R * 0.36f, us_lerp(1.0f, ctx->crisp ? 0.6f : 0.42f, crown));
			}
			/* limbs: the whole picture in winter */
			float lv = (ctx->crisp ? 0.72f : 0.5f) * bare;
			if (lv > 0.02f) {
				float cx = x + ox * R, cy = y + oy * R;
				for (int b = 0; b < 6; b++) {
					float th = tr->ph + b * US_TAU / 6.0f + 0.2f * sinf(tr->ph * 3.0f + b);
					float L1 = R * (0.55f + 0.1f * (b % 3));
					float ex = cx + cosf(th) * L1, ey = cy + sinf(th) * L1;
					hl(c, x, y, ex, ey, lv, US_MAT_STEM);
					for (int k = -1; k <= 1; k += 2) {
						float t2 = th + k * 0.45f;
						hl(c, ex, ey, ex + cosf(t2) * R * 0.38f, ey + sinf(t2) * R * 0.38f, lv * 0.8f, US_MAT_STEM);
					}
				}
				if (bare > 0.5f)
					us_disc(c, x, y, R * 0.06f, 0.6f * bare, US_MAT_STEM);
			}
			if (i == st->kf_tree) {
				/* the kingfisher's dead branch, reaching out of the crown over the water, bare all year */
				float ba = (tr->side > 0 ? -US_PI * 0.5f : US_PI * 0.5f) + 0.45f * (hsh(tr->ph, 2.0f) - 0.5f);
				float bx0 = x + ox * R + cosf(ba) * R * 0.55f, by0 = y + oy * R + sinf(ba) * R * 0.55f;
				float bx1 = x + cosf(ba) * R * 1.45f, by1 = y + sinf(ba) * R * 1.45f; /* the dead tip barely sways */
				float bv = 0.5f + 0.05f * ctx->crisp;
				if (ctx->crisp)
					us_line(c, bx0, by0, bx1, by1, 0.002f, bv, US_MAT_STEM);
				else {
					hl(c, bx0, by0, bx1, by1, bv, US_MAT_STEM);
					hl(c, bx0 + 0.001f, by0, bx1 + 0.001f, by1, bv * 0.7f, US_MAT_STEM);
				}
				float tw = ba + 0.6f, mx = us_lerp(bx0, bx1, 0.6f), my = us_lerp(by0, by1, 0.6f); /* a twig off the side */
				hl(c, mx, my, mx + cosf(tw) * R * 0.3f, my + sinf(tw) * R * 0.3f, bv * 0.8f, US_MAT_STEM);
				st->kf_x = us_lerp(bx0, bx1, 0.86f);
				st->kf_y = us_lerp(by0, by1, 0.86f);
				st->kf_ang = ba;
				st->kf_R = R;
			}
		}
	}

	/* ---- the animals: the heron in the shallows, the kingfisher on its branch, dragonflies over all ---- */
	heron(c, st, ctx);
	kingfisher(c, st, ctx);
	dragonflies(c, st, ctx, dens);
}

const us_scene_vt us_scene_river = {"river", "River", 0.42f, create, destroy, frame};
