#include "display.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

#include "config.h"

namespace {

LiquidCrystal_I2C *lcd = nullptr;
bool haveLcd = false;
char prevLine0[17] = "";
char prevLine1[17] = "";

Adafruit_NeoPixel pixel(1, PIN_STATUS_LED, NEO_GRB + NEO_KHZ800);
Light currentLight = Light::OFF;
bool lastBlinkOn = false;
uint32_t lastColor = 0xFFFFFFFF;

void printLine(uint8_t row, const char *s) {
    if (!haveLcd || !lcd) return;
    lcd->setCursor(0, row);
    uint8_t col = 0;
    while (col < 16 && s && *s) {
        lcd->write(*s++);
        ++col;
    }
    while (col < 16) {
        lcd->write(' ');
        ++col;
    }
}

uint32_t colorFor(Light l) {
    switch (l) {
        case Light::GREEN:
        case Light::GREEN_BLINK:
            return Adafruit_NeoPixel::Color(0, 64, 0);
        case Light::YELLOW:
        case Light::YELLOW_BLINK:
            return Adafruit_NeoPixel::Color(64, 48, 0);
        case Light::RED:
        case Light::RED_BLINK:
            return Adafruit_NeoPixel::Color(64, 0, 0);
        case Light::BLUE:
            return Adafruit_NeoPixel::Color(0, 0, 64);
        case Light::OFF:
        default:
            return 0;
    }
}

bool isBlink(Light l) {
    return l == Light::GREEN_BLINK || l == Light::YELLOW_BLINK || l == Light::RED_BLINK;
}

}  // namespace

void displayBegin() {
    pixel.begin();
    pixel.show();

    uint8_t foundAddr = 0;
    for (uint8_t addr : LCD_ADDR_CANDIDATES) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            foundAddr = addr;
            break;
        }
    }

    if (foundAddr == 0) {
        Serial.println("[LCD] Not detected at 0x27/0x3F/0x21");
        return;
    }

    haveLcd = true;
    lcd = new LiquidCrystal_I2C(foundAddr, 16, 2);
    lcd->init();
    lcd->backlight();
    Serial.printf("[LCD] Detected at 0x%02X\n", foundAddr);
}

void lcdShow(const char *line0, const char *line1) {
    if (!haveLcd) return;
    if (strncmp(prevLine0, line0, 16) != 0) {
        strncpy(prevLine0, line0, 16);
        prevLine0[16] = '\0';
        printLine(0, prevLine0);
    }
    if (strncmp(prevLine1, line1, 16) != 0) {
        strncpy(prevLine1, line1, 16);
        prevLine1[16] = '\0';
        printLine(1, prevLine1);
    }
}

bool lcdPresent() { return haveLcd; }

void statusLedSet(Light l) { currentLight = l; }

void displayTick(uint32_t nowMs) {
    const bool blinkOn = (nowMs / 400) % 2 == 0;
    const bool lit = !isBlink(currentLight) || blinkOn;
    const uint32_t c = lit ? colorFor(currentLight) : 0;
    if (c != lastColor || blinkOn != lastBlinkOn) {
        lastColor = c;
        lastBlinkOn = blinkOn;
        pixel.setPixelColor(0, c);
        pixel.show();
    }
}
