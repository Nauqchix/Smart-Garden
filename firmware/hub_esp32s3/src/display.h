#pragma once

#include <stdint.h>

// LCD 16x2 (PCF8574), 2-digit 7-segment (2x 74HC595), traffic light module, alert LED.
enum class Light : uint8_t { GREEN, GREEN_BLINK, YELLOW, YELLOW_BLINK, RED, RED_BLINK, OFF };

void displayBegin();                       // after Wire.begin()
void lcdShow(const char *line0, const char *line1);
bool lcdPresent();
void segShowNumber(int value);             // 0..99, negative = "--"
void trafficSet(Light l);
void alertLedSet(bool blinking);
void displayTick(uint32_t nowMs);          // drives blinking
