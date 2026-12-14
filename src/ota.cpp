#include "ota.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#include <esp_ota_ops.h>

#include "hw.h"
#include "net.h"
#include "version.h"

// Arduino-Core: true = die App bestätigt sich selbst (esp_ota_mark_app_valid_cancel_rollback),
// sonst kehrt der Bootloader beim nächsten Start zur alten Version zurück.
bool verifyRollbackLater() { return true; }

namespace ota {

volatile int progress = 0;
char status[96] = "";
void (*idleHook)() = nullptr;

static void setStatus(const String &s) { snprintf(status, sizeof status, "%s", s.c_str()); }

int compareVersions(const String &a, const String &b) {
  int pa[3] = {0, 0, 0}, pb[3] = {0, 0, 0};
  sscanf(a.c_str()[0] == 'v' ? a.c_str() + 1 : a.c_str(), "%d.%d.%d", &pa[0], &pa[1], &pa[2]);
  sscanf(b.c_str()[0] == 'v' ? b.c_str() + 1 : b.c_str(), "%d.%d.%d", &pb[0], &pb[1], &pb[2]);
  for (int i = 0; i < 3; i++)
    if (pa[i] != pb[i]) return pa[i] < pb[i] ? -1 : 1;
  return 0;
}

void checkManifest(const String &repo, Manifest &m) {
  if (!repo.length()) {
    m.error = "Kein GitHub-Repo für Updates eingestellt.";
    return;
  }
  String url = "https://github.com/" + repo + "/releases/latest/download/manifest.json";
  String body;
  int code = net::httpsGet(url, body, 8 * 1024);
  LOG.printf("[ota] manifest HTTP %d\n", code);
  if (code != 200) {
    m.error = code <= 0 ? "Keine Verbindung zu GitHub" : (code == 404 ? "Noch kein Update veröffentlicht" : "GitHub-Fehler (HTTP " + String(code) + ")");
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body)) {
    m.error = "manifest.json nicht lesbar";
    return;
  }
  m.version = doc["version"] | "";
  m.url = doc["url"] | "";
  m.sha256 = doc["sha256"] | "";
  m.notes = doc["notes"] | "";
  m.ok = m.version.length() && m.url.startsWith("https://") && m.sha256.length() == 64;
  if (!m.ok) m.error = "manifest.json unvollständig";
}

bool powerOk(String &why) {
  float v = hw::batteryVolts();
  int pct = hw::batteryPercent(v);
  // Ladespannung deutet auf angeschlossenes USB hin (eigene Erkennung gibt es nicht)
  if (pct > 30 || v >= 4.12f || pct < 0) return true;
  why = "Akku zu leer (" + String(pct) + " %). Bitte USB-Kabel anschließen und erneut versuchen.";
  return false;
}

bool installFromUrl(const String &url, const String &sha256) {
  progress = 0;
  setStatus("Verbinde …");
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  http.setUserAgent(API_USER_AGENT);
  if (!http.begin(client, url)) {
    setStatus("Download-Adresse ungültig");
    return false;
  }
  int code = http.GET();
  if (code != 200) {
    setStatus("Download fehlgeschlagen (HTTP " + String(code) + ")");
    http.end();
    return false;
  }
  int total = http.getSize();
  if (total <= 0) {
    setStatus("Unbekannte Dateigröße");
    http.end();
    return false;
  }
  if (!Update.begin(total)) {
    setStatus("Firmware zu groß oder Speicherfehler");
    http.end();
    return false;
  }
  if (!Update.setSHA256(sha256.c_str())) {
    setStatus("Prüfsumme ungültig");
    Update.abort();
    http.end();
    return false;
  }
  NetworkClient *s = http.getStreamPtr();
  static uint8_t buf[8192];
  int done = 0;
  uint32_t t0 = millis(), lastLog = 0, lastData = millis();
  const uint32_t MAX_MS = 10UL * 60 * 1000;  // Gesamtlimit, damit ein Tröpfeln nicht ewig läuft
  setStatus("Lade herunter …");
  LOG.printf("[ota] Download %d Bytes\n", total);
  while (done < total) {
    if (idleHook) idleHook();
    if (millis() - t0 > MAX_MS) {
      setStatus("Download zu langsam (über 10 Minuten) – bitte näher an den Router stellen und erneut versuchen");
      LOG.printf("[ota] abgebrochen nach %lu s bei %d Bytes\n", (unsigned long)((millis() - t0) / 1000), done);
      Update.abort();
      http.end();
      return false;
    }
    // Nicht readBytes() verwenden: Bei TLS liefert read() -1, sobald gerade nichts
    // im Puffer liegt, und readBytes() bricht dann sofort ab (Fehler in v1.0.2/v1.0.3).
    int avail = s->available();
    if (avail <= 0) {
      if (!s->connected() || avail < 0) {
        setStatus("Verbindung unterbrochen – bitte erneut versuchen");
        LOG.printf("[ota] Verbindung getrennt bei %d Bytes\n", done);
        break;
      }
      if (millis() - lastData > 20000) {
        setStatus("Keine Daten mehr vom Server – bitte erneut versuchen");
        LOG.printf("[ota] 20 s keine Daten bei %d Bytes\n", done);
        break;
      }
      delay(5);
      continue;
    }
    size_t want = total - done < (int)sizeof buf ? total - done : sizeof buf;
    if ((size_t)avail < want) want = avail;
    int n = s->read(buf, want);
    if (n <= 0) {
      delay(5);
      continue;
    }
    lastData = millis();
    if (done == 0 && buf[0] != 0xE9) {
      setStatus("Keine gültige Firmware-Datei");
      Update.abort();
      http.end();
      return false;
    }
    if (Update.write(buf, n) != (size_t)n) {
      setStatus("Schreibfehler");
      Update.abort();
      http.end();
      return false;
    }
    done += n;
    progress = (int)((int64_t)done * 100 / total);
    if (millis() - lastLog > 2000) {
      lastLog = millis();
      uint32_t ms = millis() - t0;
      LOG.printf("[ota] %d %% (%d KB, %lu KB/s)\n", progress, done / 1024,
                 (unsigned long)(ms ? (uint64_t)done / ms : 0));
      char st[64];
      snprintf(st, sizeof st, "Lade herunter … %d %%", (int)progress);
      setStatus(st);
    }
  }
  LOG.printf("[ota] fertig nach %lu s\n", (unsigned long)((millis() - t0) / 1000));
  http.end();
  if (done < total) {
    Update.abort();
    return false;
  }
  if (!Update.end()) {
    setStatus(Update.getError() == UPDATE_ERROR_SHA256 ? String("Prüfsumme stimmt nicht – nicht installiert")
                                                         : String("Fehler: ") + Update.errorString());
    return false;
  }
  progress = 100;
  setStatus("Installiert, Neustart …");
  return true;
}

bool isPendingVerify() {
  const esp_partition_t *p = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  return esp_ota_get_state_partition(p, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
}

void markValidIfPending() {
  if (isPendingVerify()) {
    esp_ota_mark_app_valid_cancel_rollback();
    LOG.println("[ota] neue Firmware als gültig markiert");
  }
}

}  // namespace ota
