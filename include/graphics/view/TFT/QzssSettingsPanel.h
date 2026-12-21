#pragma once

#include "lvgl.h"

struct QzssSettingsUiCallbacks;

void serviceQzssSettings(const QzssSettingsUiCallbacks &callbacks);
void createQzssStatus(lv_display_t *display);
void startQzssStatus();
void refreshQzssStatus();
