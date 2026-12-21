/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef TRACKPAD_MEASURE_H
#define TRACKPAD_MEASURE_H

#include "trackpad.h"

void tp_step_lines(uint8_t kind, const struct tp_ctx *c, uint32_t step,
                   struct tp_step *t);
void tp_decode(struct tp_pad *p, const struct tp_answer *a);
void tp_process(struct tp_pad *p);
void tp_trk_reset(struct tp_trk *s);

#endif
