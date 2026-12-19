#ifndef UI_DISPLAY_H
#define UI_DISPLAY_H

#include "app_state.h"

void initUIDisplay();
void updateLCDDisplay(const SystemState &state, const char *ipStr, bool wifiConnected);

#endif // UI_DISPLAY_H
