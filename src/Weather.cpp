#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WiFi.h>
#include "Services.h"
#include "User_Setup.h"
#include "WeatherRoots.h"

namespace album {
namespace {
bool fetchWeather(Weather &out) {
  char url[192];
  snprintf(url, sizeof url,
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code", config::Latitude, config::Longitude);
  WiFiClientSecure client;
  client.setCACert(WeatherRoots);
  client.setHandshakeTimeout(12);
  HTTPClient http;
  http.useHTTP10(true);
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  if (!http.begin(client, url)) return false;
  int status = http.GET();
  JsonDocument doc;
  bool ok = status == HTTP_CODE_OK && !deserializeJson(doc, http.getStream());
  http.end();
  JsonObjectConst current = doc["current"].as<JsonObjectConst>();
  if (!ok || !current["temperature_2m"].is<float>() || !current["weather_code"].is<int>()) {
    Serial.printf("Weather unavailable, HTTP %d\n", status);
    return false;
  }
  const float c = current["temperature_2m"];
  const int code = current["weather_code"];
  if (!isfinite(c) || c < -100 || c > 80 || code < 0 || code > 99) return false;
  out.temperature = lroundf(c);
  out.code = code;
  out.received = millis();
  return true;
}
}  // namespace

// Run TLS and DNS on their own task. The loop owns the displayed snapshot.
void weatherTask(void *destination) {
  for (;;) {
    if (WiFi.status() != WL_CONNECTED || time(nullptr) < 1704067200) {
      delay(3000);
      continue;
    }
    Weather result;
    const bool success = fetchWeather(result);
    if (success) xQueueOverwrite(static_cast<QueueHandle_t>(destination), &result);
    delay(success ? 900000 : 120000);
  }
}

Calendar currentCalendar(const Weather &weather, uint32_t epoch) {
  Calendar model;
  const time_t now = epoch;
  struct tm t{};
  if (now >= 1704067200 && localtime_r(&now, &t)) {
    model.year = t.tm_year + 1900;
    model.month = t.tm_mon + 1;
    model.day = t.tm_mday;
    model.weekday = t.tm_wday;
    model.hour = t.tm_hour;
    model.minute = t.tm_min;
  }
  model.city = config::City;
  if (weather.valid(millis())) model.weather = weather;
  // Attach agenda / battery / pedometer / air-quality providers here.
  return model;
}
}  // namespace album
