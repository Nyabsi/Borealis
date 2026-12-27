/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

/* Valve Index Controller [0x1108xxxx-0x110Fxxxx] */

#ifndef BOARD_INDEX_CONTROLLER_H
#define BOARD_INDEX_CONTROLLER_H

#define BOARD_ACCEPTS(hwid) ((hwid) >> 16 >= 0x1108 && (hwid) >> 16 <= 0x110F)
/* a board with no hardware ID stored counts as the last revision, right hand */
#define BOARD_HWID_UNSET 0x110F0009

/* a 32 kHz crystal */
#define BOARD_SLCK_BYPASS 0

/* capacitive finger tracking (capsense.c) */
#define BOARD_CAPSENSE 1

#define BOARD_CRITICAL_CUT_OFF
#define BOARD_OTG_OFF_AT_RESET
#define BOARD_BATTERY_START_WAITS
#define BOARD_SOFT_OFF_AGAIN_MS 500
#define BOARD_POWER_TASK_STOPS

/* the console */
#define BOARD_UART USART0
#define BOARD_UART_FLEXCOM FLEXCOM0
#define BOARD_UART_IRQn FLEXCOM0_IRQn
#define BOARD_UART_Handler FLEXCOM0_Handler

#define BOARD_TWI TWI2
#define BOARD_TWI_FLEXCOM FLEXCOM2
#define BOARD_TWI_IRQn FLEXCOM2_IRQn
#define BOARD_TWI_Handler FLEXCOM2_Handler

/* bus 0 has the trackpad's and the fingers' capacitive sensing chips */
#define BOARD_SPI0 SPI1
#define BOARD_SPI0_FLEXCOM FLEXCOM1
#define BOARD_SPI0_PDC PDC_SPI1
#define BOARD_SPI0_IRQn FLEXCOM1_IRQn
#define BOARD_SPI0_Handler FLEXCOM1_Handler

/* bus 1 has the IMU, under its three names, and the radio */
#define BOARD_SPI1 SPI3
#define BOARD_SPI1_FLEXCOM FLEXCOM3
#define BOARD_SPI1_PDC PDC_SPI3
#define BOARD_SPI1_IRQn FLEXCOM3_IRQn
#define BOARD_SPI1_Handler FLEXCOM3_Handler

/* bus 2 has FPGA data and FPGA configuration */
#define BOARD_SPI2 SPI5
#define BOARD_SPI2_FLEXCOM FLEXCOM5
#define BOARD_SPI2_PDC PDC_SPI5
#define BOARD_USB_REPORTS_INDEX
#define BOARD_SPI2_IRQn FLEXCOM5_IRQn
#define BOARD_SPI2_Handler FLEXCOM5_Handler

#define BOARD_IMU_DRIVERS &imu_invensense
#define BOARD_TRACKPAD &trackpad_generic
#define BOARD_REMAP_AT_INTAKE 1
#define BOARD_SLEEP_DESIGN 2
#define BOARD_HAPTICS_INDEX 1
#define BOARD_BEAMS_SET (identity_hwid() >> 8 & 1)
#define BOARD_VRC_REPLY_BYTES 65
/* clang-format off */
#define BOARD_BEAMS                                                       \
        { 0x03FBFFBE,                                                     \
          { 0x0022100E, 0x01504280, 0x02090C20, 0x0080A110 },             \
          { 0x02208000, 0x00480000, 0x00000402, 0x00002800, 0x00110000,   \
            0x00801000, 0x00000204, 0x01004000, 0x00020100, 0x00000090,   \
            0x00000028 } },                                               \
        { 0x01FFF7FE,                                                     \
          { 0x01304480, 0x008C0118, 0x00028264, 0x00413002 },             \
          { 0x01002008, 0x00008100, 0x00000022, 0x00404000, 0x00000044,   \
            0x00200400, 0x00801000, 0x00080080, 0x00020200, 0x00010010,   \
            0x00140000 } }
/* clang-format on */

/* clang-format off */

#define BOARD_PINS                                                             \
        /*  0 UART TX        */ { PA(10), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /*  1 UART RX        */ { PA(9), 0, PERIPH | ACT_HIGH },               \
        /*  2 SPI bus 0 SCK  */ { PA(27), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /*  3 SPI bus 0 MISO */ { PB(2), 0, PERIPH | ACT_HIGH },               \
        /*  4 SPI bus 0 MOSI */ { PB(3), 0, PERIPH | OUTPUT | ACT_HIGH },      \
        /*  5 sense chip 0 CS */ { PA(28), PULLUP, OUTPUT },                   \
        /*  6 buttons        */ { VIRT(0xC0 + 23), PULLUP, 0 },                \
        /*  7                */ { VIRT(0xC0 + 15), PULLUP, 0 },                \
        /*  8                */ { VIRT(0xC0 + 22), PULLUP, 0 },                \
        /*  9                */ { VIRT(0xC0 + 8), PULLUP, 0 },                 \
        /* 10                */ { NONE, 0, 0 },                                \
        /* 11 SPI bus 1 SCK  */ { PB(13), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /* 12 SPI bus 1 MISO */ { PA(4), 0, PERIPH | ACT_HIGH },               \
        /* 13 SPI bus 1 MOSI */ { PA(3), 0, PERIPH | OUTPUT | ACT_HIGH },      \
        /* 14 IMU CS         */ { PB(14), PULLUP, OUTPUT },                    \
        /* 15 radio CS       */ { PB(15), PULLUP, OUTPUT },                    \
        /* 16 SPI bus 2 SCK  */ { PA(14), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /* 17 SPI bus 2 MISO */ { PA(12), 0, PERIPH | ACT_HIGH },              \
        /* 18 SPI bus 2 MOSI */ { PA(13), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /* 19 FPGA CS        */ { PA(11), 0, OUTPUT },                         \
        /* 20 I2C SCL        */ { PA(5), 0, PERIPH | OUTPUT | ACT_HIGH },      \
        /* 21 I2C SDA        */ { PA(6), 0, PERIPH | OUTPUT | ACT_HIGH },      \
        /* 22 charger IRQ    */ { PB(4), PULLUP | GLITCH, 0 },                 \
        /* 23                */ { NONE, 0, 0 },                                \
        /* 24 IMU IRQ        */ { PA(24), PULLDOWN | GLITCH, ACT_HIGH },       \
        /* 25 cable (VBUS)   */ { PA(20), DEBOUNCE, ACT_HIGH },                \
        /* 26 radio IRQ      */ { PB(8), PULLDOWN | GLITCH, ACT_HIGH },        \
        /* 27 FPGA data rdy  */ { PB(9), PULLDOWN | GLITCH, ACT_HIGH },        \
        /* 28 FPGA demod rdy */ { PB(12), PULLDOWN | GLITCH, ACT_HIGH },       \
        /* 29 FPGA reset     */ { PA(26), PULLUP, OUTPUT },                    \
        /* 30 sensor power   */ { PA(31), PULLDOWN, OUTPUT | ACT_HIGH },       \
        /* 31 FPGA CRESET    */ { PA(1), PULLUP, OUTPUT },                     \
        /* 32 FPGA CDONE     */ { PA(25), PULLDOWN, ACT_HIGH },                \
        /* 33 trigger supply */                                                \
        { VIRT(0xC0 + 7), PULLDOWN, OUTPUT | ACT_HIGH },                       \
        /* 34 squeeze supply */                                                \
        { VIRT(0xC0 + 6), PULLUP, OUTPUT | ACT_HIGH },                         \
        /* 35 stick supply   */                                                \
        { VIRT(0xC0 + 27), PULLDOWN, OUTPUT | ACT_HIGH },                      \
        /* 36-38 LED pins    */ { NONE, 0, 0 },                                \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        /* 39 haptics enable */ { PA(18), 0, OUTPUT | ACT_HIGH },              \
        /* 40 haptics timer  */ { PA(16), MUX_B, PERIPH | OUTPUT | ACT_HIGH }, \
        /* 41 sense 0 ready  */ { PA(30), PULLDOWN | GLITCH, ACT_HIGH },       \
        /* 42                */ { NONE, 0, 0 },                                \
        /* 43 sense chip 1 CS */ { PA(19), PULLUP, OUTPUT },                   \
        /* 44 sense 1 ready  */ { PB(11), PULLDOWN | GLITCH, ACT_HIGH },       \
        /* 45 power line     */ { PA(17), PULLUP | OPEN_DRAIN, 0 },            \
        /* 46 (held active)  */ { PB(0), 0, OUTPUT | ACTIVE },                 \
        /* 47 system button  */ { PA(15), PULLUP | DEBOUNCE, 0 },              \
        /* 48 (held active)  */ { VIRT(0xC0 + 28), 0, OUTPUT | ACTIVE },       \
        /* 49                */ { NONE, 0, 0 },                                \
        /* 50                */ { NONE, 0, 0 },                                \
        /* 51                */ { NONE, 0, 0 },

#define BOARD_IRQ_PINS                 \
        { 22, FALLS, 0 },              \
        { PIN_CABLE, CHANGES, 0 },     \
        { PIN_IMU, RISES, 1 },         \
        { PIN_RADIO, RISES, 1 },       \
        { PIN_FPGA_READY, RISES, 0 },  \
        { PIN_FPGA_DEMOD, RISES, 0 },  \
        { 41, RISES, 0 },              \
        { 44, RISES, 0 },              \
        { PIN_BUTTON, CHANGES, 0 },    \
        { 9, CHANGES, 0 },             \
        { 7, CHANGES, 0 },             \
        { 8, CHANGES, 0 },             \
        { 6, CHANGES, 0 },

#define BOARD_PLACES                           \
        { 19, 22 },                            \
        { F_IMU, PIN_IMU },                    \
        { F_CABLE, PIN_CABLE },                \
        { F_FPGA_DEMOD, PIN_FPGA_DEMOD },      \
        { F_FPGA_RESET, 29 },                  \
        { F_FPGA_CRESET, 31 },                 \
        { F_FPGA_DONE, 32 },                   \
        { F_FPGA_POWER, 30 },                  \
        { F_HAPTICS_OUT, 3 },                  \
        { F_SYSTEM_BUTTON, 45 },               \
        { F_HAPTICS, 39 },                     \
        { F_TRIGGER, 1 },                      \
        { F_STICK_X, 2 },                      \
        { F_STICK_Y, 3 },                      \
        { F_GRIP, 0 },                         \
        { F_SQUEEZE, 4 },                      \
        { F_TRACKPAD, SPI_CIRQUE },            \
        { F_CAPSENSE_PAD, SPI_CIRQUE },        \
        { F_CAPSENSE_GRIP, SPI_CIRQUE_1 },

#define BOARD_BUTTONS PIN_BUTTON, 6, 8, 7, 9

#define BOARD_BUTTON_FUNCTIONS         \
        { 6, 0 },                      \
        { 7, BUTTON_TRIGGER },         \
        { PIN_BUTTON, BUTTON_SYSTEM }, \
        { 8, 4 },                      \
        { 9, 2 },                      \
        { PIN_BUTTON, BUTTON_PAIR },   \
        { 8, BUTTON_PAIR_WITH },

#define BOARD_ADC                              \
        { 5, 5, 0x0A, PIN_NONE, 0 },           \
        { ADC_RADIO + 7, 0, 0, 33, 1000 },     \
        { ADC_RADIO + 1, 0, 0, 35, 250 },      \
        { ADC_RADIO + 2, 0, 0, 35, 250 },      \
        { ADC_RADIO + 3, 0, 0, 34, 250 },

#define BOARD_TIMERS { 1, 5, PIN_NONE, 40, 0 },

#define BOARD_SPI_DEVICES                                                  \
        [SPI_CIRQUE] = { 20000000, 0, 1, 5, 41, 0, 0, false },             \
        [SPI_CIRQUE_1] = { 20000000, 0, 1, 43, 44, 0, 0, false },          \
        [SPI_IMU] = { 1000000, 1, 0, 14, PIN_NONE, 0, 1, false },          \
        [SPI_IMU_FAST] = { 20000000, 1, 0, 14, PIN_NONE, 0, 1, false },    \
        [SPI_IMU_OTHER] = { 10000000, 1, 0, 14, PIN_NONE, 0, 1, false },   \
        [SPI_RADIO] = { 8000000, 0, 1, 15, 26, 180, 1, true },             \
        [SPI_FPGA] = { 10000000, 0, 0, 19, 27, 0, 2, false },              \
        [SPI_ICE40] = { 10000000, 1, 0, PIN_NONE, PIN_NONE, 0, 2, false },

#define BOARD_SPI0_DEVICES 2, { { 5, 41 }, { 43, 44 } }
#define BOARD_SPI1_DEVICES \
        4, { { 14, 255 }, { 14, 255 }, { 14, 255 }, { 15, 26 } }

#define BOARD_SPI_NAMES                       \
        { "cirque_0", SPI_CIRQUE },           \
        { "cirque_1", SPI_CIRQUE_1 },         \
        { "imu_mpu6500", SPI_IMU },           \
        { "imu_mpu6500_fast", SPI_IMU_FAST }, \
        { "imu_icm20602", SPI_IMU_OTHER },    \
        { "radio", SPI_RADIO },               \
        { "fpga_data", SPI_FPGA },            \
        { "ice40_config", SPI_ICE40 },

#define BOARD_I2C_DEVICES                                             \
        { 400000, 0x6B, "bq24297" },     { 100000, 0x55, "bq27xxx" }, \
        { 100000, 0x0B, "bq27520_rom" }, { 400000, 0x30, "lp5562" },  \
        { 400000, 0x4A, "da7280" },

#define BOARD_LEDS { &led_lp5562, { 3 } },

#define BOARD_DEFAULTS                                         \
        { "vrc", FLAG, 1, 0 },                                 \
        { "radio", FLAG, 1, 0 },                               \
        { "charge_voltage_limit_mv", NUMBER, 4320, 0 },        \
        { "charge_current_ma", NUMBER, 896, 0 },               \
        { "charging_low_temp_threshold_c", NUMBER, 15, 0 },    \
        { "charge_current_low_temp_ma", NUMBER, 220, 0 },      \
        { "charging_high_temp_threshold_c", NUMBER, 38, 0 },   \
        { "charge_current_high_temp_ma", NUMBER, 220, 0 },     \
        { "bq27421_design_capacity", UNSIGNED, 1100, 0 },      \
        { "bq27421_design_energy", UNSIGNED, 4180, 0 },        \
        { "bq27421_terminate_voltage", UNSIGNED, 3300, 0 },    \
        { "bq27421_taper_rate", UNSIGNED, 71, 0 },             \
        { "trigger", FLAG, 1, 0 },                             \
        { "trigger_field_min", NUMBER, 400, 0 },               \
        { "trigger_field_max", NUMBER, 700, 0 },               \
        { "thumbstick", FLAG, 1, 0 },                          \
        { "thumbstick_center_x", NUMBER, 2050, 0 },            \
        { "thumbstick_min_x", NUMBER, 1350, 0 },               \
        { "thumbstick_max_x", NUMBER, 2750, 0 },               \
        { "thumbstick_center_y", NUMBER, 2050, 0 },            \
        { "thumbstick_min_y", NUMBER, 1350, 0 },               \
        { "thumbstick_max_y", NUMBER, 2750, 0 },               \
        { "thumbstick_deadzone_raw", NUMBER, 350, 0 },         \
        { "haptics", FLAG, 1, 0 },                             \
        { "fsr", FLAG, 1, 0 },                                 \
        { "power_on_button_press_ms", NUMBER, 400, 0 },        \
        { "led_driver_current_r", NUMBER, 8, 0 },              \
        { "led_driver_current_g", NUMBER, 8, 0 },              \
        { "led_driver_current_b", NUMBER, 8, 0 },              \
        { "led_driver_current_w", NUMBER, 8, 0 },              \
        { "product_name", STRING, 0, "Index Controller" },

/* clang-format on */

#endif
