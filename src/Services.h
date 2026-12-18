#pragma once
#include "Photos.h"

namespace album {
void startServices(const Photos &photos, uint16_t &calendarMinutes);
void pollServices(Album &album, Photos &photos, Weather &weather);
void printAccess();
Calendar currentCalendar(const Weather &weather, uint32_t epoch);
}  // namespace album
