#pragma once

// ==============================================================================
// Another World ESP32 Hardware & Engine Configuration
// ==============================================================================

// ------------------------------------------------------------------------------
// Display Settings (TTGO T-Display ST7789 135x240 / Landscape 240x135)
// ------------------------------------------------------------------------------
#define TFT_DRIVER_ST7789       1

// SPI GPIO Pin definitions for LilyGO TTGO T-Display
#define TFT_PIN_MOSI            19  // SPI MOSI / SDA
#define TFT_PIN_SCLK            18  // SPI SCK / SCL
#define TFT_PIN_CS              5   // Chip Select
#define TFT_PIN_DC              16  // Data / Command
#define TFT_PIN_RST             23  // Reset
#define TFT_PIN_BL              4   // Backlight control
#define TFT_PIN_PWR_EN          14  // Power enable for screen / ADC (must be HIGH)

// SPI Bus Speed (Hz) - ST7789 on ESP32 can run at 27MHz - 40MHz
#define TFT_SPI_FREQ            27000000

// Display Rotation: 1 = Landscape (240x135)
#define TFT_ROTATION            1

// Display Scaling Modes:
// SCALING_MODE_LETTERBOX: Maintains original 16:10 aspect ratio (216x135 centered horizontally)
// SCALING_MODE_STRETCH:   Full screen (240x135 stretch)
#define SCALING_MODE_LETTERBOX  0
#define SCALING_MODE_STRETCH    1

// Active scaling mode selection
#define ACTIVE_SCALING_MODE     SCALING_MODE_LETTERBOX

// Rendering Pipeline Modes:
// RENDER_MODE_FRAMEBUFFER: Classic page buffers (4x 32KB indexed framebuffer)
// RENDER_MODE_DIRECT_COMMAND_NOFB: Zero framebuffer mode (command buffers for BG & FG with direct vector rasterization)
#define RENDER_MODE_FRAMEBUFFER            0
#define RENDER_MODE_DIRECT_COMMAND_NOFB    1

#ifndef ACTIVE_RENDER_MODE
#define ACTIVE_RENDER_MODE                 RENDER_MODE_FRAMEBUFFER
#endif

// ------------------------------------------------------------------------------
// Input Controls Configuration
// ------------------------------------------------------------------------------
// Capacitive Touch Controls (ESP32 Hardware Touch Sensors):
// - LEFT:   GPIO 2  (Touch 2)
// - UP:     GPIO 15 (Touch 3)
// - RIGHT:  GPIO 13 (Touch 4)
// - DOWN:   GPIO 32 (Touch 9)  [Safe non-strapping pin]
// - ACTION: GPIO 27 (Touch 7)
// - JUMP:   GPIO 33 (Touch 8)  [Dedicated touch jump]
// - START:  GPIO 12 (Touch 5)  [Optional Start / Pause / Skip]
#define INPUT_MODE_TOUCH        1

#define PIN_TOUCH_LEFT          2    // Touch 2 (GPIO 2)  -> Move / Run Left
#define PIN_TOUCH_UP            15   // Touch 3 (GPIO 15) -> Climb / Swim Up
#define PIN_TOUCH_RIGHT         13   // Touch 4 (GPIO 13) -> Move / Run Right
#define PIN_TOUCH_DOWN          32   // Touch 9 (GPIO 32) -> Crouch / Drop / Swim Down
#define PIN_TOUCH_ACTION        27   // Touch 7 (GPIO 27) -> Action (Shoot / Shield / Kick / Skip)
#define PIN_TOUCH_JUMP          33   // Touch 8 (GPIO 33) -> Dedicated Touch Jump
#define PIN_TOUCH_START         12   // Touch 5 (GPIO 12) -> Optional Start / Pause / Skip / Select

// Touch sensitivity: touch is registered when capacitance reading drops below this % of baseline
#define TOUCH_THRESHOLD_PERCENT 75   // 75% of calibrated baseline value

// Onboard physical buttons (LilyGO TTGO T-Display) -> JUMP
#define PIN_BTN_ONBOARD_TOP     35   // Button 1 (Top button): GPIO 35 -> JUMP
#define PIN_BTN_ONBOARD_BOTTOM  0    // Button 2 (Bottom / Boot button): GPIO 0 -> JUMP


// ------------------------------------------------------------------------------
// Audio Settings
// ------------------------------------------------------------------------------
// AUDIO_MODE_DISABLED:  No hardware speaker output (Bluetooth audio only)
// AUDIO_MODE_DAC_ESP32: Internal ESP32 8-bit DAC on GPIO 25 (DAC1) and GPIO 26 (DAC2)
// AUDIO_MODE_I2S_DAC:   External I2S DAC (MAX98357A, PCM5102, etc.)
// AUDIO_MODE_PWM:       Simple PWM buzzer
#define AUDIO_MODE_DISABLED     0
#define AUDIO_MODE_DAC_ESP32    1
#define AUDIO_MODE_I2S_DAC      2
#define AUDIO_MODE_PWM          3

// Set ACTIVE_AUDIO_MODE to AUDIO_MODE_DAC_ESP32 to enable direct DAC speaker output!
#define ACTIVE_AUDIO_MODE       AUDIO_MODE_DAC_ESP32

// Built-in DAC Output Pins (Hardware fixed on ESP32 silicon)
// DAC Channel 1: GPIO 25 (Recommended for single speaker / amplifier input)
// DAC Channel 2: GPIO 26
#define DAC_PIN_AUDIO_L         25
#define DAC_PIN_AUDIO_R         26

// I2S Pins (used if ACTIVE_AUDIO_MODE == AUDIO_MODE_I2S_DAC)
#define I2S_PIN_BCLK            26
#define I2S_PIN_LRC             25
#define I2S_PIN_DOUT            22

// Audio Sample Rate
#define AUDIO_SAMPLE_RATE       22050

// ------------------------------------------------------------------------------
// Bluetooth Configuration (Optional Bluetooth A2DP Audio Streaming)
// ------------------------------------------------------------------------------
// Set to 1 to enable streaming 44.1kHz audio to Bluetooth speakers/headphones
#define BT_AUDIO_ENABLED        0
#define BT_GAMEPAD_ENABLED      0

// Bluetooth target speaker/headphone MAC address is configured in include/bt_mac.h
#include "bt_mac.h"



// ------------------------------------------------------------------------------
// Game Mode & Demo Compatibility Selection
// ------------------------------------------------------------------------------
// GAME_MODE_AUTO: Auto-detects full game (13 levels) vs 1991 shareware demo
// GAME_MODE_FULL: Force full game mode (requires bank01-bank0d)
// GAME_MODE_DEMO: Force demo mode (loops intro and playable wilderness levels)
#define GAME_MODE_AUTO          0
#define GAME_MODE_FULL          1
#define GAME_MODE_DEMO          2

#define ACTIVE_GAME_MODE        GAME_MODE_AUTO

// ------------------------------------------------------------------------------
// Storage Configuration
// ------------------------------------------------------------------------------
// STORAGE_SPIFFS: Read game bank files from SPIFFS flash partition
// STORAGE_EMBEDDED: Read from compiled-in C byte array
#define STORAGE_MODE_SPIFFS     0
#define STORAGE_MODE_EMBEDDED   1

#define ACTIVE_STORAGE_MODE     STORAGE_MODE_SPIFFS
