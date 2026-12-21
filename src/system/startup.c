/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "startup.h"
#include <stddef.h>

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss;
int main(void);
void Reset_Handler(void);
void SystemInit(void);

void Default_Handler(void)
{
	/* wait for the watchdog */
	for (;;) {
	}
}

#define WEAK __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void) WEAK;
void HardFault_Handler(void) WEAK;
void MemManage_Handler(void) WEAK;
void BusFault_Handler(void) WEAK;
void UsageFault_Handler(void) WEAK;
void SVC_Handler(void) WEAK;
void DebugMon_Handler(void) WEAK;
void PendSV_Handler(void) WEAK;
void SysTick_Handler(void) WEAK;
void FLEXCOM0_Handler(void) WEAK;
void FLEXCOM1_Handler(void) WEAK;
void FLEXCOM2_Handler(void) WEAK;
void FLEXCOM3_Handler(void) WEAK;
void FLEXCOM4_Handler(void) WEAK;
void FLEXCOM5_Handler(void) WEAK;
void FLEXCOM6_Handler(void) WEAK;
void FLEXCOM7_Handler(void) WEAK;
void PIOA_Handler(void) WEAK;
void PIOB_Handler(void) WEAK;
void TC0_Handler(void) WEAK;
void TC1_Handler(void) WEAK;
void TC2_Handler(void) WEAK;
void TC3_Handler(void) WEAK;
void TC4_Handler(void) WEAK;
void TC5_Handler(void) WEAK;
void ADC_Handler(void) WEAK;
void UDP_Handler(void) WEAK;

#define D Default_Handler
typedef void (*vec)(void);
/* 16 system and 50 interrupt slots */
__attribute__((section(".vectors"), used)) static const vec vectors[66] = {
	(vec)0x20027C00,
	Reset_Handler,
	NMI_Handler,
	HardFault_Handler,
	MemManage_Handler,
	BusFault_Handler,
	UsageFault_Handler,
	0,
	0,
	0,
	0,
	SVC_Handler,
	DebugMon_Handler,
	0,
	PendSV_Handler,
	SysTick_Handler,
	/*  0 */ D,
	D,
	D,
	D,
	D,
	D,
	D,
	FLEXCOM7_Handler,
	/*  8 */ FLEXCOM0_Handler,
	FLEXCOM1_Handler,
	0,
	PIOA_Handler,
	PIOB_Handler,
	D,
	FLEXCOM2_Handler,
	D,
	/* 16 */ D,
	D,
	D,
	FLEXCOM3_Handler,
	FLEXCOM4_Handler,
	FLEXCOM5_Handler,
	FLEXCOM6_Handler,
	TC0_Handler,
	/* 24 */ TC1_Handler,
	TC2_Handler,
	TC3_Handler,
	TC4_Handler,
	TC5_Handler,
	ADC_Handler,
	D,
	0,
	/* 32 */ 0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	/* 40 */ 0,
	0,
	0,
	0,
	0,
	0,
	0,
	D,
	/* 48 */ UDP_Handler,
	D
};

void SystemInit(void)
{
	SCB->CPACR |= 0xFu << 20;
	EFC->EEFC_FMR = EEFC_FMR_FWS(5) | EEFC_FMR_CLOE;
}

void *memset(void *d, int c, size_t n)
{
	volatile uint8_t *p = d;

	while (n--)
		*p++ = (uint8_t)c;
	return d;
}

void *memcpy(void *d, const void *s, size_t n)
{
	volatile uint8_t *p = d;
	const uint8_t *q = s;

	while (n--)
		*p++ = *q++;
	return d;
}

__attribute__((used, noreturn)) static void c_startup(void)
{
	const uint32_t *s = &_sidata;

	for (uint32_t *d = &_sdata; d < &_edata;)
		*d++ = *s++;
	for (uint32_t *d = &_sbss; d < &_ebss;)
		*d++ = 0;

	main();
	for (;;) {
	}
}

__attribute__((naked)) void Reset_Handler(void)
{
	__asm volatile("ldr r0, =SystemInit \n blx r0 \n"
	               "ldr r0, =0x20028000 \n mov sp, r0 \n"
	               "ldr r0, =c_startup  \n bx r0 \n .ltorg");
}
