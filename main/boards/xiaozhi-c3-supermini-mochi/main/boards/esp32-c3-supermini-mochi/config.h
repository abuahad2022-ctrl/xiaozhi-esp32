#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>

// ============================================================================
// ESP32-C3 Super Mini + 1.3" SH1106 OLED + Mochi Eyes + TTP223 Touch Sensor
// ============================================================================
// ESP32-C3 has 1 I2S peripheral (I2S_NUM_0), so INMP441 (Mic) and MAX98357A
// (Speaker Amp) share BCLK and WS/LRC in Duplex mode.
// NOTE: Tie INMP441 L/R pin to GND (Left channel).

#define AUDIO_INPUT_SAMPLE_RATE  16000
#define AUDIO_OUTPUT_SAMPLE_RATE 16000

// Shared I2S Pins (Duplex Mode on I2S_NUM_0)
#define AUDIO_I2S_GPIO_BCLK      GPIO_NUM_0   // Connect to INMP441 SCK + MAX98357A BCLK
#define AUDIO_I2S_GPIO_WS        GPIO_NUM_1   // Connect to INMP441 WS  + MAX98357A LRC
#define AUDIO_I2S_GPIO_DIN       GPIO_NUM_3   // Connect to INMP441 SD  (Mic Data In)
#define AUDIO_I2S_GPIO_DOUT      GPIO_NUM_6   // Connect to MAX98357A DIN (Speaker Data Out)

// Buttons, Touch Sensor & Onboard LED
#define BOOT_BUTTON_GPIO         GPIO_NUM_9   // Onboard BOOT button (Wi-Fi setup at boot / Talk toggle)
#define TOUCH_SENSOR_GPIO        GPIO_NUM_7   // TTP223 Touch Sensor I/O (SIG) pin
#define TOUCH_SENSOR_ACTIVE_HIGH true         // TTP223 outputs HIGH when touched (set false for active-LOW)
#define BUILTIN_LED_GPIO         GPIO_NUM_8   // ESP32-C3 Super Mini onboard blue LED

// 1.3-inch OLED Display (I2C, 128x64)
// Most 1.3" 4-pin I2C OLED modules use the SH1106 controller.
// If your specific 1.3" OLED uses SSD1306 instead, comment out the SH1106 line below.
#define SH1106
#define DISPLAY_SDA_PIN          GPIO_NUM_4
#define DISPLAY_SCL_PIN          GPIO_NUM_5
#define DISPLAY_WIDTH            128
#define DISPLAY_HEIGHT           64
#define DISPLAY_MIRROR_X         true
#define DISPLAY_MIRROR_Y         true

#endif // _BOARD_CONFIG_H_
