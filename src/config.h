// Hardware configuration
// ESP32-S3-Zero + Allegro UCN5833A (32-bit latched sink driver) + 32x SLR2016
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------
//  Pins
//  The shift register and the bus are switched through the GPIO
//  registers directly and must be on GPIO 0..31.
// ---------------------------------------------------------------------
#if defined(CONFIG_IDF_TARGET_ESP32S3)
// ---- Waveshare ESP32-S3-Zero ----------------------------------------
//  Board connector 1 (2x5)            Board connector 2 (2x5)
//  1,2 VCC  3,4 GND  5 n/c            1..7 D0..D6
//  6 SI  7 STR  8 CLK                 8 A0  9 A1
//  9 OUT32  10 OE                     10 BLANK
#define PIN_SR_DATA      1   // conn.1 pin 6  SI
#define PIN_SR_STROBE    2   // conn.1 pin 7  STR
#define PIN_SR_CLK       3   // conn.1 pin 8  CLK
#define PIN_SR_OE        4   // conn.1 pin 10 OE
#define PIN_D0           5   // conn.2 pin 1
#define PIN_D1           6   // conn.2 pin 2
#define PIN_D2           7   // conn.2 pin 3
#define PIN_D3           8   // conn.2 pin 4
#define PIN_D4           9   // conn.2 pin 5
#define PIN_D5          10   // conn.2 pin 6
#define PIN_D6          11   // conn.2 pin 7
#define PIN_A0          12   // conn.2 pin 8
#define PIN_A1          13   // conn.2 pin 9
#define PIN_BL          43   // conn.2 pin 10 BLANK (pad "TX")
#define PIN_CLR         -1   // not on the connector
#define PIN_SR_OUT      -1   // conn.1 pin 9 OUT32: 5 V, ONLY through a divider (e.g. 44, pad "RX")

#else
// ---- classic ESP32 (DevKit), untested on hardware --------------------
#define PIN_SR_CLK      18
#define PIN_SR_DATA     23
#define PIN_SR_STROBE   19
#define PIN_SR_OE        5
#define PIN_D0          13
#define PIN_D1          14
#define PIN_D2          27
#define PIN_D3          26
#define PIN_D4          25
#define PIN_D5          17
#define PIN_D6          16
#define PIN_A0          22
#define PIN_A1          21
#define PIN_BL          32
#define PIN_CLR         -1
#define PIN_SR_OUT      -1
#endif
// PIN_BL, PIN_CLR and PIN_SR_OUT may be GPIO >= 32 as well, -1 = not used.

// ---------------------------------------------------------------------
//  Logic levels (as measured on this board)
// ---------------------------------------------------------------------
#define BL_ACTIVE_LOW     1   // BLANK low = display dark
#define SR_BIT_ACTIVE     1   // shift register bit 1 -> output sinks -> WR low
#define SR_OE_ACTIVE_LOW  0   // OUTPUT ENABLE high = outputs on (this board)

// ---------------------------------------------------------------------
//  Layout: 4 displays per row, 8 rows -> 16 x 8 characters
// ---------------------------------------------------------------------
#define DISPLAYS_PER_ROW  4
#define NUM_ROWS          8

// A1A0 = 00 is the rightmost digit. Can be toggled at runtime ("flip").
#define DEFAULT_DIGIT0_RIGHT  1

#define FORCE_UPPERCASE   0
#define REPLACEMENT_CHAR  '?'   // for codes > 127

// ---------------------------------------------------------------------
//  Timing in nanoseconds (generous)
// ---------------------------------------------------------------------
#define T_SR_CLK_NS     250    // CLOCK half period
#define T_SR_STROBE_NS  300    // STROBE pulse width
#define T_BUS_SETUP_NS  300    // data/address stable before WR
#define T_WR_PULSE_NS   1000   // minimum WR low time
#define T_WR_HOLD_NS    20000  // data stable after WR is released. The rising edge
                               // comes only from the SLR2016's weak internal pull-up
                               // (~50-200 kOhm). With external 4.7 kOhm: 2000.

#define BL_PWM_FREQ     10000  // Hz; below 5 kHz it beats with the displays' own multiplexing,
                               // pulses under ~3 us get lost (single digits go dark)
#define BL_MIN_PERCENT  5      // lowest brightness above off, keeps the pulses long enough
#define BL_PWM_BITS     8

// ---------------------------------------------------------------------
//  Characters of the SLR2016 below code 32 (read off the glass with "chars")
// ---------------------------------------------------------------------
#define GLYPH_AE       '\x16'   // ä (0x14 is an a with one dot)
#define GLYPH_AE_BIG   '\x15'   // Ä
#define GLYPH_OE_BIG   '\x17'   // Ö
#define GLYPH_OE       '\x18'   // ö
#define GLYPH_UE_BIG   '\x19'   // Ü
#define GLYPH_UE       '\x1A'   // ü
#define GLYPH_DEG_C    '\x1B'   // °C in one digit
#define GLYPH_DEG_F    '\x1C'   // °F in one digit
#define GLYPH_SZ       '\x1D'   // ß
#define GLYPH_STR_AE   "\x16"
#define GLYPH_STR_UE   "\x1A"
#define GLYPH_STR_DEG_C "\x1B"
