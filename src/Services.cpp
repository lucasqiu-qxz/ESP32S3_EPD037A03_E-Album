#include <Arduino.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <sys/time.h>
#include "Services.h"
#include "User_Setup.h"

extern const char pageStart[] asm("_binary_tools_album_html_start");
extern const char pageEnd[] asm("_binary_tools_album_html_end");

namespace album {
void weatherTask(void *destination);
namespace {
struct Request { Action action; int slot; };
QueueHandle_t requests, readings;
const Photos *storage;
char key[17];
char apPassword[17];
bool localOnly;
IPAddress lastIp;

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

esp_err_t enqueue(httpd_req_t *req, Action action, int slot = 0) {
  Request change{action, slot};
  if (!xQueueSend(requests, &change, pdMS_TO_TICKS(200)))
    return reject(req, "Device busy", HTTPD_500_INTERNAL_SERVER_ERROR);
  return httpd_resp_sendstr(req, "OK");
}

esp_err_t control(httpd_req_t *req) {
  if (!authorized(req)) return reject(req, "Invalid key", HTTPD_403_FORBIDDEN);
  char cmd[16];
  if (httpd_req_get_hdr_value_str(req, "X-Action", cmd, sizeof cmd) != ESP_OK)
    return reject(req, "Missing command");
  if (!strcmp(cmd,"next")) return enqueue(req, Action::Next);
  if (!strcmp(cmd,"prev")) return enqueue(req, Action::Previous);
  if (!strcmp(cmd,"photo")) return enqueue(req, Action::Photo);
  if (!strcmp(cmd,"calendar")) return enqueue(req, Action::Calendar);
  if (!strcmp(cmd,"sync")) {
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
  char id[3];
  if (req->content_len != FrameBytes ||
      httpd_req_get_hdr_value_str(req, "X-Slot", id, sizeof id) != ESP_OK ||
      strspn(id, "0123456789") != strlen(id) || atoi(id) < 1 || atoi(id) > MaxPhotos)
    return reject(req, "Invalid slot or frame size");
  const int slot = atoi(id);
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
    {"/photo", HTTP_POST, upload, nullptr},
    {"/control", HTTP_POST, control, nullptr}
  };
  for (const auto &route : routes)
    if (httpd_register_uri_handler(server, &route) != ESP_OK) Serial.println("Route failed");
}
}  // namespace

void printAccess() {
  if (localOnly) Serial.printf("AP E-Album password=%s\n", apPassword);
  else if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connecting...");
    return;
  }
  const IPAddress ip = localOnly ? WiFi.softAPIP() : WiFi.localIP();
  Serial.printf("Album http://%s/#%s\n", ip.toString().c_str(), key);
}

void startServices(const Photos &photos) {
  storage = &photos;
  requests = xQueueCreate(10, sizeof(Request));
  readings = xQueueCreate(1, sizeof(Weather));
  localOnly = !config::WifiName[0];
  WiFi.persistent(false);
  WiFi.mode(localOnly ? WIFI_AP : WIFI_STA);
  snprintf(key, sizeof key, "%08x%08x", esp_random(), esp_random());
  setenv("TZ", config::TimeZone, 1);
  tzset();
  if (localOnly) {
    snprintf(apPassword, sizeof apPassword, "%08x%08x", esp_random(), esp_random());
    if (!WiFi.softAP("E-Album", apPassword)) Serial.println("AP failed");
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
  printAccess();
}

void pollServices(Album &app, Photos &photos, Weather &weather) {
  static uint32_t retry = 0;
  if (!localOnly) {
    if (WiFi.status() == WL_CONNECTED) {
      if (WiFi.localIP() != lastIp) { lastIp = WiFi.localIP(); printAccess(); }
    } else if (millis() - retry > 30000) {
      WiFi.reconnect();
      retry = millis();
    }
  }
  Request request;
  while (requests && xQueueReceive(requests, &request, 0)) {
    if (request.slot) photos.scan(app, request.slot);
    else app.apply(request.action);
  }
  Weather update;
  if (readings && xQueueReceive(readings, &update, 0)) {
    const bool changed = update.temperature != weather.temperature || update.code != weather.code;
    weather = update;
    if (changed && app.page == Page::Calendar) app.dirty = true;
  }
  if (weather.code >= 0 && !weather.valid(millis())) {
    weather = Weather();
    if (app.page == Page::Calendar) app.dirty = true;
  }
}
}  // namespace album
