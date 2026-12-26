/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H
#define configCPU_CLOCK_HZ                      119996416UL
#define configTICK_RATE_HZ                      1000
#define configMAX_PRIORITIES                    15
#define configUSE_PREEMPTION                    1
#define configUSE_IDLE_HOOK                     1
#define configUSE_TICK_HOOK                     1
#define configIDLE_SHOULD_YIELD                 0
#define configUSE_APPLICATION_TASK_TAG          1
#define configUSE_16_BIT_TICKS                  0
#define configMAX_TASK_NAME_LEN                 16
#define configMINIMAL_STACK_SIZE                70
#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        0
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_TIMERS                        1
#define configTIMER_TASK_PRIORITY               14
#define configTIMER_QUEUE_LENGTH                32
#define configTIMER_TASK_STACK_DEPTH            256
#define configCHECK_FOR_STACK_OVERFLOW          2
#define configPRIO_BITS                         4
#define configKERNEL_INTERRUPT_PRIORITY         (15 << 4)
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    (5 << 4)
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#define INCLUDE_xTaskGetHandle                  1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1
#define INCLUDE_xTimerPendFunctionCall          1
#define configUSE_TRACE_FACILITY                1
#define configGENERATE_RUN_TIME_STATS           1
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS()
uint32_t load_run_time(void);
#define portGET_RUN_TIME_COUNTER_VALUE()        load_run_time()
void load_switched_out(void);
void load_switched_in(uint32_t tag);
#define traceTASK_SWITCHED_OUT()                load_switched_out()
#define traceTASK_SWITCHED_IN()                 load_switched_in((uint32_t)pxCurrentTCB->pxTaskTag)
#define vPortSVCHandler     SVC_Handler
#define xPortPendSVHandler  PendSV_Handler
#define xPortSysTickHandler SysTick_Handler
#define TASK_TAG_SELF() vTaskSetApplicationTaskTag(NULL, (TaskHookFunction_t)(uintptr_t)uxTaskPriorityGet(NULL))

#endif
