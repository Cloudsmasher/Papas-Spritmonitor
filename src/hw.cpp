#include "hw.h"

#include <Wire.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>
#include <sys/time.h>

#include "TFT_eSPI.h"

namespace hw {

static EPaper epaper;
static bool i2cStarted = false;

static void i2c() {
  if (!i2cStarted) {
    Wire.begin(PIN_SDA, PIN_SCL, 100000);
    i2cStarted = true;
  }
}

void begin() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  // nach dem Deep Sleep sind die Tasten noch als RTC-GPIO konfiguriert
  rtc_gpio_deinit((gpio_num_t)PIN_KEY0);
  rtc_gpio_deinit((gpio_num_t)PIN_KEY1);
  rtc_gpio_deinit((gpio_num_t)PIN_KEY2);
  pinMode(PIN_KEY0, INPUT_PULLUP);
  pinMode(PIN_KEY1, INPUT_PULLUP);
  pinMode(PIN_KEY2, INPUT_PULLUP);
}

void led(bool on) { digitalWrite(PIN_LED, on ? LOW : HIGH); }
bool key0Pressed() { return digitalRead(PIN_KEY0) == LOW; }
bool key1Pressed() { return digitalRead(PIN_KEY1) == LOW; }

// ------------------------------------------------------------ Akku

float batteryVolts() {
  pinMode(PIN_BAT_EN, OUTPUT);
  digitalWrite(PIN_BAT_EN, HIGH);
  delay(10);
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_BAT_ADC);
  digitalWrite(PIN_BAT_EN, LOW);
  return (sum / 8.0f) * 2.0f / 1000.0f;  // Spannungsteiler 1:2
}

int batteryPercent(float v) {
  // grobe Entladekurve einer 1-Zellen-LiPo
  static const float V[] = {3.30f, 3.50f, 3.62f, 3.70f, 3.76f, 3.82f, 3.90f, 3.98f, 4.06f, 4.15f};
  static const int P[] = {0, 5, 12, 25, 40, 55, 68, 80, 90, 100};
  if (v < 2.5f) return -1;  // kein Akku / Messfehler
  if (v <= V[0]) return 0;
  for (int i = 1; i < 10; i++)
    if (v <= V[i]) return P[i - 1] + (int)((v - V[i - 1]) / (V[i] - V[i - 1]) * (P[i] - P[i - 1]));
  return 100;
}

// ------------------------------------------------------------ SHT4x (0x44)

static uint8_t crc8(const uint8_t *d, int n) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < n; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}

bool readSht4x(float &t, float &h) {
  i2c();
  Wire.beginTransmission(0x44);
  Wire.write(0xFD);  // hohe Genauigkeit
  if (Wire.endTransmission() != 0) return false;
  delay(12);
  if (Wire.requestFrom(0x44, 6) != 6) return false;
  uint8_t d[6];
  for (int i = 0; i < 6; i++) d[i] = Wire.read();
  if (crc8(d, 2) != d[2] || crc8(d + 3, 2) != d[5]) return false;
  uint16_t rt = (d[0] << 8) | d[1], rh = (d[3] << 8) | d[4];
  t = -45 + 175.0f * rt / 65535.0f;
  h = -6 + 125.0f * rh / 65535.0f;
  if (h < 0) h = 0;
  if (h > 100) h = 100;
  return true;
}

// ------------------------------------------------------------ RTC PCF8563 (0x51), speichert UTC

static uint8_t bcd2bin(uint8_t v) { return (v & 0x0F) + 10 * (v >> 4); }
static uint8_t bin2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

bool rtcRead(time_t &utc) {
  i2c();
  Wire.beginTransmission(0x51);
  Wire.write(0x02);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(0x51, 7) != 7) return false;
  uint8_t r[7];
  for (int i = 0; i < 7; i++) r[i] = Wire.read();
  if (r[0] & 0x80) return false;  // VL-Bit: Uhrzeit ungültig (Stromausfall)
  struct tm tm = {};
  tm.tm_sec = bcd2bin(r[0] & 0x7F);
  tm.tm_min = bcd2bin(r[1] & 0x7F);
  tm.tm_hour = bcd2bin(r[2] & 0x3F);
  tm.tm_mday = bcd2bin(r[3] & 0x3F);
  tm.tm_mon = bcd2bin(r[5] & 0x1F) - 1;
  tm.tm_year = bcd2bin(r[6]) + 100;
  // UTC → Epoche ohne Zeitzone
  int y = tm.tm_year + 1900, m = tm.tm_mon + 1;
  y -= m <= 2;
  int era = y / 400;
  unsigned yoe = y - era * 400;
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + tm.tm_mday - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = (int64_t)era * 146097 + doe - 719468;
  utc = (time_t)(days * 86400 + tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec);
  return utc > 1700000000;
}

bool rtcWrite(time_t utc) {
  i2c();
  struct tm tm;
  gmtime_r(&utc, &tm);
  Wire.beginTransmission(0x51);
  Wire.write(0x02);
  Wire.write(bin2bcd(tm.tm_sec));  // löscht auch das VL-Bit
  Wire.write(bin2bcd(tm.tm_min));
  Wire.write(bin2bcd(tm.tm_hour));
  Wire.write(bin2bcd(tm.tm_mday));
  Wire.write(tm.tm_wday);
  Wire.write(bin2bcd(tm.tm_mon + 1));
  Wire.write(bin2bcd(tm.tm_year % 100));
  return Wire.endTransmission() == 0;
}

// ------------------------------------------------------------ Display

class EpdCanvas : public Canvas {
 public:
  void setPixel(int x, int y, Color c) override {
    if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) epaper.drawPixel(x, y, map(c));
  }
  void fillRect(int x, int y, int w, int h, Color c) override { epaper.fillRect(x, y, w, h, map(c)); }

 private:
  static uint32_t map(Color c) {
    switch (c) {
      case BLACK: return TFT_BLACK;
      case RED: return TFT_RED;
      case YELLOW: return TFT_YELLOW;
      case GREEN: return TFT_GREEN;
      case BLUE: return TFT_BLUE;
      default: return TFT_WHITE;
    }
  }
};

static EpdCanvas epdCanvas;
static bool epdStarted = false;

Canvas &canvas() { return epdCanvas; }

void displayShow() {
  if (!epdStarted) {
    epaper.begin();
    epdStarted = true;
  }
  uint32_t t = millis();
  wdtFeed();
  epaper.update();  // schaltet das Panel danach wieder ab
  wdtFeed();
  LOG.printf("[epd] Bild übertragen in %lu ms\n", (unsigned long)(millis() - t));
}

// ------------------------------------------------------------ Watchdog

static bool wdtOn = false;

void wdtStart(uint32_t timeoutS) {
  if (wdtOn) return;
  esp_task_wdt_config_t c = {};
  c.timeout_ms = timeoutS * 1000;
  c.idle_core_mask = 1 << 0;  // wie bisher: Leerlauf von Kern 0 mit überwachen
  c.trigger_panic = true;     // Neustart statt nur Meldung
  esp_err_t e = esp_task_wdt_reconfigure(&c);
  if (e != ESP_OK) e = esp_task_wdt_init(&c);
  if (e == ESP_OK && esp_task_wdt_add(nullptr) == ESP_OK) {
    wdtOn = true;
    LOG.printf("[wdt] Watchdog %lu s aktiv\n", (unsigned long)timeoutS);
  } else {
    LOG.printf("[wdt] Watchdog nicht aktiv (%d)\n", (int)e);
  }
}

void wdtFeed() {
  if (wdtOn) esp_task_wdt_reset();
}

// ------------------------------------------------------------ Deep Sleep

void deepSleep(time_t wakeAtUtc, int keys) {
  led(false);
  uint64_t mask = 0;
  if (keys & WAKE_KEY0) mask |= 1ULL << PIN_KEY0;
  if (keys & WAKE_KEY1) mask |= 1ULL << PIN_KEY1;
  if (keys & WAKE_KEY2) mask |= 1ULL << PIN_KEY2;
  if (mask) {
    // Pull-ups auch im Deep Sleep aktiv halten
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    for (int pin : {PIN_KEY0, PIN_KEY1, PIN_KEY2}) {
      if (!(mask & (1ULL << pin))) continue;
      rtc_gpio_init((gpio_num_t)pin);
      rtc_gpio_set_direction((gpio_num_t)pin, RTC_GPIO_MODE_INPUT_ONLY);
      rtc_gpio_pullup_en((gpio_num_t)pin);
      rtc_gpio_pulldown_dis((gpio_num_t)pin);
    }
    esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_LOW);
  }
  if (wakeAtUtc > 0) {
    time_t now = time(nullptr);
    int64_t secs = (int64_t)wakeAtUtc - now;
    if (secs < 60) secs = 60;
    esp_sleep_enable_timer_wakeup((uint64_t)secs * 1000000ULL);
    LOG.printf("[sleep] Deep Sleep für %lld s\n", (long long)secs);
  } else {
    LOG.println("[sleep] Deep Sleep bis Tastendruck");
  }
  LOG.flush();
  esp_deep_sleep_start();
  while (true) {}
}

WakeReason wakeReason() {
  uint32_t causes = esp_sleep_get_wakeup_causes();
  if (causes & (1UL << ESP_SLEEP_WAKEUP_EXT1)) {
    uint64_t st = esp_sleep_get_ext1_wakeup_status();
    if (st & (1ULL << PIN_KEY1)) return WAKE_KEY1_PRESS;
    if (st & (1ULL << PIN_KEY2)) return WAKE_KEY2_PRESS;
    // KEY0: lang gedrückt (3 s) = Wartungsmodus
    uint32_t t0 = millis();
    while (key0Pressed() && millis() - t0 < 3000) delay(20);
    if (millis() - t0 >= 3000) return WAKE_KEY0_LONG;
    return WAKE_KEY0_SHORT;
  }
  if (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) return WAKE_TIMER;
  if (causes == 0 || (causes & (1UL << ESP_SLEEP_WAKEUP_UNDEFINED))) return WAKE_POWERON;
  return WAKE_OTHER;
}

}  // namespace hw
