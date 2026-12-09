#pragma once

// ============================================================================
// BlockCity RTOS v2 Hardware Pin Configuration
// Symmetric sensor layout for ESP32-1 (Land A) and ESP32-2 (Land B)
// Sensors: DHT11 + MQ-02 Gas ONLY (LDR removed; external Sun LEDs postponed)
// ============================================================================

// External 24-Hour Day (Blue/White GPIO25) & Night (Orange/Yellow GPIO26) Sun LEDs
#define ENABLE_SUN_LEDS 1

// --- Land A (ESP32-1) & Land B (ESP32-2) Per-Land Pins ---
// IMPORTANT: Analog inputs MUST use ADC1 (GPIO 32-39).
// ADC2 pins are unusable while Wi-Fi / ESP-MESH is active.
#define PIN_DHT         21   // DHT11 Data (use 4.7k-10k pull-up if bare 4-pin sensor)
#define PIN_MQ_AO       34   // ADC1_CH6: MQ-02 Analog Out via 1k+2k voltage divider (<=3.33V)
#define PIN_STATUS_LED   2   // Onboard ESP32 Blue Status LED (Land A heartbeat / Land B state)
#define PIN_WAKE_BTN    33   // Land B External Hello/Wake Input (INPUT_PULLUP)

#if ENABLE_SUN_LEDS
#define PIN_LED_WHITE   25
#define PIN_LED_YELLOW  26
#define PIN_FAN_ALERT   32
#endif

// PWM Settings (Arduino Core 3.x ledcAttach / ledcAttachChannel)
#define PWM_FREQ_HZ     5000
#define PWM_RES_BITS    8

// --- AI Thinker ESP32-CAM Pinout ---
#define PWDN_GPIO_NUM   32
#define RESET_GPIO_NUM  -1
#define XCLK_GPIO_NUM    0
#define SIOD_GPIO_NUM   26
#define SIOC_GPIO_NUM   27
#define Y9_GPIO_NUM     35
#define Y8_GPIO_NUM     34
#define Y7_GPIO_NUM     39
#define Y6_GPIO_NUM     36
#define Y5_GPIO_NUM     21
#define Y4_GPIO_NUM     19
#define Y3_GPIO_NUM     18
#define Y2_GPIO_NUM      5
#define VSYNC_GPIO_NUM  25
#define HREF_GPIO_NUM   23
#define PCLK_GPIO_NUM   22
#define CAM_FLASH_LED    4
