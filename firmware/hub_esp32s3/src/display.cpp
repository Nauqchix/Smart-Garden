#include "display.h"

#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

#include "config.h"

namespace {
LiquidCrystal_I2C *lcd = nullptr;
char lcdCache[2][17] = {{0}, {0}};

Light light = Light::OFF;
bool alertBlink = false;
bool blinkPhase = false;
uint32_t lastBlinkMs = 0;

// segment bits: DP G F E D C B A  (1 = segment on, common-cathode logic)
const uint8_t DIGITS[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
constexpr uint8_t SEG_DASH = 0x40;
int segValue = -2;  // force first write

void shiftByte(uint8_t b) {
    if (SEG_COMMON_ANODE) b = ~b;
    shiftOut(PIN_SEG_DATA, PIN_SEG_CLK, MSBFIRST, b);
}

void segWrite(uint8_t tens, uint8_t ones) {
    digitalWrite(PIN_SEG_LATCH, LOW);
    // the byte shifted first ends up in the far 74HC595
    if (SEG_SWAP_DIGITS) { shiftByte(tens); shiftByte(ones); }
    else { shiftByte(ones); shiftByte(tens); }
    digitalWrite(PIN_SEG_LATCH, HIGH);
}

void applyLight() {
    bool r = false, y = false, g = false;
    switch (light) {
        case Light::GREEN: g = true; break;
        case Light::GREEN_BLINK: g = blinkPhase; break;
        case Light::YELLOW: y = true; break;
        case Light::YELLOW_BLINK: y = blinkPhase; break;
        case Light::RED: r = true; break;
        case Light::RED_BLINK: r = blinkPhase; break;
        case Light::OFF: break;
    }
    digitalWrite(PIN_TL_RED, r);
    digitalWrite(PIN_TL_YELLOW, y);
    digitalWrite(PIN_TL_GREEN, g);
}
}  // namespace

void displayBegin() {
    pinMode(PIN_SEG_DATA, OUTPUT);
    pinMode(PIN_SEG_CLK, OUTPUT);
    pinMode(PIN_SEG_LATCH, OUTPUT);
    pinMode(PIN_TL_RED, OUTPUT);
    pinMode(PIN_TL_YELLOW, OUTPUT);
    pinMode(PIN_TL_GREEN, OUTPUT);
    pinMode(PIN_ALERT_LED, OUTPUT);
    digitalWrite(PIN_ALERT_LED, LOW);
    segShowNumber(-1);
    applyLight();

    uint8_t addr = 0;
    for (uint8_t a : LCD_ADDR_CANDIDATES) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) { addr = a; break; }
    }
    if (!addr) {
        Serial.println("[LCD] not found at 0x27/0x3F/0x21. I2C scan:");
        for (uint8_t a = 0x08; a <= 0x77; ++a) {
            Wire.beginTransmission(a);
            if (Wire.endTransmission() == 0) Serial.printf("  - device at 0x%02X\n", a);
        }
        return;
    }
    Serial.printf("[LCD] found at 0x%02X\n", addr);
    lcd = new LiquidCrystal_I2C(addr, 16, 2);
    lcd->init();
    lcd->backlight();
}

bool lcdPresent() { return lcd != nullptr; }

void lcdShow(const char *line0, const char *line1) {
    if (!lcd) return;
    const char *lines[2] = {line0, line1};
    for (uint8_t row = 0; row < 2; ++row) {
        char buf[17];
        snprintf(buf, sizeof(buf), "%-16.16s", lines[row] ? lines[row] : "");
        if (strcmp(buf, lcdCache[row]) == 0) continue;  // avoid flicker / I2C traffic
        strcpy(lcdCache[row], buf);
        lcd->setCursor(0, row);
        lcd->print(buf);
    }
}

void segShowNumber(int v) {
    if (v > 99) v = 99;
    if (v == segValue) return;
    segValue = v;
    if (v < 0) segWrite(SEG_DASH, SEG_DASH);
    else segWrite(DIGITS[v / 10], DIGITS[v % 10]);
}

void trafficSet(Light l) {
    if (l == light) return;
    light = l;
    applyLight();
}

void alertLedSet(bool blinking) {
    alertBlink = blinking;
    if (!blinking) digitalWrite(PIN_ALERT_LED, LOW);
}

void displayTick(uint32_t nowMs) {
    if (nowMs - lastBlinkMs < 500) return;
    lastBlinkMs = nowMs;
    blinkPhase = !blinkPhase;
    applyLight();
    if (alertBlink) digitalWrite(PIN_ALERT_LED, blinkPhase);
}
