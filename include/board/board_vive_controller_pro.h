/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

/* HTC "VIVE Controller Pro MV" (2018) [0x810200xx, 0x830200xx] */

#ifndef BOARD_VIVE_CONTROLLER_PRO_H
#define BOARD_VIVE_CONTROLLER_PRO_H

#define BOARD_ACCEPTS(hwid) ((hwid) >> 8 == 0x810200 || (hwid) >> 8 == 0x830200)
/* the hardware ID of a board that has none stored */
#define BOARD_HWID_UNSET 0x81020006

/* a 32 kHz crystal */
#define BOARD_SLCK_BYPASS 0

#define BOARD_SOFT_OFF_AGAIN_MS 500

/* the console */
#define BOARD_UART USART0
#define BOARD_UART_FLEXCOM FLEXCOM0
#define BOARD_UART_IRQn FLEXCOM0_IRQn
#define BOARD_UART_Handler FLEXCOM0_Handler

#define BOARD_TWI TWI2
#define BOARD_TWI_FLEXCOM FLEXCOM2
#define BOARD_TWI_IRQn FLEXCOM2_IRQn
#define BOARD_TWI_Handler FLEXCOM2_Handler

/* bus 0 has the trackpad's chip */
#define BOARD_SPI0 SPI1
#define BOARD_SPI0_FLEXCOM FLEXCOM1
#define BOARD_SPI0_PDC PDC_SPI1
#define BOARD_SPI0_IRQn FLEXCOM1_IRQn
#define BOARD_SPI0_Handler FLEXCOM1_Handler

/* bus 1 has the IMU, IMU (fast) and radio */
#define BOARD_SPI1 SPI3
#define BOARD_SPI1_FLEXCOM FLEXCOM3
#define BOARD_SPI1_PDC PDC_SPI3
#define BOARD_SPI1_IRQn FLEXCOM3_IRQn
#define BOARD_SPI1_Handler FLEXCOM3_Handler

/* bus 2 has FPGA data and FPGA configuration */
#define BOARD_SPI2 SPI5
#define BOARD_SPI2_FLEXCOM FLEXCOM5
#define BOARD_SPI2_PDC PDC_SPI5
#define BOARD_SPI2_IRQn FLEXCOM5_IRQn
#define BOARD_SPI2_Handler FLEXCOM5_Handler

#define BOARD_IMU_DRIVERS &imu_invensense
#define BOARD_REMAP_AT_INTAKE 1

/* clang-format off */

#define BOARD_PINS                                                             \
        /*  0 UART TX        */ { PA(10), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /*  1 UART RX        */ { PA(9), 0, PERIPH | ACT_HIGH },               \
        /*  2 SPI bus 0 SCK  */ { PA(27), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /*  3 SPI bus 0 MISO */ { PB(2), 0, PERIPH | ACT_HIGH },               \
        /*  4 SPI bus 0 MOSI */ { PB(3), 0, PERIPH | OUTPUT | ACT_HIGH },      \
        /*  5 trackpad CS    */ { PA(28), PULLUP, OUTPUT },                    \
        /*  6 buttons        */ { PA(19), PULLUP | DEBOUNCE, 0 },              \
        /*  7                */ { PB(10), PULLUP | DEBOUNCE, 0 },              \
        /*  8                */ { PA(17), PULLUP | DEBOUNCE, 0 },              \
        /*  9                */ { PB(11), PULLUP | DEBOUNCE, 0 },              \
        /* 10                */ { PA(29), PULLUP, OUTPUT | ACT_HIGH },         \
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
        /* 23                */ { VIRT(0x84), 0, OUTPUT | ACTIVE },            \
        /* 24 IMU IRQ        */ { PA(24), PULLDOWN | GLITCH, ACT_HIGH },       \
        /* 25 cable (VBUS)   */ { PA(20), DEBOUNCE, ACT_HIGH },                \
        /* 26 radio IRQ      */ { PB(8), PULLDOWN | GLITCH, ACT_HIGH },        \
        /* 27 FPGA data rdy  */ { PB(9), PULLDOWN | GLITCH, ACT_HIGH },        \
        /* 28 FPGA demod rdy */ { PA(26), PULLDOWN | GLITCH, ACT_HIGH },       \
        /* 29 FPGA reset     */ { PB(12), PULLUP, OUTPUT },                    \
        /* 30 sensor power   */ { PA(31), PULLDOWN, OUTPUT | ACT_HIGH },       \
        /* 31 FPGA CRESET    */ { PA(18), PULLUP, OUTPUT },                    \
        /* 32 FPGA CDONE     */ { PA(25), PULLDOWN, ACT_HIGH },                \
        /* 33-38 LED pins    */ { NONE, 0, 0 },                                \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        /* 39 haptics enable */ { PA(15), 0, OUTPUT | ACT_HIGH },              \
        /* 40 haptics timer  */ { PA(16), MUX_B, PERIPH | OUTPUT | ACT_HIGH }, \
        /* 41 trackpad ready */ { PA(30), PULLDOWN | GLITCH, ACT_HIGH },       \
        /* 42 trigger supply */ { PB(1), 0, OUTPUT | ACT_HIGH },               \
        /* 43-46             */ { NONE, 0, 0 },                                \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        /* 47 system button  */ { PA(2), PULLUP | DEBOUNCE, 0 },               \
        /* 48                */ { NONE, 0, 0 },                                \
        /* 49 USB D+         */ { PA(22), 0, ACT_HIGH },                       \
        /* 50 USB D-         */ { PA(21), 0, ACT_HIGH },                       \
        /* 51                */ { NONE, 0, 0 },

#define BOARD_IRQ_PINS                 \
        { 22, FALLS, 0 },              \
        { PIN_CABLE, CHANGES, 0 },     \
        { PIN_IMU, RISES, 1 },         \
        { PIN_RADIO, RISES, 1 },       \
        { PIN_FPGA_READY, RISES, 0 },  \
        { PIN_FPGA_DEMOD, RISES, 0 },  \
        { 41, RISES, 0 },              \
        { 8, CHANGES, 0 },             \
        { 6, CHANGES, 0 },             \
        { 7, CHANGES, 0 },             \
        { 9, CHANGES, 0 },             \
        { PIN_BUTTON, CHANGES, 0 },

#define BOARD_PLACES                           \
        { F_FPGA_PIN_4, 23 },                  \
        { 19, 22 },                            \
        { F_IMU, PIN_IMU },                    \
        { F_CABLE, PIN_CABLE },                \
        { F_FPGA_DEMOD, PIN_FPGA_DEMOD },      \
        { F_FPGA_RESET, 29 },                  \
        { F_FPGA_CRESET, 31 },                 \
        { F_FPGA_DONE, 32 },                   \
        { F_FPGA_POWER, 30 },                  \
        { F_HAPTICS_OUT, 3 },                  \
        { F_HAPTICS, 39 },                     \
        { F_TRIGGER, 0 },                      \
        { F_SYSTEM_BUTTON, PIN_BUTTON },       \
        { 22, 10 },                            \
        { F_TRACKPAD, SPI_CIRQUE },

#define BOARD_BUTTONS 8, 6, 7, 9, PIN_BUTTON

#define BOARD_BUTTON_FUNCTIONS         \
        { 6, 0 },                      \
        { 7, BUTTON_TRIGGER },         \
        { 9, 2 },                      \
        { PIN_BUTTON, BUTTON_SYSTEM }, \
        { 8, 4 },                      \
        { PIN_BUTTON, BUTTON_PAIR },   \
        { 8, BUTTON_PAIR_WITH },

#define BOARD_ADC { 4, 4, 0x0A, 42, 2000 },

#define BOARD_TIMERS { 1, 5, PIN_NONE, 40, 0 },

#define BOARD_SPI_DEVICES                                                  \
        [SPI_CIRQUE] = { 20000000, 0, 1, 5, 41, 0, 0, false },             \
        [SPI_IMU] = { 1000000, 1, 0, 14, PIN_NONE, 0, 1, false },          \
        [SPI_RADIO] = { 6000000, 0, 1, 15, 26, 180, 1, true },             \
        [SPI_FPGA] = { 10000000, 0, 0, 19, 27, 0, 2, false },              \
        [SPI_ICE40] = { 10000000, 1, 0, PIN_NONE, PIN_NONE, 0, 2, false }, \
        [SPI_IMU_FAST] = { 20000000, 1, 0, 14, PIN_NONE, 0, 1, false },

#define BOARD_SPI0_DEVICES 1, { { 5, 41 } }
#define BOARD_SPI1_DEVICES 3, { { 14, 255 }, { 14, 255 }, { 15, 26 } }

#define BOARD_SPI_NAMES                       \
        { "cirque_0", SPI_CIRQUE },           \
        { "imu_mpu6500", SPI_IMU },           \
        { "imu_mpu6500_fast", SPI_IMU_FAST }, \
        { "radio", SPI_RADIO },               \
        { "fpga_data", SPI_FPGA },            \
        { "ice40_config", SPI_ICE40 },

#define BOARD_I2C_DEVICES                                             \
        { 400000, 0x6B, "bq24297" },     { 100000, 0x55, "bq27xxx" }, \
        { 100000, 0x0B, "bq27520_rom" }, { 400000, 0x30, "lp5562" },

#define BOARD_LEDS { &led_lp5562, { 3 } },

#define BOARD_DEFAULTS                                         \
        { "vrc", FLAG, 1, 0 },                                 \
        { "radio", FLAG, 1, 0 },                               \
        { "charge_voltage_limit_mv", NUMBER, 4400, 0 },        \
        { "recharge_voltage_mv", NUMBER, 100, 0 },             \
        { "charge_current_ma", NUMBER, 512, 0 },               \
        { "charge_term_current_ma", NUMBER, 128, 0 },          \
        { "sys_min_voltage_mv", NUMBER, 3500, 0 },             \
        { "batt_percentage_auto_off", NUMBER, 5, 0 },          \
        { "charging_low_temp_threshold_c", NUMBER, 10, 0 },    \
        { "charge_current_low_temp_ma", NUMBER, 256, 0 },      \
        { "charge_current_nominal_usb_ma", NUMBER, 512, 0 },   \
        { "charge_current_nominal_ac_ma", NUMBER, 768, 0 },    \
        { "use_bq72xxx_ext_ts", FLAG, 1, 0 },                  \
        { "haptics", FLAG, 1, 0 },                             \
        { "trackpad", FLAG, 1, 0 },                            \
        { "trackpad_swap_xy", FLAG, 1, 0 },                    \
        { "trackpad_range_xmin", NUMBER, 370, 0 },             \
        { "trackpad_range_xmax", NUMBER, 1870, 0 },            \
        { "trackpad_range_ymin", NUMBER, 1980, 0 },            \
        { "trackpad_range_ymax", NUMBER, 420, 0 },             \
        { "trigger", FLAG, 1, 0 },                             \
        { "trigger_field_min", NUMBER, 650, 0 },               \
        { "trigger_field_max", NUMBER, 1300, 0 },              \
        { "pairing_button_press_ms", NUMBER, 2000, 0 },        \
        { "power_on_button_press_ms", NUMBER, 650, 0 },        \
        { "power_off_button_press_ms", NUMBER, 3000, 0 },      \
        { "sensor_env_on_pin_a", NUMBER, 0, 0 },               \
        { "led_driver_current_r", NUMBER, 20, 0 },             \
        { "led_driver_current_g", NUMBER, 20, 0 },             \
        { "led_driver_current_b", NUMBER, 20, 0 },             \
        { "led_driver_current_w", NUMBER, 20, 0 },             \
        { "led_driver_brightness_r", NUMBER, 100, 0 },         \
        { "led_driver_brightness_g", NUMBER, 100, 0 },         \
        { "led_driver_brightness_b", NUMBER, 100, 0 },         \
        { "led_driver_brightness_w", NUMBER, 100, 0 },         \
        { "led_color_blue", NUMBER, 0x000068, 0 },             \
        { "led_color_green", NUMBER, 0x001000, 0 },            \
        { "led_color_red", NUMBER, 0x930000, 0 },              \
        { "led_color_orange", NUMBER, 0xC00F00, 0 },           \
        { "led_color_white", NUMBER, 0x606060, 0 },            \
        { "fpga_gpio_0", STRING, 0, "led" },                   \
        { "fpga_gpio_4", STRING, 0, "gpio_out" },

/* clang-format on */

#endif
