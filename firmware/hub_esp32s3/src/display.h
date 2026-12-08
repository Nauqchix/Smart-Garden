#pragma once

#include <stdint.h>

// LCD 16x2 I2C (PCF8574) + Onboard RGB NeoPixel status indicator.
enum class Light : uint8_t { GREEN, GREEN_BLINK, YELLOW, YELLOW_BLINK, RED, RED_BLINK, BLUE, OFF };

void displayBegin();              // Call after Wire.begin()
void lcdShow(const char *line0, const char *line1);
bool lcdPresent();
void statusLedSet(Light l);
void displayTick(uint32_t nowMs); // Drives NeoPixel blinking
