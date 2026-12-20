// Hardware des reTerminal E1002: Tasten, LED, Akku, SHT4x, RTC PCF8563, Display, Deep Sleep
#pragma once
#include <Arduino.h>

#include "ui/canvas.h"

#define LOG Serial1

namespace hw {
static const int PIN_KEY0 = 3;  // grün, rechts – weckt aus dem Deep Sleep
static const int PIN_KEY1 = 4;  // Mitte
static const int PIN_KEY2 = 5;  // links
static const int PIN_LED = 6;   // LOW = an
static const int PIN_BAT_ADC = 1;
static const int PIN_BAT_EN = 21;
static const int PIN_SDA = 19;
static const int PIN_SCL = 20;

void begin();
void led(bool on);
bool key0Pressed();
bool key1Pressed();

// Akku
float batteryVolts();
int batteryPercent(float v);

// Raumklima
bool readSht4x(float &t, float &h);

// RTC
bool rtcRead(time_t &utc);
bool rtcWrite(time_t utc);

// Display: Zeichenfläche + Bild übertragen (dauert ~20–30 s)
Canvas &canvas();
void displayShow();

// Watchdog für den normalen Ablauf: Hängt das Programm länger als timeoutS ohne wdtFeed(),
// startet der Chip neu (Schutz gegen dauerhaft eingefrorenes Display, eingeführt in v1.2.2).
void wdtStart(uint32_t timeoutS);
void wdtFeed();

// Deep Sleep. wakeAtUtc = 0 → nur Tasten wecken. keysMask: welche Tasten wecken.
enum WakeKeys { WAKE_KEY0 = 1, WAKE_KEY1 = 2, WAKE_KEY2 = 4 };
[[noreturn]] void deepSleep(time_t wakeAtUtc, int keys);

enum WakeReason { WAKE_POWERON, WAKE_TIMER, WAKE_KEY0_SHORT, WAKE_KEY0_LONG, WAKE_KEY1_PRESS, WAKE_KEY2_PRESS, WAKE_OTHER };
WakeReason wakeReason();
}  // namespace hw
