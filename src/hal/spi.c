/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "spi.h"
#include "spi_bus.h"
#include "board_def.h"
#include "debug.h"
#include "device.h"
#include "fault.h"
#include "pins.h"
#include <compiler.h>
#include <delay.h>
#include <string.h>
#include <strings.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "spi_types.h"

static const struct {
	uint32_t hz;
	uint8_t cpol, ncpha, cs;
	uint8_t ready; /* the pin the chip raises when it has something */
	uint8_t delay, bus;
	bool hold; /* keeps it selected */
} devices[] = { BOARD_SPI_DEVICES };

static struct bus {
	Spi *const spi;
	Pdc *const pdc;
	const struct spi_part *rx, *tx; /* what follows the DMA's pieces */
	struct spi_part dummy[8];       /* sent when only receiving */
	struct job now;
	uint8_t rx_busy, tx_busy, device;
	bool active;
	volatile bool waiting;
	SemaphoreHandle_t lock;
	QueueHandle_t queue;
} buses[3] = {
#ifdef BOARD_SPI0
	{ .spi = BOARD_SPI0, .pdc = BOARD_SPI0_PDC, .device = 0xFF },
#else
	{ .device = 0xFF }, /* not on this board */
#endif
	{ .spi = BOARD_SPI1, .pdc = BOARD_SPI1_PDC, .device = 0xFF },
	{ .spi = BOARD_SPI2, .pdc = BOARD_SPI2_PDC, .device = 0xFF },
};

static void feed_tx(struct bus *b)
{
	const struct spi_part *p = b->tx;

	b->pdc->PERIPH_TPR = (uint32_t)p->data;
	b->pdc->PERIPH_TCR = p->n;
	b->pdc->PERIPH_TNPR = (uint32_t)p[1].data;
	b->pdc->PERIPH_TNCR = p[1].data ? p[1].n : 0;
	b->tx = p[1].data ? p + 2 : p + 1;
}

static void feed_rx(struct bus *b)
{
	const struct spi_part *p = b->rx;

	b->pdc->PERIPH_RPR = (uint32_t)p->data;
	b->pdc->PERIPH_RCR = p->n;
	b->pdc->PERIPH_RNPR = (uint32_t)p[1].data;
	b->pdc->PERIPH_RNCR = p[1].data ? p[1].n : 0;
	b->rx = p[1].data ? p + 2 : p + 1;
}

const uint8_t spi_ones[256] = { [0 ... 255] = 0xFF };

static bool begin(struct bus *b, const struct job *j)
{
	uint32_t enable = 0, irqs = 0;
	Spi *s = b->spi;

	if (b->device != j->dev) {
		s->SPI_CSR[0] = devices[j->dev].cpol ?
		                        s->SPI_CSR[0] | SPI_CSR_CPOL :
		                        s->SPI_CSR[0] & ~SPI_CSR_CPOL;
		s->SPI_CSR[0] = devices[j->dev].ncpha ?
		                        s->SPI_CSR[0] | SPI_CSR_NCPHA :
		                        s->SPI_CSR[0] & ~SPI_CSR_NCPHA;
		s->SPI_CSR[0] &= ~SPI_CSR_SCBR_Msk;
		s->SPI_CSR[0] |= SPI_CSR_SCBR(
			(MCK_HZ + devices[j->dev].hz / 2) / devices[j->dev].hz);
		s->SPI_CSR[0] &= ~(SPI_CSR_DLYBS_Msk | SPI_CSR_DLYBCT_Msk);
		s->SPI_CSR[0] |= SPI_CSR_DLYBS(devices[j->dev].delay);
		b->device = j->dev;
	}

	(void)s->SPI_RDR;
	(void)s->SPI_SR;

	if (devices[j->dev].cs != PIN_NONE)
		pin_set_active(devices[j->dev].cs, true);

	b->rx = j->rx;
	b->tx = j->tx;
	if (!b->tx || !b->tx->data) {
		int i = 0;

		FAIL_IF(!j->rx || !j->rx[0].data);
		for (; j->rx[i].data; i++) {
			FAIL_IF(i >= 7);
			FAIL_IF(j->rx[i].n > 0x100);
			b->dummy[i].data = spi_ones;
			b->dummy[i].n = j->rx[i].n;
		}

		b->dummy[i].data = 0;
		b->dummy[i].n = 0;
		b->tx = b->dummy;
	}

	b->rx_busy = b->tx_busy = 0;
	if (b->tx && b->tx->data) {
		b->tx_busy = 1;
		enable |= PERIPH_PTCR_TXTEN;
		irqs |= SPI_IER_TXBUFE;
		feed_tx(b);
	}

	if (b->rx && b->rx->data) {
		b->rx_busy = 1;
		enable |= PERIPH_PTCR_RXTEN;
		irqs |= SPI_IER_RXBUFF;
		feed_rx(b);
	}

	b->pdc->PERIPH_PTCR = enable;
	s->SPI_IER = irqs;

	return true;
}

static void interrupt(struct bus *b)
{
	Spi *s = b->spi;
	uint32_t sr = s->SPI_SR & s->SPI_IMR;
	BaseType_t wake = pdFALSE;

	if (b->tx_busy == 1 && (sr & SPI_SR_TXEMPTY)) {
		/* not over until the DMA has handed over its last byte */
		s->SPI_IDR = SPI_IDR_TXEMPTY;
		sr &= ~SPI_SR_TXEMPTY;
	}

	if (sr & SPI_SR_TXEMPTY) {
		b->rx_busy = b->tx_busy = 0;
		s->SPI_IDR = SPI_IDR_TXBUFE;
		s->SPI_IDR = SPI_IDR_RXBUFF;
	} else {
		if (sr & SPI_SR_TXBUFE) {
			if (b->tx->data)
				feed_tx(b);
			else {
				s->SPI_IER = SPI_IER_TXEMPTY;
				b->tx_busy = 2;
			}
		}

		if (sr & SPI_SR_RXBUFF) {
			if (b->rx->data)
				feed_rx(b);
			else {
				s->SPI_IDR = SPI_IDR_RXBUFF;
				b->rx_busy = 0;
			}
		}
	}

	if (b->rx_busy || b->tx_busy)
		return;

	s->SPI_IDR = SPI_IDR_TXEMPTY | SPI_IDR_TXBUFE | SPI_IDR_RXBUFF;
	b->pdc->PERIPH_PTCR = PERIPH_PTCR_RXTDIS | PERIPH_PTCR_TXTDIS;
	b->rx = b->tx = 0;

	if (b->active) {
		if (devices[b->now.dev].cs != PIN_NONE &&
		    !devices[b->now.dev].hold)
			pin_set_active(devices[b->now.dev].cs, false);
		if (b->now.done)
			b->now.done(b->now.arg);

		b->active = false;
	}

	if (xQueueReceiveFromISR(b->queue, &b->now, &wake)) {
		FAIL_IF(!begin(b, &b->now));
		b->active = true;
	}

	portYIELD_FROM_ISR(wake);
}

#ifdef BOARD_SPI0
void BOARD_SPI0_Handler(void)
{
	interrupt(&buses[0]);
}
#endif

void BOARD_SPI1_Handler(void)
{
	interrupt(&buses[1]);
}

void BOARD_SPI2_Handler(void)
{
	interrupt(&buses[2]);
}

/* a device of this board, on a bus of this board */
static bool usable(uint8_t dev)
{
	return dev < sizeof devices / sizeof *devices && devices[dev].hz &&
	       buses[devices[dev].bus].spi;
}

static void finished(void *bus)
{
	((struct bus *)bus)->waiting = false;
}

uint32_t spi_queue_code(uint8_t dev, const struct spi_part *rx,
                        const struct spi_part *tx, void (*done)(void *),
                        void *arg)
{
	if (!usable(dev))
		return 1;

	struct bus *b = &buses[devices[dev].bus];
	struct job j = { dev, rx, tx, done, arg };

	if (!spi_bus_started(devices[dev].bus))
		spi_bus_init(devices[dev].bus);
	if (__get_IPSR()) {
		BaseType_t wake = pdFALSE;
		if (xQueueSendFromISR(b->queue, &j, &wake) != pdTRUE)
			return 0xF;

		portYIELD_FROM_ISR(wake);
		b->spi->SPI_IER = SPI_IER_TXEMPTY;
		return 0;
	}

	if (!spi_lock(dev)) {
		debug_log("SPI: Bus lock error, message dropped\n");
		return 1;
	}

	if (xQueueSend(b->queue, &j, 0) != pdTRUE) {
		spi_unlock(dev);
		return 0xF;
	}

	b->spi->SPI_IER = SPI_IER_TXEMPTY;
	spi_unlock(dev);

	return 0;
}

bool spi_queue(uint8_t dev, const struct spi_part *rx,
               const struct spi_part *tx, void (*done)(void *), void *arg)
{
	return spi_queue_code(dev, rx, tx, done, arg) == 0;
}

uint32_t spi_transfer_code(uint8_t dev, const struct spi_part *rx,
                           const struct spi_part *tx)
{
	if (!usable(dev))
		return 1;

	struct bus *b = &buses[devices[dev].bus];
	uint32_t r, n = 200000;

	if (!spi_lock(dev)) {
		debug_log("SPI: Bus lock error, message dropped\n");
		return 1;
	}

	b->waiting = true;
	r = spi_queue_code(dev, rx, tx, finished, b);
	if (!r) {
		while (b->waiting) {
			if (!n) {
				debug_log("SPI: transfer timeout\n");
				r = 0xD;
				break;
			}

			delay_us(1);
			n--;
		}
	}

	b->waiting = false;
	spi_unlock(dev);

	return r;
}

bool spi_transfer(uint8_t dev, const struct spi_part *rx,
                  const struct spi_part *tx)
{
	return spi_transfer_code(dev, rx, tx) == 0;
}

void spi_when_quiet(unsigned except, void (*f)(void))
{
	if (__get_IPSR()) {
		f();
		return;
	}

	for (uint32_t n = 0;; n++) {
		uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
		bool quiet = true;

		for (unsigned i = 0; i < 3; i++)
			if (i != except &&
			    (buses[i].active ||
			     (buses[i].queue &&
			      uxQueueMessagesWaitingFromISR(buses[i].queue))))
				quiet = false;
		if (quiet || n >= 10000) {
			f();
			portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
			return;
		}

		portCLEAR_INTERRUPT_MASK_FROM_ISR(m);
		delay_us(1);
	}
}

bool spi_lock(uint8_t dev)
{
	FAIL_IF(__get_IPSR()); /* it waits, so never from an interrupt */
	return xSemaphoreTakeRecursive(buses[devices[dev].bus].lock, 1000) ==
	       pdTRUE;
}

void spi_unlock(uint8_t dev)
{
	FAIL_IF(__get_IPSR());
	FAIL_IF(xSemaphoreGiveRecursive(buses[devices[dev].bus].lock) !=
	        pdTRUE);
}

void spi_start(void)
{
	static StaticSemaphore_t m[3];
	static StaticQueue_t q[3];
	static uint8_t space[3][5 * sizeof(struct job)];

	for (int i = 0; i < 3; i++) {
		buses[i].lock = xSemaphoreCreateRecursiveMutexStatic(&m[i]);
		buses[i].queue = xQueueCreateStatic(5, sizeof(struct job),
		                                    space[i], &q[i]);
		FAIL_IF(!buses[i].queue);
	}
}

static const struct {
	const char *name;
	uint8_t dev;
} names[] = { BOARD_SPI_NAMES };

#define NAMES (sizeof names / sizeof *names)

uint8_t spi_find(const char *name)
{
	for (unsigned i = 0; i < NAMES; i++)
		if (!strcasecmp(name, names[i].name))
			return names[i].dev;

	debug_log("SPI: bad device %s\n", name);
	return SPI_NONE;
}

/* the board's i-th name and the bus it is on; no name once past the last */
const char *spi_name(unsigned i, unsigned *on_bus)
{
	if (i >= NAMES)
		return 0;

	*on_bus = devices[names[i].dev].bus;
	return names[i].name;
}

uint8_t spi_select_pin(uint8_t dev)
{
	if (dev >= sizeof devices / sizeof *devices)
		return 0xFF;
	return dev == SPI_ICE40 ? 19 : devices[dev].cs;
}

uint8_t spi_ready_pin(uint8_t dev)
{
	return usable(dev) ? devices[dev].ready : 0xFF;
}
