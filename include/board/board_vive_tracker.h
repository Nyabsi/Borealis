/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

/* HTC "VIVE Tracker Pro MV" (2018) [0x840200xx] */

#ifndef BOARD_VIVE_TRACKER_H
#define BOARD_VIVE_TRACKER_H

#define BOARD_ACCEPTS(hwid) ((hwid) >> 8 == 0x840200)
/* the hardware ID of a board that has none stored */
#define BOARD_HWID_UNSET 0x84020006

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

/* no bus 0, so no SPI flash, trackpad or mapped input */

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
#define BOARD_BEAMS                                                       \
        { 0x003FFFFF,                                                     \
          { 0x00051248, 0x00300914, 0x000884A0, 0x00026003 },             \
          { 0x00020200, 0x00010800, 0x00000500, 0x00006000, 0x00040040,   \
            0x00000014, 0x00100002, 0x00081000, 0x00008080, 0x00000028,   \
            0x00200001 } }
/* clang-format on */
#define BOARD_HAPTICS_GPIO

/* clang-format off */

#define BOARD_PINS                                                             \
        /*  0 UART TX        */ { PA(10), 0, PERIPH | OUTPUT | ACT_HIGH },     \
        /*  1 UART RX        */ { PA(9), 0, PERIPH | ACT_HIGH },               \
        /*  2-5 SPI bus 0    */ { NONE, 0, 0 },                                \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
        /*  6 buttons, on    */ { PA(19), PULLUP | DEBOUNCE, 0 },              \
        /*  7 the pogo pins  */ { PB(10), PULLUP | DEBOUNCE, 0 },              \
        /*  8                */ { PA(17), PULLUP | DEBOUNCE, 0 },              \
        /*  9                */ { PB(11), PULLUP | DEBOUNCE, 0 },              \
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
        /* 40 haptics signal */ { PA(16), PULLUP, OUTPUT | ACT_HIGH },         \
        /* 41-46             */ { NONE, 0, 0 },                                \
        { NONE, 0, 0 },                                                        \
        { NONE, 0, 0 },                                                        \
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
        { F_HAPTICS_SIGNAL, 40 },              \
        { F_SYSTEM_BUTTON, PIN_BUTTON },

#define BOARD_BUTTONS 8, 6, 7, 9, PIN_BUTTON

#define BOARD_BUTTON_FUNCTIONS         \
        { 6, 0 },                      \
        { 7, BUTTON_TRIGGER },         \
        { 9, 2 },                      \
        { PIN_BUTTON, BUTTON_SYSTEM }, \
        { 8, 4 },                      \
        { PIN_BUTTON, BUTTON_PAIR },   \
        { 8, BUTTON_PAIR_WITH },

#define BOARD_ADC

#define BOARD_TIMERS { 1, 5, PIN_NONE, 40, 0 },

#define BOARD_SPI_DEVICES                                                  \
        [SPI_IMU] = { 1000000, 1, 0, 14, PIN_NONE, 0, 1, false },          \
        [SPI_RADIO] = { 6000000, 0, 1, 15, 26, 180, 1, true },             \
        [SPI_FPGA] = { 10000000, 0, 0, 19, 27, 0, 2, false },              \
        [SPI_ICE40] = { 10000000, 1, 0, PIN_NONE, PIN_NONE, 0, 2, false }, \
        [SPI_IMU_FAST] = { 20000000, 1, 0, 14, PIN_NONE, 0, 1, false },

#define BOARD_SPI1_DEVICES 3, { { 14, 255 }, { 14, 255 }, { 15, 26 } }

#define BOARD_SPI_NAMES                       \
        { "imu_mpu6500", SPI_IMU },           \
        { "imu_mpu6500_fast", SPI_IMU_FAST }, \
        { "radio", SPI_RADIO },               \
        { "fpga_data", SPI_FPGA },            \
        { "ice40_config", SPI_ICE40 },

#define BOARD_I2C_DEVICES                                             \
        { 400000, 0x6B, "bq24297" },     { 100000, 0x55, "bq27xxx" }, \
        { 100000, 0x0B, "bq27520_rom" }, { 400000, 0x30, "lp5562" },

#define BOARD_LEDS { &led_lp5562, { 3 } },

#define BOARD_DEFAULTS                                           \
        { "vrc", FLAG, 1, 0 },                                   \
        { "radio", FLAG, 1, 0 },                                 \
        { "charge_voltage_limit_mv", NUMBER, 4400, 0 },          \
        { "recharge_voltage_mv", NUMBER, 100, 0 },               \
        { "charge_current_ma", NUMBER, 512, 0 },                 \
        { "charge_term_current_ma", NUMBER, 128, 0 },            \
        { "sys_min_voltage_mv", NUMBER, 3500, 0 },               \
        { "batt_percentage_auto_off", NUMBER, 5, 0 },            \
        { "use_bq72xxx_ext_ts", FLAG, 1, 0 },                    \
        { "trackpad", FLAG, 0, 0 },                              \
        { "trigger", FLAG, 0, 0 },                               \
        { "haptics", FLAG, 1, 0 },                               \
        { "beam_scheduling", NUMBER, 1, 0 },                     \
        { "button_function_5", STRING, 0, "PA2" },               \
        { "button_function_6", STRING, 0, "PA2" },               \
        { "charging_low_temp_threshold_c", NUMBER, 15, 0 },      \
        { "charge_current_low_temp_ma", NUMBER, 204, 0 },        \
        { "charge_current_nominal_usb_ma", NUMBER, 512, 0 },     \
        { "charge_current_nominal_ac_ma", NUMBER, 768, 0 },      \
        { "power_on_button_press_ms", NUMBER, 650, 0 },          \
        { "power_off_button_press_ms", NUMBER, 5000, 0 },        \
        { "led_driver_current_r", NUMBER, 20, 0 },               \
        { "led_driver_current_g", NUMBER, 20, 0 },               \
        { "led_driver_current_b", NUMBER, 20, 0 },               \
        { "led_driver_current_w", NUMBER, 20, 0 },               \
        { "led_driver_brightness_r", NUMBER, 100, 0 },           \
        { "led_driver_brightness_g", NUMBER, 100, 0 },           \
        { "led_driver_brightness_b", NUMBER, 100, 0 },           \
        { "led_driver_brightness_w", NUMBER, 100, 0 },           \
        { "led_color_blue", NUMBER, 0x000060, 0 },               \
        { "led_color_green", NUMBER, 0x003000, 0 },              \
        { "led_color_red", NUMBER, 0x6E0000, 0 },                \
        { "led_color_orange", NUMBER, 0x601000, 0 },             \
        { "led_color_white", NUMBER, 0x404040, 0 },              \
        { "fpga_gpio_0", STRING, 0, "led" },                     \
        { "fpga_gpio_4", STRING, 0, "gpio_out" },                \
        { "haptics_driver", STRING, 0, "gpio" },                 \
        { "haptics_max_pulse_length_usec", NUMBER, 4000000, 0 }, \
        { "haptic_pulse_width_multiplier", NUMBER, 1000, 0 },

/* clang-format on */

#endif
