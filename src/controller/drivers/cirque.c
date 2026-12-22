/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "cirque.h"
#include "debug.h"
#include "fault.h"
#include "pins.h"
#include "spi.h"
#include "ticks.h"
#include "trackpad.h"
#include <string.h>
#include <delay.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "cirque_types.h"

/* registers */
enum {
	CQ_RESET = 0x02,
	CQ_STATE = 0x05,
	CQ_MEASURE = 0x3A,
	CQ_SLEEP = 0x50,
	CQ_ANSWER = 0x51
};

#define CQ_ANSWER_BYTES 8
#define CQ_LIST_BYTES 24 /* for each measurement in a list */
#define CQ_STALL_MS 300

void cirque_irq(uint8_t pin);
static struct cq_dev cq_devs[2];
static bool cq_ready;
static uint8_t cq_sleep = 0x10;

void cirque_pack(const struct tp_chip *c, uint8_t *out, uint32_t kind)
{
	if (kind > 2)
		return;
	if (kind == 0) {
		memcpy(out, c->h, 4);
		out[4] = (uint8_t)(c->h4 >> 8);
		out[5] = (uint8_t)c->h4;
		out[6] = (uint8_t)(c->h6 >> 8);
		out[7] = (uint8_t)c->h6;
		out += 8;
	}

	if (kind != 1) {
		*out++ = c->a;
		*out++ = c->b;
	}

	memcpy(out, &c->w0, 4);
	memcpy(out + 4, &c->w2, 4);
	memcpy(out + 8, &c->w1, 4);
	out[12] = c->last;
}

static bool cq_go(struct cq_dev *d, struct cq_slot *s, void (*done)(void *),
                  void *arg, bool isr)
{
	d->last = xTaskGetTickCount();
	if (d->spi == 0xFF) {
		debug_printf("BAD SPI ID\n");
		return false;
	}

	if (done)
		return spi_queue(d->spi, s->rx, s->tx, done, arg);

	FAIL_IF(isr);
	return spi_transfer(d->spi, s->rx, s->tx);
}

static struct cq_slot *cq_next(struct cq_dev *d)
{
	d->slot = (d->slot + 1) & 3;
	return &d->slots[d->slot];
}

static bool cq_read(struct cq_dev *d, uint8_t reg, uint32_t n, uint8_t *to,
                    void (*done)(void *), void *arg, bool isr)
{
	memset(to, 0xFB, n);
	struct cq_slot *s = cq_next(d);
	s->head[0] = (uint8_t)(reg << 1);
	s->rx[0].data = s->tx[0].data = s->head;
	s->rx[0].n = s->tx[0].n = 1;
	s->rx[1].data = s->tx[1].data = to;
	s->rx[1].n = s->tx[1].n = n;
	s->rx[2].data = s->tx[2].data = 0;
	s->rx[2].n = s->tx[2].n = 0;

	return cq_go(d, s, done, arg, isr);
}

static bool cq_write(struct cq_dev *d, uint8_t reg, uint32_t n,
                     const uint8_t *from, void (*done)(void *), void *arg,
                     bool isr)
{
	struct cq_slot *s = cq_next(d);

	s->head[0] = 0xFF;
	s->head[1] = (uint8_t)(reg << 1);
	s->rx[0].data = 0;
	s->rx[0].n = 0;
	s->tx[0].data = s->head;
	s->tx[0].n = 2;
	s->tx[1].data = from;
	s->tx[1].n = n;
	s->tx[2].data = 0;
	s->tx[2].n = 0;

	return cq_go(d, s, done, arg, isr);
}

static bool cq_both(struct cq_dev *d, uint8_t rreg, uint8_t wreg, uint32_t n,
                    uint8_t *to, const uint8_t *from, void (*done)(void *),
                    void *arg, bool isr)
{
	struct cq_slot *s = cq_next(d);

	s->head[0] = (uint8_t)(1 + (rreg << 1));
	s->head[1] = (uint8_t)(wreg << 1);
	s->rx[0].data = s->tx[0].data = s->head;
	s->rx[0].n = s->tx[0].n = 2;
	s->rx[1].data = to;
	s->tx[1].data = from;
	s->rx[1].n = s->tx[1].n = n;
	s->rx[2].data = s->tx[2].data = 0;
	s->rx[2].n = s->tx[2].n = 0;

	return cq_go(d, s, done, arg, isr);
}

static void cq_nothing(void *arg)
{
	(void)arg;
}

static void cq_answered(void *arg)
{
	struct cq_dev *d = arg;
	struct cirque_req *q = &d->ring[d->c];
	if (++d->c_at < q->n)
		return;

	d->c = (d->c + 1) & 3;
	d->c_at = 0;

	if (q->done)
		q->done(0, q->arg);
}

static bool cq_wake(struct cq_dev *d)
{
	uint8_t v = 0x1C;
	int tries = 100;
	bool ok = false;

	while (!(ok = cq_write(d, CQ_SLEEP, 1, &v, cq_nothing, 0, false)) &&
	       --tries > 0) {
	}

	while (ok) {
		bool r = cq_read(d, CQ_SLEEP, 1, &v, 0, 0, false);
		if (r && !(v & 8)) {
			d->asleep = 0;
			return true;
		}

		if (--tries <= 0)
			break;
	}

	debug_log("[crq] Failure to reset from sleep on #%i\n", d->index);
	return false;
}

__attribute__((noinline)) static void cq_pump(struct cq_dev *d, bool isr,
                                              bool ready)
{
	/* length, register */
	static const uint8_t kinds[3][2] = { { 0x17, CQ_MEASURE },
	                                     { 0x0D, 0x44 },
	                                     { 0x0F, 0x42 } };
	uint8_t wreg = CQ_MEASURE, len = 0x17;
	BaseType_t woken = pdFALSE;

	if (!ready && !isr && d->asleep)
		cq_wake(d);
	if (!isr)
		taskENTER_CRITICAL();
	if (ready)
		d->flying--;
	while (d->flying < 2) {
		struct cirque_req *q = &d->ring[d->a];
		uint8_t *out = 0;

		if (d->a_at ||
		    (isr ? xQueueReceiveFromISR(d->queue, q, &woken) :
		           xQueueReceive(d->queue, q, 0))) {
			out = q->list + d->a_at * CQ_LIST_BYTES;
			if (d->a_at) {
				len = kinds[q->kind][0];
				wreg = kinds[q->kind][1];
			}

			if (++d->a_at >= q->n) {
				d->a = (d->a + 1) & 3;
				d->a_at = 0;
			}
		}

		if (ready) {
			struct cirque_req *b = &d->ring[d->b];
			uint8_t *in = b->list + d->b_at * CQ_LIST_BYTES;

			ready = false;

			if (++d->b_at >= b->n) {
				d->b = (d->b + 1) & 3;
				d->b_at = 0;
			}

			if (in) {
				if (out) {
					cq_both(d, CQ_ANSWER, wreg,
					        len < CQ_ANSWER_BYTES ?
					                CQ_ANSWER_BYTES :
					                len,
					        in, out, cq_answered, d, true);
					d->flying++;
				} else
					cq_read(d, CQ_ANSWER, CQ_ANSWER_BYTES,
					        in, cq_answered, d, true);
				continue;
			}
		}

		if (!out)
			break;

		cq_write(d, wreg, len, out, cq_nothing, d, isr);
		d->flying++;
	}

	if (!d->flying && !d->asleep) {
		cq_write(d, CQ_SLEEP, 1, &cq_sleep, cq_nothing, 0, isr);
		d->asleep = 1;
	}

	if (isr) {
		portYIELD_FROM_ISR(woken);
	} else
		taskEXIT_CRITICAL();
}

bool cirque_send(uint8_t dev, const struct cirque_req *r)
{
	if (!r->n || dev >= 2)
		return false;

	struct cq_dev *d = &cq_devs[dev];
	if (d->spi == 0xFF)
		return false;
	if (xQueueSend(d->queue, r, 0) != pdTRUE) {
		if (!d->full) {
			debug_log("[crq] Device %i queue full - msg dropped!\n",
			          dev);
			d->full = 1;
		}

		return false;
	}

	d->full = 0;
	cq_pump(d, false, false);

	return true;
}

static bool cq_reset(struct cq_dev *d)
{
	static const uint8_t set[5][2] = { { 4, 0xF0 },
	                                   { 0, 0x20 },
	                                   { 6, 0x20 },
	                                   { CQ_SLEEP, 0x18 },
	                                   { 3, 0xA0 } };
	uint8_t v = 0xC4;

	cq_write(d, CQ_RESET, 1, &v, 0, 0, false);
	delay_us(1000);
	cq_read(d, CQ_STATE, 1, &v, 0, 0, false);
	if (0x5A & ~v)
		return false;
	for (int i = 0; i < 5; i++) {
		v = set[i][1];
		cq_write(d, set[i][0], 1, &v, 0, 0, false);
	}

	delay_us(5000);
	cq_read(d, CQ_STATE, 1, &v, 0, 0, false);
	if (!(v >> 7))
		return false;

	cq_read(d, 3, 1, &v, 0, 0, false);
	if ((v & 0x3F) != 0x20)
		return false;

	v &= 0x7F;
	cq_write(d, 3, 1, &v, 0, 0, false);

	return true;
}

static void cq_setup(struct cq_dev *d)
{
	static const struct tp_chip usual = { { 0x90, 0x0C, 0x02, 0x08 },
	                                      0,
	                                      0,
	                                      0x94,
	                                      0,
	                                      0xFFFFFFFF,
	                                      0xCCCCCCCC,
	                                      0xAAAAAAAA,
	                                      0x94 };
	struct cirque_req q = { d->first, 1, 0, 0, 0 };

	cirque_pack(&usual, d->first, 0);

	if (!cirque_send(d->index, &q))
		debug_log("[crq] Device %i failed to start!\n", d->index);
}

static void cq_watch(uint32_t arg)
{
	struct cq_dev *d = (struct cq_dev *)arg;
	struct cirque_req *lost[4] = { 0 };
	uint32_t now = xTaskGetTickCount();
	uint8_t k;

	if (!d->flying || d->last + CQ_STALL_MS >= now)
		return;

	debug_log("[crq] Stall on #%i!\n", d->index);
	for (k = d->c; k != d->a; k = (k + 1) & 3)
		lost[k] = &d->ring[k];
	if (d->a_at)
		lost[k] = &d->ring[d->a];

	d->flying = 0;
	d->slot = 0;
	d->a = d->b = d->c = d->a_at = d->b_at = d->c_at = 0;
	d->asleep = 0;
	cq_reset(d);
	cq_setup(d);

	for (int i = 0; i < 4; i++)
		if (lost[i] && lost[i]->done)
			lost[i]->done(1, lost[i]->arg);
}

void cirque_irq(uint8_t pin) /* the chip's "ready" pin */
{
	for (int i = 0; i < 2; i++) {
		if (cq_devs[i].pin != pin)
			continue;
		if (!cq_devs[i].asleep)
			cq_pump(&cq_devs[i], true, true);
		return;
	}
}

uint8_t cirque_start(uint8_t spi)
{
	uint8_t i;
	struct cq_dev *d;

	if (!cq_ready) {
		memset(cq_devs, 0, sizeof cq_devs);
		for (i = 0; i < 2; i++) {
			d = &cq_devs[i];
			d->spi = 0xFF;
			d->queue = xQueueCreateStatic(4,
			                              sizeof(struct cirque_req),
			                              d->qspace, &d->qs);
			FAIL_IF(!d->queue);
		}

		cq_ready = true;
	}

	for (i = 0; i < 2; i++)
		if (cq_devs[i].spi == spi)
			return i;
	for (i = 0; i < 2; i++)
		if (cq_devs[i].spi == 0xFF)
			break;

	FAIL_IF(i == 2);
	d = &cq_devs[i];
	d->index = i;
	d->spi = spi;
	d->pin = spi_ready_pin(spi);
	d->on_ready = cirque_irq;
	pin_irq_setup(d->pin, cirque_irq);
	pin_irq_on(d->pin);
	d->asleep = 0;
	bool ok = cq_reset(d);
	debug_log("[crq] #%i reset %s\n", i, ok ? "successful." : "failed!");
	cq_setup(d);
	tick_after(cq_watch, 100, false, (uint32_t)d);

	return i;
}

void __aeabi_memcpy(void *to, const void *from, size_t n)
{
	memcpy(to, from, n);
}
