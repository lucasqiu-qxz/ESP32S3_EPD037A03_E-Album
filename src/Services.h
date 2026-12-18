#pragma once
#include "Photos.h"

namespace album {
void startServices(const Photos &photos);
void pollServices(Album &album, Photos &photos, Weather &weather);
void printAccess();
Calendar currentCalendar(const Weather &weather);
}  // namespace album
