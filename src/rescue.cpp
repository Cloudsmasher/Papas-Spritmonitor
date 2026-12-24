#include "rescue.h"

#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_system.h>

#include "hw.h"
#include "ui/rescue_logic.h"
#include "version.h"

namespace rescue {

// NVS-Namespace "rsq": n = Abstürze in Folge, su = Ende des abgesicherten Betriebs (UTC)
static bool requested = false;  // in diesem Start angefordert (Abstürze oder Tasten)
static bool persist = false;    // nach Abstürzen: 24 h lang (Tasten: nur dieser Start)
static int64_t until = 0;
static bool active = false;
static int count = 0;

static const char *reasonName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "Einschalten";
    case ESP_RST_DEEPSLEEP: return "Deep Sleep";
    case ESP_RST_SW: return "Neustart";
    case ESP_RST_PANIC: return "Absturz";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "Watchdog";
    case ESP_RST_BROWNOUT: return "Unterspannung";
    default: return "anderer";
  }
}

static bool bothKeys() { return digitalRead(hw::PIN_KEY1) == LOW && digitalRead(hw::PIN_KEY2) == LOW; }

// Linke + mittlere Taste halten: LED an ab 3 s, schnelles Blinken bei 10 s
static KeyAction readKeys() {
  if (!bothKeys()) return KEY_NONE;
  LOG.println("[rescue] linke + mittlere Taste gedrückt");
  uint32_t t0 = millis();
  while (bothKeys() && millis() - t0 < HOLD_ROLLBACK_MS) {
    hw::led(millis() - t0 >= HOLD_MAINT_MS);
    delay(20);
  }
  KeyAction k = keyHold(millis() - t0);
  if (k == KEY_ROLLBACK) {
    for (int i = 0; i < 12; i++) {
      hw::led(i & 1);
      delay(120);
    }
  }
  hw::led(false);
  return k;
}

bool rollback() {
  const esp_partition_t *run = esp_ota_get_running_partition();
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  if (!run || !other || other == run) {
    LOG.println("[rescue] kein zweiter Firmware-Bereich");
    return false;
  }
  esp_app_desc_t d;
  if (esp_ota_get_partition_description(other, &d) != ESP_OK) {
    LOG.println("[rescue] im anderen Bereich liegt keine Firmware");
    return false;
  }
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(other, &st) == ESP_OK && (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED)) {
    LOG.println("[rescue] Firmware im anderen Bereich ist als ungültig markiert");
    return false;
  }
  // prüft das Abbild, bevor es als Startbereich eingetragen wird
  if (esp_ota_set_boot_partition(other) != ESP_OK) {
    LOG.println("[rescue] Wechsel abgelehnt (Abbild ungültig)");
    return false;
  }
  Preferences p;
  p.begin("rsq", false);
  p.putUChar("n", 0);
  p.putLong64("su", 0);
  p.end();
  // Diese Version nicht automatisch wieder installieren (siehe Update-Suche in app.cpp, NVS "au")
  p.begin("au", false);
  p.putString("bad", FW_VERSION);
  p.remove("tgt");
  p.end();
  LOG.printf("[rescue] Wechsel zur vorherigen Firmware (%s) – Neustart\n", d.version);
  LOG.flush();
  delay(100);
  esp_restart();
  return true;  // nicht erreicht
}

bool early() {
  esp_reset_reason_t r = esp_reset_reason();
  bool crashed = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
  Preferences p;
  p.begin("rsq", false);
  count = p.getUChar("n", 0);
  int before = count;
  BootAction a = onBoot(crashed, count);
  if (count != before) p.putUChar("n", (uint8_t)count);
  until = p.getLong64("su", 0);
  // Neue Firmware: ein abgesicherter Betrieb der alten Version endet (Abstürze zählen weiter)
  if (p.getString("v", "") != FW_VERSION) {
    until = 0;
    p.putLong64("su", 0);
    p.putString("v", FW_VERSION);
  }
  p.end();
  LOG.printf("[rescue] Neustartgrund: %s, Abstürze in Folge: %d\n", reasonName(r), count);

  KeyAction k = readKeys();
  if (k == KEY_ROLLBACK || a == BOOT_ROLLBACK) {
    LOG.println(k == KEY_ROLLBACK ? "[rescue] per Tasten: vorherige Firmware" : "[rescue] zu viele Abstürze: vorherige Firmware");
    rollback();  // kehrt nur zurück, wenn es nicht geklappt hat
  }
  if (a != BOOT_NORMAL || k != KEY_NONE) requested = true;
  persist = a != BOOT_NORMAL;
  if (requested) LOG.println("[rescue] abgesicherter Betrieb (nur Spritseite)");
  active = requested || until != 0;  // bis die Uhrzeit bekannt ist: vorsichtig
  return k == KEY_MAINT;
}

void update(time_t now, bool timeOk) {
  if (!timeOk) return;
  if (persist && until < (int64_t)now + SAFE_SECONDS - 60) {
    until = (int64_t)now + SAFE_SECONDS;
    Preferences p;
    p.begin("rsq", false);
    p.putLong64("su", until);
    p.end();
  } else if (until && !safeActive(false, until, now)) {
    until = 0;
    Preferences p;
    p.begin("rsq", false);
    p.putLong64("su", 0);
    p.end();
    LOG.println("[rescue] abgesicherter Betrieb beendet");
  }
  active = safeActive(requested, until, now);
}

bool safe() { return active; }
time_t safeUntil() { return (time_t)until; }

void cycleOk() {
  if (!count) return;
  count = 0;
  Preferences p;
  p.begin("rsq", false);
  p.putUChar("n", 0);
  p.end();
  LOG.println("[rescue] Durchlauf erfolgreich, Absturzzähler zurückgesetzt");
}

}  // namespace rescue
