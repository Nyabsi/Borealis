/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef SOB_CODES_H
#define SOB_CODES_H

#include "common.h"

#define NOTHING INT32_MIN
#define MORE ((int32_t)0x80000001)

struct code {
	uint32_t taps, period, start, index, by64[17], by128[17];
};

/* period is one turn, in 48 MHz ticks */
struct channel {
	const char *name;
	int32_t period;
	const struct code *code[2];
};

struct search {
	const struct code *code;
	uint32_t state, seen;
	int32_t pos, end;
	uint8_t maybe, n, pad[2];
	uint32_t target;
	uint8_t high[256], low[256]; /* alignments the last two bytes allow */
};

extern struct code sob_codes[32];
extern struct channel sob_channels[16];
void codes_init(void);
int32_t code_longest(uint32_t *data, uint32_t *mask, int32_t *offset);
int32_t code_find_near(const struct code *c, int32_t pos, uint32_t data,
                       uint32_t mask, int32_t around, int32_t errors);
void code_search_code(struct search *s, const struct code *c);
void code_search_begin(struct search *s, const struct code *c, uint32_t data,
                       int32_t n);
int32_t code_search_on(struct search *s, int32_t most);

#endif
