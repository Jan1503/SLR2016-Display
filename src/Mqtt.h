// MQTT with Home Assistant discovery.
//
// The client runs in its own task on core 0, so a slow or missing broker never
// stalls the glass. Commands come back through a queue and are applied in
// mqtt::loop() on the main loop, like the ones from the web UI.
#pragma once
#include <Arduino.h>

namespace mqtt {

void begin();               // after net::begin()
void loop();                // main loop: apply commands, publish state changes
void configure();           // broker settings changed: reconnect
const char* status();       // for the web UI

}  // namespace mqtt
