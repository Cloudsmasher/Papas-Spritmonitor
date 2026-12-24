// Papas Spritmonitor – Firmware für den Seeed reTerminal E1002
//
// Ablauf: Aufwachen → je nach Anlass Einrichtung, Wartung oder normaler Zyklus
// (WLAN → Zeit → Tankerkönig/Open-Meteo → Bild → Deep Sleep).
#include <Arduino.h>

#include "app.h"
#include "config.h"
#include "hw.h"
#include "net.h"
#include "portal.h"
#include "rescue.h"
#include "store.h"
#include "ui/calendar.h"
#include "ui/schedule.h"
#include "version.h"

// Stack der Arduino-Hauptschleife: 16 statt 8 KB. Der ganze Ablauf läuft in setup() (danach Deep Sleep);
// die Radarseite und TLS brauchen zusammen mehr als 8 KB (Absturz „beim Zeichnen“ in v1.2.1/v1.2.2).
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

static const char *reasonName(hw::WakeReason r) {
  switch (r) {
    case hw::WAKE_POWERON: return "Einschalten/Reset";
    case hw::WAKE_TIMER: return "Timer";
    case hw::WAKE_KEY0_SHORT: return "grüne Taste";
    case hw::WAKE_KEY0_LONG: return "grüne Taste lang";
    case hw::WAKE_KEY1_PRESS: return "mittlere Taste";
    case hw::WAKE_KEY2_PRESS: return "linke Taste";
    default: return "anderer Grund";
  }
}

void setup() {
  LOG.begin(115200, SERIAL_8N1, 44, 43);
  hw::begin();
  // Rettungsmodus zuerst, vor Display und WLAN (siehe rescue.h; nicht verschieben)
  bool rescueMaint = rescue::early();
  hw::WakeReason why = hw::wakeReason();
  LOG.printf("\n[boot] Papas Spritmonitor v%s, Weckgrund: %s\n", FW_VERSION, reasonName(why));

  configLoad();
  storeLoad();
  net::setTimezone();

  if (cfg.giftMode) {
    // Unter dem Baum: nur die grüne Taste (oder Einschalten) startet die Einrichtung
    if (why == hw::WAKE_POWERON || why == hw::WAKE_KEY0_SHORT || why == hw::WAKE_KEY0_LONG)
      portal::run(portal::MODE_GIFT, nullptr);
    hw::deepSleep(0, hw::WAKE_KEY0);
  }

  // Rettung per Tasten: direkt die Wartungsseite (Update), ohne Radar, TV usw.
  if (rescueMaint && cfg.isConfigured()) portal::run(portal::MODE_MAINT, nullptr);

  if (!cfg.isConfigured()) {
    portal::run(portal::MODE_SETUP, cfg.wifiSsid.length() ? "Die Einrichtung ist noch nicht abgeschlossen."
                                                           : "Das Display ist noch nicht eingerichtet.");
  }

  switch (why) {
    case hw::WAKE_KEY0_LONG:
      portal::run(portal::MODE_MAINT, nullptr);
    case hw::WAKE_KEY1_PRESS:
    case hw::WAKE_KEY2_PRESS:
      // mittlere Taste = nächste Seite, linke Taste = vorherige (Sorten, „Jetzt im TV“, Regenradar)
      stepPage(why == hw::WAKE_KEY1_PRESS ? 1 : -1);
      configSave();
      LOG.printf("[key] Seite: Sorte %d, Seite %d (TV 1–2, Radar %d)\n", (int)cfg.fuel, (int)cfg.page, (int)PAGE_RADAR);
      app::runCycle();
    case hw::WAKE_TIMER:
      if (net::timeValid()) {
        sched::Params p{cfg.intervalMin, cfg.deviceOffset < 0 ? 7 : cfg.deviceOffset, cfg.nightEnabled,
                        cfg.nightFrom, cfg.nightTo};
        time_t now = time(nullptr);
        struct tm lt;
        localtime_r(&now, &lt);
        int64_t ln = (int64_t)cal::daysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday) * 86400 +
                     lt.tm_hour * 3600 + lt.tm_min * 60;
        if (sched::inNight(ln, p) && !app::preShiftWindow(now) && !app::extraWakeDue(now)) {
          LOG.println("[sleep] Nachtpause");
          time_t w = app::computeNextWake(now), ex = app::nextExtraWake(now);
          if (ex > now && ex < w) w = ex;
          hw::deepSleep(w, hw::WAKE_KEY0 | hw::WAKE_KEY1 | hw::WAKE_KEY2);
        }
      }
      app::runCycle(false, true);
    default:
      app::runCycle();
  }
}

void loop() {}
