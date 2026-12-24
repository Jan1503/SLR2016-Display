# SLR2016-Display

A home-made board from 2012 with 32 Siemens SLR2016 dot-matrix displays (16 × 8 characters)
behind an Allegro UCN5833A, brought back to life with an ESP32-S3.

<img src="docs/photos/ident.jpg" alt="All 32 displays showing the number of their shift register output" width="400">

## Planned

- Web UI to send text, pick modes and set the brightness
- Clock and weather
- Split-flap effect: on a change every digit runs through the character set until it shows the
  right character
- MQTT with Home Assistant discovery

## Hardware

| Part | |
|---|---|
| Displays | 32 × SLR2016 (4 characters, 5 × 7 dots, red), 4 per row, 8 rows |
| Driver | UCN5833A, 32-bit shift register with latch and open-collector outputs, one output per WR |
| Controller | Waveshare ESP32-S3-Zero |

All displays share D0–D6 and A0/A1. A write puts the code and the digit address on the bus, shifts
one active bit to the display's output, pulses OUTPUT ENABLE and shifts the bit out again
(33 clocks per character). WR must never be low while the bus changes: the SLR2016 stores
the in-between states as well.

### Wiring

| Board connector | Signal | ESP32-S3-Zero |
|---|---|---|
| 1: 1, 2 | VCC 5 V | own 5 V supply |
| 1: 3, 4 | GND | GND |
| 1: 6 | SI | GPIO1 |
| 1: 7 | STR | GPIO2 |
| 1: 8 | CLK | GPIO3 |
| 1: 10 | OE (high = outputs on) | GPIO4 |
| 1: 9 | OUT32 | not connected (5 V, needs a divider) |
| 2: 1–7 | D0–D6 | GPIO5–GPIO11 |
| 2: 8, 9 | A0, A1 | GPIO12, GPIO13 |
| 2: 10 | BLANK (low = dark) | GPIO43 (pad TX) |

The board works at 3.3 V logic from the ESP32-S3 without level shifters. WR has no external
pull-ups: the SLR2016's weak internal pull-up is enough, but its rising edge is slow, so the data
stays on the bus for 20 µs after each write (`T_WR_HOLD_NS`).

## Build

```powershell
pio run -t upload
```

Serial console over USB at 115200 baud, `help` lists the commands. The display order is stored in
flash; on a new board `ident` shows the output number on every display, `order` takes them from
top left to bottom right and `save` keeps them.

## License

GPL-3.0, see [LICENSE](LICENSE).
