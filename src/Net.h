// WiFi, setup network, NTP, web UI and firmware update. Runs in the loop task.
#pragma once
#include <Arduino.h>

namespace net {

void begin();
void loop();

bool online();
bool inSetup();               // the setup network is up
const char* setupSsid();
const char* setupKey();       // 8 digits, new on every start
String address();             // IP in the home network, or empty

}  // namespace net
