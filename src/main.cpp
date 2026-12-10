// Hello World für den reTerminal E1002 (Seeed_GFX)
#include <Arduino.h>
#include "TFT_eSPI.h"

// Debug-UART des reTerminal (USB-UART-Port), nicht USB-CDC
#define DBG Serial1
static const int PIN_DBG_RX = 44;
static const int PIN_DBG_TX = 43;
static const int PIN_LED = 6;  // LOW = an

EPaper epaper;

void setup() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  DBG.begin(115200, SERIAL_8N1, PIN_DBG_RX, PIN_DBG_TX);
  delay(200);
  DBG.println("\n[hello] Start");
  DBG.printf("[hello] PSRAM: %u Bytes\n", (unsigned)ESP.getPsramSize());

  epaper.begin();
  epaper.fillScreen(TFT_WHITE);

  epaper.setTextColor(TFT_BLACK);
  epaper.setTextSize(4);
  epaper.drawString("Hello World!", 40, 40);

  epaper.setTextSize(2);
  epaper.setTextColor(TFT_BLUE);
  epaper.drawString("reTerminal E1002 - Spritpreis-Display", 40, 120);

  // Farbtest: alle 6 Farben
  const uint16_t farben[] = {TFT_BLACK, TFT_RED, TFT_YELLOW, TFT_GREEN, TFT_BLUE, TFT_WHITE};
  for (int i = 0; i < 6; i++) {
    epaper.fillRect(40 + i * 120, 200, 100, 100, farben[i]);
    epaper.drawRect(40 + i * 120, 200, 100, 100, TFT_BLACK);
  }

  epaper.setTextColor(TFT_RED);
  epaper.setTextSize(3);
  epaper.drawString("E5 1,789  E10 1,729  Diesel 1,659", 40, 360);

  DBG.println("[hello] update() startet ...");
  unsigned long t = millis();
  epaper.update();
  DBG.printf("[hello] update() fertig nach %lu ms\n", millis() - t);

  digitalWrite(PIN_LED, HIGH);
}

void loop() {
  delay(1000);
}
