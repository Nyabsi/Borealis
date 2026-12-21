/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "uart.h"
#include "board_def.h"
#include "pins.h"
#include "shell.h"
#include <flexcom.h>
#include <usart.h>

static struct {
	char text[128];
	volatile uint8_t in, out;
	volatile bool sending, on;
} tx;

static void irq_on(IRQn_Type irq, uint32_t priority)
{
	NVIC_DisableIRQ(irq);
	NVIC_ClearPendingIRQ(irq);
	NVIC_SetPriority(irq, priority);
	NVIC_EnableIRQ(irq);
}

void uart_init(void)
{
	const sam_usart_opt_t opt = {
		460800, US_MR_CHRL_8_BIT, US_MR_PAR_NO, 0, 0, 0
	};

	flexcom_enable(BOARD_UART_FLEXCOM);
	flexcom_set_opmode(BOARD_UART_FLEXCOM, FLEXCOM_USART);
	usart_init_rs232(BOARD_UART, &opt, MCK_HZ);
	BOARD_UART->US_IDR = 0xFFFFFFFF;
	BOARD_UART->US_CR = US_CR_TXEN;
	pin_select(PIN_UART_TX, true);
	pin_setup(PIN_UART_TX);
	BOARD_UART->US_CR = US_CR_RXEN;
	BOARD_UART->US_IER = US_IER_RXRDY;
	irq_on(BOARD_UART_IRQn, 11);
	pin_select(PIN_UART_RX, true);
	pin_setup(PIN_UART_RX);
	tx.on = true;
}

int uart_put(char c)
{
	if (!tx.on)
		return 1;
	if (tx.out == tx.in && usart_write(BOARD_UART, (uint8_t)c) == 0)
		return 0;

	usart_disable_interrupt(BOARD_UART, US_IDR_TXRDY);
	tx.sending = false;

	if ((uint8_t)(tx.in + 1) % sizeof tx.text == tx.out) {
		while (usart_write(BOARD_UART, (uint8_t)tx.text[tx.out])) {
		}

		tx.out = (tx.out + 1) % sizeof tx.text;
	}

	tx.text[tx.in] = c;
	tx.in = (tx.in + 1) % sizeof tx.text;
	tx.sending = true;
	usart_enable_interrupt(BOARD_UART, US_IER_TXRDY);

	return 0;
}

static struct {
	uint8_t text[64];
	volatile uint8_t in, out;
} rx;

bool uart_key(uint8_t *c)
{
	if (!tx.on || rx.in == rx.out)
		return false;

	*c = rx.text[rx.out];
	rx.out = (rx.out + 1) % sizeof rx.text;
	if (rx.out != rx.in)
		shell_wake(1);
	return true;
}

void BOARD_UART_Handler(void)
{
	if (!tx.on)
		return;
	if (tx.sending && usart_is_tx_ready(BOARD_UART)) {
		if (tx.out != tx.in) {
			irqflags_t f = cpu_irq_save();

			if (usart_write(BOARD_UART, (uint8_t)tx.text[tx.out]) ==
			    0)
				tx.out = (tx.out + 1) % sizeof tx.text;

			cpu_irq_restore(f);
		} else
			usart_disable_interrupt(BOARD_UART, US_IDR_TXRDY);
	}

	if (usart_is_rx_ready(BOARD_UART)) {
		uint32_t c;
		if (usart_read(BOARD_UART, &c) == 0) {
			rx.text[rx.in] = (uint8_t)c;
			shell_wake(1);
			rx.in = (rx.in + 1) % sizeof rx.text;
			if (rx.in == rx.out)
				rx.out = (rx.out + 1) % sizeof rx.text;
		}
	}
}
