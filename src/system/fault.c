/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#include "fault.h"
#include "debug.h"
#include "eventlog.h"
#include "led.h"
#include "wdt_task.h"
#include "recovery.h"
#include <string.h>
#include <delay.h>
#include "FreeRTOS.h"
#include "task.h"
#include "fault_types.h"

void fault_traps_init(void)
{
	SCB->SHCSR |= 7u << 16;
	SCB->CCR |= SCB_CCR_DIV_0_TRP_Msk;
}

static struct fault first, hard; /* first is a bus, memory or usage fault */

static bool debugger(void)
{
	return CoreDebug->DHCSR & 1;
}

__attribute__((noinline)) void halt(void)
{
	if (debugger()) {
		__BKPT(0);
		return;
	}

	uint32_t m = portSET_INTERRUPT_MASK_FROM_ISR();
	wdt_petting = false;
	portCLEAR_INTERRUPT_MASK_FROM_ISR(m);

	if (__get_IPSR())
		for (;;) {
		}
	for (bool on = false;;) {
		on = !on;
		if (on)
			led_now(0xFF0000);
		else
			led_off();

		delay_ms(250);
	}
}

_Noreturn void check_failed(const char *file, uint32_t line)
{
	__disable_irq();
	if (__get_IPSR())
		debug_log("ASSERT FAILED: File:%s Line:%i, Task:ISR\n", file,
		          (int)line);
	else
		debug_log("ASSERT FAILED: File:%s Line:%i, Task:%s\n", file,
		          (int)line,
		          pcTaskGetName(xTaskGetCurrentTaskHandle()));

	log_failed_check(file, (uint16_t)line);
	halt();

	for (;;) {
	}
}

static void print(const struct fault *f)
{
	debug_printf("\n\nfault\n");
	debug_printf("r0:      0x%x\n", (unsigned)f->r0);
	debug_printf("r1:      0x%x\n", (unsigned)f->r1);
	debug_printf("r2:      0x%x\n", (unsigned)f->r2);
	debug_printf("r3:      0x%x\n", (unsigned)f->r3);
	debug_printf("r12:     0x%x\n", (unsigned)f->r12);
	debug_printf("lr:      0x%x\n", (unsigned)f->lr);
	debug_printf("pc:      0x%x\n", (unsigned)f->pc);
	debug_printf("psr:     0x%x\n", (unsigned)f->psr);
	debug_printf("status:  0x%x\n", (unsigned)f->status);
	debug_printf("address: 0x%x\n", (unsigned)f->address);
}

static void print_status(void)
{
	debug_printf("\n\nstatus\n");
	debug_printf("mmfar:   0x%x\n", (unsigned)SCB->MMFAR);
	debug_printf("bfar:    0x%x\n", (unsigned)SCB->BFAR);
	debug_printf("hfsr:    0x%x\n", (unsigned)SCB->HFSR);
	debug_printf("cfsr:    0x%x\n", (unsigned)SCB->CFSR);
	debug_printf("dfsr:    0x%x\n", (unsigned)SCB->DFSR);
	debug_printf("afsr:    0x%x\n", (unsigned)SCB->AFSR);
	debug_printf("shcsr:   0x%x\n\n", (unsigned)SCB->SHCSR);
}

static void print_task(void)
{
	if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
		return;

	TaskHandle_t t = xTaskGetCurrentTaskHandle();
	if (t)
		debug_printf("\n\ntask 0x%x %s\n", (unsigned)(uintptr_t)t,
		             pcTaskGetName(t));
}

static void finish(const char *what, bool both)
{
	debug_time();
	debug_printf("%s", what);

	if (debugger())
		__BKPT(0);

	print(&first);
	if (both)
		print(&hard);

	print_status();
	halt();
}

void fault_bus(const uint32_t *frame)
{
	memcpy(&first, frame, 32);
	first.status = (SCB->CFSR >> 8) & 0xFF;
	first.address = SCB->BFAR;
	print_task();
	finish("*** bus fault ***\n", false);
}

void fault_memory(const uint32_t *frame)
{
	memcpy(&first, frame, 32);
	first.status = SCB->CFSR & 0xFF;
	first.address = SCB->MMFAR;
	print_task();
	finish("*** mem fault ***\n", false);
}

void fault_usage(const uint32_t *frame)
{
	memcpy(&first, frame, 32);
	first.status = SCB->CFSR >> 16;
	print_task();
	finish("*** usage fault ***\n", false);
}

void fault_hard(const uint32_t *frame)
{
	memcpy(&hard, frame, 32);
	hard.status = SCB->HFSR;
	print_task();
	finish("*** hard fault ***\n", true);
}

/* passes on the registers saved on the stack that was in use */
#define ENTRY(name, handler)                                                                       \
	__attribute__((naked)) void name(void)                                                     \
	{                                                                                          \
		__asm volatile(                                                                    \
			"tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n ldr r2, =" #handler \
			"\n bx r2\n");                                                             \
	}
ENTRY(HardFault_Handler, fault_hard)
ENTRY(MemManage_Handler, fault_memory)
ENTRY(BusFault_Handler, fault_bus)
ENTRY(UsageFault_Handler, fault_usage)

void vApplicationStackOverflowHook(TaskHandle_t task, char *name);

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
	debug_printf("\n\nstack overflow %x %s\n", (unsigned)(uintptr_t)task,
	             name);
	if (debugger())
		halt();

	reset_chip(3);
}
