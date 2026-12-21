/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "debug_text.h"
#include <string.h>
#include <compiler.h>
#include "debug_text_types.h"

/* The last 8100 characters, at the start of RAM, which a restart doesn't clear.
 * Readers are 0 the debug USB interface, 1 USB report 0x21, 3 none (marks the oldest text). */
#define KEPT_MAGIC 0xab12951du
#define KEPT ((volatile struct kept *)0x20000000)
static bool kept_on;

void debug_text_init(void)
{
	volatile struct kept *k = KEPT;
	if (k->magic != KEPT_MAGIC || k->version != 1) {
		memset((void *)k, 0, sizeof *k);
		k->magic = KEPT_MAGIC;
		k->version = 1;
		k->in_use = 1;
		k->size = KEPT_SIZE;
		memset((void *)k->text, '.', KEPT_SIZE);
	}

	if (k->in_use != 1)
		k->in_use = 1;
	if (k->size > KEPT_SIZE) {
		for (int i = 0; i < 4; i++) {
			if (k->write >= KEPT_SIZE &&
			    (k->read[i] > k->write || k->read[i] == 0)) {
				k->read[i] = 1;
				continue;
			}

			if (k->read[i] >= KEPT_SIZE)
				k->read[i] = 0;
		}

		if (k->write >= KEPT_SIZE)
			k->write = 0;
	} else if (k->size < KEPT_SIZE)
		memset((void *)(k->text + k->size), '.', KEPT_SIZE - k->size);

	k->size = KEPT_SIZE;
	kept_on = true;
}

void debug_text_put(char c)
{
	volatile struct kept *k = KEPT;

	if (!kept_on)
		return;

	irqflags_t f = cpu_irq_save();
	k->text[k->write] = c;
	k->write = k->write + 1;
	if (k->write >= k->size)
		k->write = 0;
	for (int i = 0; i < 4; i++) {
		if (k->read[i] != k->write)
			continue;

		k->read[i] = k->read[i] + 1;
		if (k->read[i] >= k->size)
			k->read[i] = 0;
	}

	cpu_irq_restore(f);
}

uint16_t debug_text_waiting(uint8_t reader)
{
	volatile struct kept *k = KEPT;

	if (!kept_on)
		return 0;

	irqflags_t f = cpu_irq_save();
	uint16_t w = k->write, r = k->read[reader];
	cpu_irq_restore(f);

	return w >= r ? w - r : k->size - r + w;
}

bool debug_text_empty(uint8_t reader)
{
	return !kept_on || KEPT->read[reader] == KEPT->write;
}

uint32_t debug_text_read(uint8_t reader, uint8_t *to, uint32_t most)
{
	volatile struct kept *k = KEPT;
	uint32_t n = 0;

	if (!kept_on || !to)
		return 0;

	irqflags_t f = cpu_irq_save();
	while (n < most && !debug_text_empty(reader)) {
		to[n++] = k->text[k->read[reader]];
		k->read[reader] = k->read[reader] + 1;
		if (k->read[reader] >= k->size)
			k->read[reader] = 0;
	}

	cpu_irq_restore(f);
	return n;
}

void debug_text_rewind(uint8_t reader, uint16_t characters)
{
	volatile struct kept *k = KEPT;

	if (!kept_on)
		return;

	irqflags_t f = cpu_irq_save();
	uint16_t behind = debug_text_waiting(3) - debug_text_waiting(reader);
	if (!characters || characters >= behind)
		characters = behind;

	k->read[reader] = k->read[reader] >= characters ?
	                          k->read[reader] - characters :
	                          k->size - (characters - k->read[reader]);
	cpu_irq_restore(f);
}

uint16_t debug_text_size(void)
{
	return kept_on ? KEPT->size : 0;
}
