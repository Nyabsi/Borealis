/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "spi_bus.h"
#include "board_def.h"
#include "spi.h"
#include "debug.h"
#include "fault.h"
#include "pins.h"
#include <flexcom.h>

static void irq_on(IRQn_Type irq, uint32_t priority)
{
	NVIC_DisableIRQ(irq);
	NVIC_ClearPendingIRQ(irq);
	NVIC_SetPriority(irq, priority);
	NVIC_EnableIRQ(irq);
}

static const struct {
	Flexcom *flexcom;
	Spi *spi;
	Pdc *pdc;
	IRQn_Type irq;
	uint8_t miso, mosi, sck, ndev;

	struct {
		uint8_t cs, extra;
	} dev[4];
} bus[3] = {
#ifdef BOARD_SPI0
	/* bus 0 has the SPI flash, trackpad and mapped input */
	{ BOARD_SPI0_FLEXCOM, BOARD_SPI0, BOARD_SPI0_PDC, BOARD_SPI0_IRQn, 3, 4,
	  2, BOARD_SPI0_DEVICES },
#else
	{ 0 }, /* not on this board */
#endif
	/* bus 1 has the IMU, IMU (fast) and radio */
	{ BOARD_SPI1_FLEXCOM, BOARD_SPI1, BOARD_SPI1_PDC, BOARD_SPI1_IRQn, 12,
	  13, 11, BOARD_SPI1_DEVICES },
	/* bus 2 has FPGA data and FPGA configuration */
	{ BOARD_SPI2_FLEXCOM,
	  BOARD_SPI2,
	  BOARD_SPI2_PDC,
	  BOARD_SPI2_IRQn,
	  17,
	  18,
	  16,
	  2,
	  { { 19, 27 }, { 19, 27 } } },
};

static void for_all_spi_pins(void (*f)(uint8_t))
{
	for (int b = 0; b < 3; b++) {
		if (!bus[b].spi)
			continue;

		f(bus[b].miso);
		f(bus[b].mosi);
		f(bus[b].sck);

		for (int d = 0; d < bus[b].ndev; d++) {
			f(bus[b].dev[d].cs);
			f(bus[b].dev[d].extra);
		}
	}
}

void spi_pins_off(void)
{
	for_all_spi_pins(pin_off);
}

static void all_pins_setup(void)
{
	for_all_spi_pins(pin_setup);
}

static bool started[3];

bool spi_bus_started(unsigned b)
{
	return started[b];
}

__attribute__((minsize, noinline)) void spi_bus_init(unsigned b)
{
	static const char *const bus_name[3] = { "spi1", "spi3", "spi5" };
	Spi *s = bus[b].spi;

	FAIL_IF(b >= 3);
	FAIL_IF(!bus[b].flexcom);
	FAIL_IF(!bus[b].spi);
	FAIL_IF(!bus[b].pdc);
	flexcom_enable(bus[b].flexcom);
	flexcom_set_opmode(bus[b].flexcom, FLEXCOM_SPI);
	s->SPI_CR = SPI_CR_SPIDIS;
	s->SPI_CR = SPI_CR_SWRST;
	s->SPI_CR = SPI_CR_LASTXFER;
	s->SPI_MR |= SPI_MR_MSTR;
	s->SPI_MR |= SPI_MR_MODFDIS;
	s->SPI_MR &= ~SPI_MR_PCS_Msk; /* chip select 0 */
	s->SPI_MR |= SPI_MR_PCS(0);
	s->SPI_CSR[0] |= SPI_CSR_CPOL;
	s->SPI_CSR[0] &= ~SPI_CSR_NCPHA;
	s->SPI_CSR[0] &= ~SPI_CSR_BITS_Msk; /* 8 bits */
	s->SPI_CSR[0] |= SPI_CSR_BITS_8_BIT;
	s->SPI_CSR[0] &= ~SPI_CSR_SCBR_Msk;
	s->SPI_CSR[0] |= SPI_CSR_SCBR((MCK_HZ + 1000000) / 2000000);
	s->SPI_CSR[0] &= ~(SPI_CSR_DLYBS_Msk | SPI_CSR_DLYBCT_Msk);
	s->SPI_CSR[0] |= 0;
	spi_when_quiet(b, all_pins_setup);
	s->SPI_CR = SPI_CR_SPIEN;
	bus[b].pdc->PERIPH_PTCR = PERIPH_PTCR_RXTDIS | PERIPH_PTCR_TXTDIS;
	const char *name;
	unsigned on, d = 0;

	for (unsigned n = 0; (name = spi_name(n, &on)); n++) {
		if (on != b)
			continue;

		FAIL_IF(d >= bus[b].ndev);
		if (bus[b].dev[d].cs != PIN_NONE)
			pin_setup(bus[b].dev[d].cs);

		debug_log("SPI: %s, %s (%d:%d)\n", bus_name[b], name, (int)b,
		          (int)n);
		d++;
	}

	irq_on(bus[b].irq, 7);
	started[b] = true;
}
