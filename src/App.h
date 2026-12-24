// What the web UI may ask of the application (implemented in main.cpp).
#pragma once
#include <Arduino.h>

namespace app {

void applySettings();                          // settings changed: brightness, flap, view
void notify(const char* text, uint16_t seconds);  // message over everything for a while
String screenText();                           // the 128 target characters, for the preview
const char* messageText();                     // the message on the glass as sent (UTF-8), or ""
void showEffect(uint8_t id);                   // one effect now, for settings.effectSec
const char* effectNow();                       // name of the effect on the glass, or ""

}  // namespace app
