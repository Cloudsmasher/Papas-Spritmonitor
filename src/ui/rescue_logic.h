// Rettungsmodus: Entscheidungen ohne Hardware (in tools/preview getestet)
#pragma once
#include <stdint.h>

namespace rescue {

// Abstürze in Folge (Panic oder Watchdog), ab denen etwas passiert
static const int SAFE_AFTER = 2;      // abgesicherter Betrieb: nur Spritseite
static const int ROLLBACK_AFTER = 4;  // zurück zur vorherigen Firmware
static const int64_t SAFE_SECONDS = 24 * 3600;

// Tasten beim Start (linke + mittlere gleichzeitig halten)
static const uint32_t HOLD_MAINT_MS = 3000;      // Wartungsmodus
static const uint32_t HOLD_ROLLBACK_MS = 10000;  // vorherige Firmware

enum BootAction { BOOT_NORMAL, BOOT_SAFE, BOOT_ROLLBACK };
enum KeyAction { KEY_NONE, KEY_MAINT, KEY_ROLLBACK };

// crashed: letzter Neustart durch Absturz/Watchdog. count: Abstürze in Folge (wird erhöht).
inline BootAction onBoot(bool crashed, int &count) {
  if (crashed && count < 100) count++;
  if (count >= ROLLBACK_AFTER) return BOOT_ROLLBACK;
  if (count >= SAFE_AFTER) return BOOT_SAFE;
  return BOOT_NORMAL;
}

inline KeyAction keyHold(uint32_t ms) {
  if (ms >= HOLD_ROLLBACK_MS) return KEY_ROLLBACK;
  if (ms >= HOLD_MAINT_MS) return KEY_MAINT;
  return KEY_NONE;
}

// Abgesicherter Betrieb aktiv? requested: in diesem Start angefordert; until: gespeichertes Ende (0 = keins)
inline bool safeActive(bool requested, int64_t until, int64_t now) {
  if (requested) return true;
  return until > 0 && now < until && until - now <= SAFE_SECONDS;  // Uhr zurückgestellt → Ende
}

}  // namespace rescue
