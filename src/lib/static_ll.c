/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "static_ll.h"
#include "fault.h"

static void ll_init(struct ll *l, float *values, int32_t n)
{
	l->values = values;
	l->n = (uint8_t)n;
	l->head = 0;
	l->tail = (int8_t)(n - 1);

	for (int32_t i = 0; i < n; i++) {
		if (i == 0) {
			l->nodes[0].prev = -1;
			l->nodes[0].next = 1;
		} else if (i == n - 1) {
			l->nodes[i].prev = (int8_t)(i - 1);
			l->nodes[i].next = -1;
		} else {
			l->nodes[i].prev = (int8_t)(i - 1);
			l->nodes[i].next = (int8_t)(i + 1);
		}

		l->nodes[i].value = (int8_t)i;
	}
}

static struct ll_node *ll_nth(const struct ll *l, uint32_t k)
{
	FAIL_IF(l->n <= k);
	struct ll_node *node = &l->nodes[l->head];

	for (uint32_t i = 0; i < k; i++)
		node = &l->nodes[node->next];
	return node;
}

float ll_mean_first(const struct ll *l, uint32_t k)
{
	FAIL_IF(l->n < k);
	const struct ll_node *node = &l->nodes[l->head];
	float sum = 0;

	for (uint32_t i = 0; i < k; i++) {
		sum = l->values[node->value] + sum;
		node = &l->nodes[node->next];
	}

	return sum / (float)k;
}

/* takes node i out; its value */
static float ll_unlink(struct ll *l, int32_t i)
{
	struct ll_node *n = l->nodes;
	float v = l->values[n[i].value];

	if (l->head == i) {
		l->head = n[i].next;
		n[l->head].prev = -1;
	} else if (l->tail == i) {
		l->tail = n[i].prev;
		n[l->tail].next = -1;
	} else {
		n[n[i].prev].next = n[i].next;
		n[n[i].next].prev = n[i].prev;
	}

	return v;
}

/* puts node i in behind node "after", or first if that is -1 */
static void ll_link(struct ll *l, int32_t i, int32_t after, float v)
{
	struct ll_node *n = l->nodes;

	l->values[i] = v;

	if (after == -1) {
		n[l->head].prev = (int8_t)i;
		n[i].next = l->head;
		n[i].prev = -1;
		l->head = (int8_t)i;
	} else if (l->tail == after) {
		n[l->tail].next = (int8_t)i;
		n[i].prev = l->tail;
		n[i].next = -1;
		l->tail = (int8_t)i;
	} else {
		n[i].prev = (int8_t)after;
		n[i].next = n[after].next;
		n[after].next = (int8_t)i;
		n[n[i].next].prev = (int8_t)i;
	}
}

/* moves node i to behind node "after" with a new value; its old value */
static float ll_move(struct ll *l, int32_t i, int32_t after, float v)
{
	if (i == after)
		after = l->head == i ? -1 : l->nodes[i].prev;

	float old = ll_unlink(l, i);
	ll_link(l, i, after, v);

	return old;
}

/* in a list in order of size, the node a new value belongs behind */
static int32_t ll_place(const struct ll *l, float v)
{
	const struct ll_node *n = l->nodes;
	int32_t i = l->head;
	if (l->values[n[i].value] > v)
		return -1;
	if (l->values[n[l->tail].value] < v)
		return l->tail;
	while (l->values[n[n[i].next].value] < v)
		i = n[i].next;
	return i;
}

void window_init(struct window *w, float *values, struct ll_node *by_time,
                 struct ll_node *by_size, uint8_t size)
{
	w->size = size;
	w->filled = 0;
	w->by_size.nodes = by_size;
	w->by_time.nodes = by_time;
	w->values = values;
	ll_init(&w->by_time, values, (int8_t)w->size);
	ll_init(&w->by_size, w->values, (int8_t)w->size);
	w->mean = 0;
}

/* the oldest reading gives way to a new one, and is returned */
float window_put(struct window *w, float v)
{
	int32_t oldest = w->by_time.tail;
	float old = ll_move(&w->by_size, oldest, ll_place(&w->by_size, v), v);

	ll_move(&w->by_time, oldest, -1, v);
	w->mean = (v - old) / (float)w->size + w->mean;

	if (w->filled < w->size)
		w->filled++;
	return old;
}

float window_min(const struct window *w)
{
	return w->values[w->by_size.head];
}

float window_max(const struct window *w)
{
	return w->values[w->by_size.tail];
}

float window_range(const struct window *w)
{
	return window_max(w) - window_min(w);
}

float window_mean(const struct window *w)
{
	return w->mean;
}

float window_median(struct window *w)
{
	const struct ll_node *node = ll_nth(&w->by_size, w->filled >> 1);
	float m = w->by_size.values[node->value];

	if (!(w->size & 1) && node->prev != -1)
		m = (w->by_size.values[node->prev] + m) * 0.5f;
	return m;
}

void windows_init(struct windows *b, float *values, struct window *w,
                  struct ll_node *by_time, struct ll_node *by_size,
                  uint8_t size, uint8_t n)
{
	b->n = n;
	b->w = w;

	for (int32_t i = 0; i < b->n; i++) {
		int32_t at = i * size;

		window_init(&w[i], values + at, by_time + at, by_size + at,
		            size);
	}
}

void windows_put(struct windows *b, float v)
{
	for (int32_t i = 0; i < b->n; i++)
		v = window_put(&b->w[i], v);
}
