#pragma once
// Copy to LocalConfig.h before editing. Empty SSID starts a private hotspot.
namespace config {
constexpr char WifiName[] = "";
constexpr char WifiPassword[] = "";
constexpr char TimeZone[] = "CST-8";  // POSIX, UTC+8
constexpr float Latitude = 22.54f, Longitude = 114.06f;
constexpr char City[] = "深圳";  // Up to four glyphs, see tools/font.py
constexpr unsigned CalendarMinutes = 1;  // Full refresh, only while viewing calendar
constexpr bool Rotate180 = false;
}
