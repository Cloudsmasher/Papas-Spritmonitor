#include "net.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <sys/time.h>

#include "hw.h"
#include "version.h"

namespace net {

// Schnellverbindung: Kanal und BSSID der letzten Verbindung
RTC_DATA_ATTR static uint8_t rtcBssid[6];
RTC_DATA_ATTR static int32_t rtcChannel = 0;
RTC_DATA_ATTR static uint32_t rtcSsidHash = 0;

static uint32_t hashStr(const String &s) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < s.length(); i++) h = (h ^ (uint8_t)s[i]) * 16777619u;
  return h;
}

static bool waitConnected(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) return true;
    if (st == WL_CONNECT_FAILED) return false;
    delay(50);
  }
  return false;
}

bool connect(const String &ssid, const String &pass, uint32_t timeoutMs, bool keepAp) {
  if (!ssid.length()) return false;
  WiFi.persistent(false);
  WiFi.mode(keepAp ? WIFI_AP_STA : WIFI_STA);
  WiFi.setHostname(MDNS_NAME);
  uint32_t t0 = millis();
  bool ok = false;
  uint32_t h = hashStr(ssid);
  if (rtcChannel > 0 && rtcSsidHash == h) {
    LOG.printf("[wifi] Schnellverbindung (Kanal %ld)\n", (long)rtcChannel);
    WiFi.begin(ssid.c_str(), pass.c_str(), rtcChannel, rtcBssid);
    ok = waitConnected(5000);
    if (!ok) {
      WiFi.disconnect();
      delay(100);
    }
  }
  if (!ok) {
    WiFi.begin(ssid.c_str(), pass.c_str());
    uint32_t left = timeoutMs > (millis() - t0) ? timeoutMs - (millis() - t0) : 3000;
    ok = waitConnected(left);
  }
  if (ok) {
    rtcChannel = WiFi.channel();
    memcpy(rtcBssid, WiFi.BSSID(), 6);
    rtcSsidHash = h;
    LOG.printf("[wifi] verbunden in %lu ms, IP %s, RSSI %d\n", (unsigned long)(millis() - t0),
               WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else {
    rtcChannel = 0;
    LOG.printf("[wifi] Verbindung fehlgeschlagen (Status %d)\n", (int)WiFi.status());
    if (!keepAp) WiFi.disconnect(true);
  }
  return ok;
}

void off() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

void setTimezone() {
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
}

bool timeValid() { return time(nullptr) > 1735689600; }  // nach 01.01.2025

bool syncTime(bool online) {
  setTimezone();
  if (online) {
    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "de.pool.ntp.org", "pool.ntp.org", "time.google.com");
    uint32_t t0 = millis();
    while (millis() - t0 < 6000) {
      if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED && timeValid()) {
        hw::rtcWrite(time(nullptr));
        LOG.println("[time] NTP ok, RTC gestellt");
        return true;
      }
      delay(50);
    }
    LOG.println("[time] NTP fehlgeschlagen");
  }
  if (timeValid()) return true;  // Systemzeit läuft im Deep Sleep weiter
  time_t t;
  if (hw::rtcRead(t)) {
    struct timeval tv = {t, 0};
    settimeofday(&tv, nullptr);
    LOG.println("[time] Uhrzeit aus RTC");
    return true;
  }
  return false;
}

int httpsGet(const String &url, String &body, size_t maxLen, bool asBrowser) {
  hw::wdtFeed();
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(12000);
  http.setConnectTimeout(8000);
  if (!http.begin(client, url)) return -100;
  if (asBrowser) {
    http.setUserAgent(BROWSER_USER_AGENT);
    http.addHeader("Accept", "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8");
    http.addHeader("Accept-Language", "de-DE,de;q=0.9,en;q=0.8");
  } else {
    http.setUserAgent(API_USER_AGENT);
  }
  int code = http.GET();
  if (code > 0) {
    body = http.getString();
    if (body.length() > maxLen) body = body.substring(0, maxLen);
  }
  http.end();
  return code;
}

int httpsGetBuf(const String &url, char *buf, size_t cap, size_t &len) {
  hw::wdtFeed();
  len = 0;
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(15000);
  http.setConnectTimeout(8000);
  if (!http.begin(client, url)) return -100;
  http.setUserAgent(API_USER_AGENT);
  int code = http.GET();
  if (code != 200) {
    http.end();
    return code;
  }
  int total = http.getSize();
  if (total < 0) {
    // ohne Längenangabe (chunked): über getString, das die Blöcke zusammensetzt
    String body = http.getString();
    http.end();
    if (body.length() >= cap) return -101;
    memcpy(buf, body.c_str(), body.length());
    len = body.length();
    buf[len] = 0;
    return code;
  }
  if ((size_t)total >= cap) {
    http.end();
    return -101;
  }
  // Eigene Leseschleife: readBytes() bricht bei TLS ab, sobald gerade nichts im Puffer liegt
  NetworkClient *s = http.getStreamPtr();
  uint32_t t0 = millis(), lastData = millis();
  while ((int)len < total) {
    hw::wdtFeed();
    if (millis() - t0 > 90000) break;  // Gesamtlimit, auch wenn read() hängen bleibt
    int avail = s->available();
    if (avail <= 0) {
      if (!s->connected() || avail < 0 || millis() - lastData > 20000) break;
      delay(5);
      continue;
    }
    size_t want = total - len;
    if ((size_t)avail < want) want = avail;
    int n = s->read((uint8_t *)buf + len, want);
    if (n <= 0) {
      if (millis() - lastData > 20000) break;
      delay(5);
      continue;
    }
    len += n;
    lastData = millis();
  }
  http.end();
  buf[len] = 0;
  return (int)len == total ? code : -102;
}

int httpsPostJson(const String &url, const String &json, String &body, size_t maxLen) {
  hw::wdtFeed();
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(15000);
  http.setConnectTimeout(8000);
  if (!http.begin(client, url)) return -100;
  http.setUserAgent(API_USER_AGENT);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Accept", "application/json");
  int code = http.POST(json);
  if (code > 0) {
    body = http.getString();
    if (body.length() > maxLen) body = body.substring(0, maxLen);
  }
  http.end();
  return code;
}

String urlEncode(const String &s) {
  String o;
  const char *hex = "0123456789ABCDEF";
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else {
      o += '%';
      o += hex[c >> 4];
      o += hex[c & 15];
    }
  }
  return o;
}

}  // namespace net
