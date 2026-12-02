/* SPDX-License-Identifier: GPL-3.0-only */
/* US-82 (decision 109): a player's idea, NEW SONG's REC: up to GEN_IDEA_MAX notes on a 1/16 grid over its 2 bars (step
 * 0..31, len 1..32 steps, in step order, one a step), MIDI pitch and velocity; key 0..11 and mood (0 major, 1 minor)
 * the key it was played in (gen.h gen_idea_key). gen.c composes on it (gen_opts_t.idea); ui.c draws it */
#ifndef IDEA_H
#define IDEA_H
#include <stdint.h>

#define GEN_IDEA_MAX 32u
#define GEN_IDEA_STEPS 32u
typedef struct { uint8_t pitch, step, len, vel; } gen_inote_t;
typedef struct { uint8_t n, key, mood; gen_inote_t v[GEN_IDEA_MAX]; } gen_idea_t;

#endif
