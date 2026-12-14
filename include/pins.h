/*
pins.h - GPIO assignments for the ESP32 DevKit V1 (30-pin, ESP-WROOM-32).

Strapping pins are avoided on purpose:
	GPIO0   boot mode (BOOT button)                         - not used
	GPIO2   must be low/floating to enter download mode     - on-board LED only (has a pull-down)
	GPIO5   SDIO timing, must be high at boot               - W5500 CS: idles high, which is what it wants
	GPIO12  flash voltage: HIGH at boot selects 1.8V flash   - NOT USED.  Anything that pulls it up
	        and the board will not start                      (e.g. the W5500's RST pull-up) bricks boot
	GPIO15  LOW at boot silences the boot log                - not used
GPIO1/3 are the USB serial port.  GPIO34/35/36/39 are input-only and have NO internal pull-ups.

Spare: GPIO36 (VP), GPIO39 (VN) - input only.
*/
#pragma once

#include <stdint.h>

// RS485 transceiver on UART2.  DE/RE is driven even if the module is the auto-direction type
// (where it is simply left unconnected).
constexpr int PIN_RS485_RX = 16;		// RX2  <- transceiver RO / TXD
constexpr int PIN_RS485_TX = 17;		// TX2  -> transceiver DI / RXD
constexpr int PIN_RS485_DE_RE = 33;		// High = transmit
constexpr uint8_t RS485_UART_NUM = 2;

// I2C: SH1106G 1.3" 128x64 OLED (4-pin, no reset line)
constexpr int PIN_I2C_SDA = 21;
constexpr int PIN_I2C_SCL = 22;
constexpr int8_t PIN_OLED_RESET = -1;

// W5500 Ethernet on VSPI
constexpr int PIN_W5500_SCK = 18;
constexpr int PIN_W5500_MISO = 19;
constexpr int PIN_W5500_MOSI = 23;
constexpr int PIN_W5500_CS = 5;
constexpr int PIN_W5500_INT = 4;
constexpr int PIN_W5500_RST = 13;

// Navigation module (5-way joystick + SET + RST).  COM goes to GND.
// GPIO32/25/26/27/14 use the ESP32's internal pull-ups.
// GPIO34/35 are input-only with no internal pull-up: fit a 10k resistor from each to 3V3.
// The module's RST button is used as Back - do NOT wire it to the ESP32's EN pin.
constexpr int PIN_KEY_UP = 32;
constexpr int PIN_KEY_DOWN = 25;
constexpr int PIN_KEY_LEFT = 26;
constexpr int PIN_KEY_RIGHT = 27;
constexpr int PIN_KEY_MID = 14;
constexpr int PIN_KEY_SET = 34;			// External 10k pull-up required
constexpr int PIN_KEY_BACK = 35;		// External 10k pull-up required (module's RST button)

// On-board blue LED, active HIGH
constexpr int PIN_STATUS_LED = 2;
constexpr bool STATUS_LED_ACTIVE_HIGH = true;
