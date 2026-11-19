/* Understory — flow signals: momentum-carrying motion drivers built from the audio features.
 * One us_flow per engine (per OBS source); it survives scene changes so a new scene joins mid-swell. */
#pragma once
#include "us_audio.h"

typedef struct us_flow {
	float x[4], v[4];  /* spring position/velocity: flow, gust, ripple, shimmer */
	float hold[4];     /* held drive envelopes (drums decay slowly into the springs) */
	float dir, dir_t;  /* gust direction + its noise clock */
	double drift;
} us_flow;

void us_flow_reset(us_flow *f);
/* Reads a's (already reactivity-scaled) level/onset/kick/snare/hat/sub/bass/mid/high/air/width and writes
 * a->flow, gust, ripple, shimmer, gust_dir, drift. Springs step on real_dt; drift advances on sim_dt. */
void us_flow_update(us_flow *f, us_audio *a, float real_dt, float sim_dt);
