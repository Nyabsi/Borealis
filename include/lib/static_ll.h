/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef STATIC_LL_H
#define STATIC_LL_H

#include "common.h"

/*
 * The last readings of an input, kept both in the order they came and in
 * order of size, so that the smallest, the largest, the middle one and the
 * mean are at hand without looking through them. It is a sliding window on
 * a statically allocated doubly linked list, after Valve's StaticLL.c.
 */

struct ll_node {
	int8_t prev, next; /* -1 at an end */
	int8_t value;      /* its place among the values, and its own number */
};

struct ll {
	struct ll_node *nodes;
	float *values;
	uint8_t n;
	int8_t head, tail;
};

struct window {
	uint8_t size, filled;
	float *values;
	uint32_t unused[2];
	struct ll by_time; /* newest first */
	struct ll by_size; /* smallest first */
	float mean;
};

/* chained windows, where what leaves one enters the next */
struct windows {
	uint8_t n;
	struct window *w;
};

void windows_init(struct windows *b, float *values, struct window *w,
                  struct ll_node *by_time, struct ll_node *by_size,
                  uint8_t size, uint8_t n);
void windows_put(struct windows *b, float v);
void window_init(struct window *w, float *values, struct ll_node *by_time,
                 struct ll_node *by_size, uint8_t size);
float window_put(struct window *w, float v);
float window_min(const struct window *w);
float window_max(const struct window *w);
float window_range(const struct window *w);
float window_mean(const struct window *w);
float window_median(struct window *w);
float ll_mean_first(const struct ll *l, uint32_t k);

#endif
