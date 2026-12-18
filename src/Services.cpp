#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_http_server.h>
#include <sys/time.h>
#include "Services.h"
#include "User_Setup.h"

// Older LocalConfig.h files have no hotspot overrides.
#ifndef ALBUM_AP_PASSWORD
#define ALBUM_AP_PASSWORD ""
#endif
#ifndef ALBUM_ACCESS_KEY
#define ALBUM_ACCESS_KEY ""
#endif

extern const char pageStart[] asm("_binary_tools_album_html_start");
extern const char pageEnd[] asm("_binary_tools_album_html_end");

namespace album {
void weatherTask(void *destination);
namespace {
struct Request { Action action; int slot; };
QueueHandle_t requests, readings, settings;
Preferences prefs;
uint16_t webMinutes;
const Photos *storage;
char key[17];
char apPassword[64];
bool localOnly, apReady;
IPAddress lastIp;
const IPAddress hotspotIp(192, 168, 4, 1);

// Only generated values are written to NVS. Explicit local settings take
// precedence even when reflashing a board with existing preferences.
void loadAccess(const char *name, const char *configured, char *out, size_t capacity) {
  if (*configured) {
    strlcpy(out, configured, capacity);
    return;
  }
  if (prefs.isKey(name) && prefs.getString(name, out, capacity) &&
      strlen(out) == 16 && strspn(out, "0123456789abcdef") == 16) return;
  snprintf(out, capacity, "%08x%08x", esp_random(), esp_random());
  if (prefs.putString(name, out) != 16)
    Serial.println("NVS unavailable. Generated access details will change on restart.");
}

esp_err_t reject(httpd_req_t *req, const char *reason, httpd_err_code_t code = HTTPD_400_BAD_REQUEST) {
  httpd_resp_send_err(req, code, reason);
  return ESP_FAIL;  // discard unread request body
}

esp_err_t indexPage(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
  return httpd_resp_send(req, pageStart, pageEnd - pageStart);
}

bool authorized(httpd_req_t *req) {
  char header[sizeof key];
  return httpd_req_get_hdr_value_str(req, "X-Album-Key", header, sizeof header) == ESP_OK &&
         strcmp(header, key) == 0;
}

// Only the HTTP task accesses webMinutes after startup. Pass the latest
// saved interval to the display loop without triggering a refresh.
esp_err_t optionsHandler(httpd_req_t *req) {
  if (!authorized(req)) return reject(req, "Invalid key", HTTPD_403_FORBIDDEN);
  if (req->method == HTTP_POST) {
    char interval[5];
    if (httpd_req_get_hdr_value_str(req, "X-Minutes", interval, sizeof interval) != ESP_OK ||
        !*interval || strspn(interval, "0123456789") != strlen(interval) ||
        atoi(interval) > 1440)
      return reject(req, "Invalid refresh settings");
    const uint16_t minutes = atoi(interval);
    if (webMinutes != minutes) {
      if (!settings || prefs.putUShort("minutes", minutes) != sizeof minutes)
        return reject(req, "Cannot save settings", HTTPD_500_INTERNAL_SERVER_ERROR);
      webMinutes = minutes;
      xQueueOverwrite(settings, &webMinutes);
    }
  }
  char json[24];
  snprintf(json, sizeof json, "{\"minutes\":%u}", webMinutes);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_sendstr(req, json);
}

esp_err_t enqueue(httpd_req_t *req, Action action, int slot = 0) {
  Request change{action, slot};
  if (!xQueueSend(requests, &change, pdMS_TO_TICKS(200)))
    return reject(req, "Device busy", HTTPD_500_INTERNAL_SERVER_ERROR);
  return httpd_resp_sendstr(req, "OK");
}

// List IDs only. Do not expose photo contents or read the loop task's live slots.
esp_err_t listPhotos(httpd_req_t *req) {
  if (!authorized(req)) return reject(req, "Invalid key", HTTPD_403_FORBIDDEN);
  uint8_t ids[MaxPhotos];
  const int count = storage->list(ids);
  String json;
  json.reserve(3 * MaxPhotos + 2);
  json += '[';
  for (int i = 0; i < count; ++i) {
    if (i) json += ',';
    json += int(ids[i]);
  }
  json += ']';
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_sendstr(req, json.c_str());
}

int requestedSlot(httpd_req_t *req) {
  char id[3];
  if (httpd_req_get_hdr_value_str(req, "X-Slot", id, sizeof id) != ESP_OK ||
      !*id || strspn(id, "0123456789") != strlen(id)) return 0;
  const int slot = atoi(id);
  return slot >= 1 && slot <= MaxPhotos ? slot : 0;
}

esp_err_t control(httpd_req_t *req) {
  if (!authorized(req)) return reject(req, "Invalid key", HTTPD_403_FORBIDDEN);
  char cmd[16];
  if (httpd_req_get_hdr_value_str(req, "X-Action", cmd, sizeof cmd) != ESP_OK)
    return reject(req, "Missing command");
  if (!strcmp(cmd,"next")) return enqueue(req, Action::Next);
  if (!strcmp(cmd,"prev")) return enqueue(req, Action::Previous);
  if (!strcmp(cmd,"photo")) return enqueue(req, Action::Photo);
  if (!strcmp(cmd,"show")) {
    const int slot = requestedSlot(req);
    if (!slot) return reject(req, "Invalid slot");
    uint8_t ids[MaxPhotos];
    const int count = storage->list(ids);
    if (!memchr(ids, slot, count)) return reject(req, "Photo unavailable", HTTPD_404_NOT_FOUND);
    return enqueue(req, Action::Photo, slot);
  }
  const bool calendar = !strcmp(cmd,"calendar");
  if (calendar && time(nullptr) >= 1704067200) return enqueue(req, Action::Calendar);
  // The phone already includes its time. On a cold start, use it before
  // drawing the first calendar so a placeholder never needs a second flash.
  if (calendar || !strcmp(cmd,"sync")) {
    char stamp[12];
    if (httpd_req_get_hdr_value_str(req, "X-Time", stamp, sizeof stamp) != ESP_OK)
      return reject(req, "Missing time");
    long long seconds = atoll(stamp);
    if (seconds < 1704067200 || seconds > 2147483647) return reject(req, "Invalid time");
    timeval now{time_t(seconds), 0};
    if (settimeofday(&now, nullptr) != 0)
      return reject(req, "Clock sync failed", HTTPD_500_INTERNAL_SERVER_ERROR);
    return enqueue(req, Action::Calendar);
  }
  return reject(req, "Unknown command");
}

esp_err_t upload(httpd_req_t *req) {
  if (!authorized(req)) return reject(req, "Invalid key", HTTPD_403_FORBIDDEN);
  if (!storage->mounted) return reject(req, "LittleFS not mounted (uploadfs)");
  const int slot = requestedSlot(req);
  if (req->content_len != FrameBytes || !slot)
    return reject(req, "Invalid slot or frame size");
  auto *data = static_cast<uint8_t *>(ps_malloc(FrameBytes));
  if (!data) return reject(req, "PSRAM unavailable", HTTPD_500_INTERNAL_SERVER_ERROR);
  size_t done = 0;
  while (done < FrameBytes) {
    int n = httpd_req_recv(req, reinterpret_cast<char *>(data + done), FrameBytes - done);
    if (n <= 0) break;
    done += n;
  }
  bool saved = done == FrameBytes && storage->save(slot, data);
  free(data);
  if (!saved) return reject(req, "Bad frame or insufficient storage");
  return enqueue(req, Action::Photo, slot);
}

void startServer() {
  httpd_config_t options = HTTPD_DEFAULT_CONFIG();
  options.stack_size = 8192;
  options.lru_purge_enable = true;
  httpd_handle_t server = nullptr;
  if (httpd_start(&server, &options) != ESP_OK) {
    Serial.println("HTTP server start failed");
    return;
  }
  const httpd_uri_t routes[] = {
    {"/", HTTP_GET, indexPage, nullptr},
    {"/settings", HTTP_GET, optionsHandler, nullptr},
    {"/settings", HTTP_POST, optionsHandler, nullptr},
    {"/slots", HTTP_GET, listPhotos, nullptr},
    {"/photo", HTTP_POST, upload, nullptr},
    {"/control", HTTP_POST, control, nullptr}
  };
  for (const auto &route : routes)
    if (httpd_register_uri_handler(server, &route) != ESP_OK) Serial.println("Route failed");
}
}  // namespace

void printAccess() {
  if (localOnly) {
    if (!apReady) {
      Serial.println("E-Album hotspot unavailable");
      return;
    }
    Serial.printf("AP E-Album password=%s\n", apPassword);
  } else if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connecting...");
    return;
  }
  const IPAddress ip = localOnly ? WiFi.softAPIP() : WiFi.localIP();
  Serial.printf("Album http://%s/#%s\n", ip.toString().c_str(), key);
}

void startServices(const Photos &photos, uint16_t &calendarMinutes) {
  static_assert(config::CalendarMinutes <= 1440, "Bad interval");
  static_assert(sizeof(ALBUM_AP_PASSWORD) == 1 ||
                (sizeof(ALBUM_AP_PASSWORD) >= 9 && sizeof(ALBUM_AP_PASSWORD) <= sizeof apPassword),
                "ALBUM_AP_PASSWORD must be empty or 8-63 bytes");
  static_assert(sizeof(ALBUM_ACCESS_KEY) == 1 || sizeof(ALBUM_ACCESS_KEY) == sizeof key,
                "ALBUM_ACCESS_KEY must be empty or 16 hex digits");
  webMinutes = config::CalendarMinutes;
  settings = xQueueCreate(1, sizeof(webMinutes));
  if (prefs.begin("ealbum", false) && prefs.isKey("minutes")) {
    const uint16_t saved = prefs.getUShort("minutes", webMinutes);
    if (saved <= 1440) webMinutes = saved;
  }
  calendarMinutes = webMinutes;
  storage = &photos;
  requests = xQueueCreate(10, sizeof(Request));
  readings = xQueueCreate(1, sizeof(Weather));
  localOnly = !config::WifiName[0];
  WiFi.persistent(false);
  WiFi.mode(localOnly ? WIFI_AP : WIFI_STA);
  loadAccess("webKey", ALBUM_ACCESS_KEY, key, sizeof key);
  if (strspn(key, "0123456789abcdefABCDEF") != 16) {
    Serial.println("Invalid ALBUM_ACCESS_KEY. Use exactly 16 hex digits.");
    WiFi.mode(WIFI_OFF);
    return;
  }
  setenv("TZ", config::TimeZone, 1);
  tzset();
  if (localOnly) {
    loadAccess("apPassword", ALBUM_AP_PASSWORD, apPassword, sizeof apPassword);
    apReady = WiFi.softAP("E-Album", apPassword) &&
              WiFi.softAPConfig(hotspotIp, hotspotIp, IPAddress(255, 255, 255, 0)) &&
              WiFi.softAPIP() == hotspotIp;
    if (!apReady) {
      WiFi.mode(WIFI_OFF);
      Serial.println("E-Album hotspot setup failed");
      return;
    }
    // The phone is nearby in hotspot mode. Keep radio peaks down on USB power.
    if (!WiFi.setTxPower(WIFI_POWER_8_5dBm)) Serial.println("AP power unchanged");
  } else {
    WiFi.setAutoReconnect(true);
    WiFi.begin(config::WifiName, config::WifiPassword);
    configTzTime(config::TimeZone, "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
    if (!readings || xTaskCreate(weatherTask, "weather", 12288, readings, 1, nullptr) != pdPASS)
      Serial.println("Weather task failed");
  }
  if (requests) startServer();
  if (localOnly) Serial.println("E-Album ready at http://192.168.4.1/ (send ? for private link)");
}

void pollServices(Album &app, Photos &photos, Weather &weather) {
  static uint32_t retry = 0;
  if (!localOnly) {
    if (WiFi.status() == WL_CONNECTED) {
      if (WiFi.localIP() != lastIp) {
        lastIp = WiFi.localIP();
        Serial.println("WiFi connected (send ? for private link)");
      }
    } else if (millis() - retry > 30000) {
      WiFi.reconnect();
      retry = millis();
    }
  }
  if (settings) xQueueReceive(settings, &app.calendarMinutes, 0);
  Request request;
  while (requests && xQueueReceive(requests, &request, 0)) {
    if (request.slot) photos.scan(app, request.slot);
    else app.apply(request.action, millis());
  }
  // Weather is sampled with the next complete calendar, never a separate flash.
  if (readings) xQueueReceive(readings, &weather, 0);
  if (weather.code >= 0 && !weather.valid(millis())) weather = Weather();
}
}  // namespace album
