# SLR2016-Display

A home-made board from 2012 with 32 Siemens SLR2016 dot-matrix displays (16 × 8 characters)
behind an Allegro UCN5833A, brought back to life with an ESP32-S3.

<img src="docs/photos/ident.jpg" alt="All 32 displays showing the number of their shift register output" width="400">

## What it does

- **Clock and weather**: date and time from NTP, the weather from [open-meteo.com](https://open-meteo.com)
  (no key needed): temperature, sky, wind, humidity and today and tomorrow with low, high and chance of rain
- **Effects** below date and time, which stay, taking turns with the weather:
  - *Word clock*: the time in words ("ES IST KURZ NACH HALB ZEHN"), flipping in when it changes
  - *Quotes*: German quotations and Confucius from [zitat-service.de](https://www.zitat-service.de),
    Chuck Norris facts (English) from [chucknorris.io](https://api.chucknorris.io), or your own lines
  - *Forecast*: temperature curve, chance of rain and hours for the next 16 hours
  - *Wave*: a line sways across the rows like on an oscilloscope
  - *Typewriter*: the weather as a sentence, typed letter by letter
  - *Matrix* rain, a flight through the *stars* and *Snake*

  Which ones, how long and which sayings is set in the web UI, where each effect can also be shown at once
- **Text**: up to 8 lines of 16 characters from the web UI
- **Ticker**: a running text under the clock
- **Messages** over everything for a while, also from scripts:
  `http://slr2016.local/api/notify?text=Hello&s=15`
- **Split-flap effect**: a changed digit runs through the flaps before its new character, the change
  rolls over the board from top left; digits only turn through 0–9
- **Decrypt**: instead of the flaps, random characters run through a cell before the new one settles
- **Web UI** with a live preview of the glass, brightness, a place search for the weather, WiFi set-up
  and firmware update
- **Home Assistant** through MQTT discovery, see below
- **WiFi roaming**: joins the strongest access point of the network, looks again 20 s after each
  connection and when the signal stays below -65 dBm, and moves to one at least 8 dB stronger
- German or English on the glass, with real umlauts, ß and °C from the SLR2016's own character set

### First start

Without WiFi data the board opens the network **SLR2016-Setup** and shows its key on the displays.
Join it with a phone, the set-up page opens by itself (or go to `http://192.168.4.1`), pick your
network and save. Afterwards the board is at `http://slr2016.local` and shows its IP for a few seconds
after each start.

## Home Assistant

Enter your MQTT broker (the Mosquitto add-on, for example) under **Home Assistant (MQTT)** in the web UI.
The display then shows up in Home Assistant by itself as the device **SLR2016-Display**:

| Entity | What it does |
|---|---|
| Light *Display* | on, off and brightness |
| Select *Mode* | Clock, Text or Ticker |
| Text *Text* | the 8 lines, separated by `\|` |
| Text *Ticker* | the running text |
| Text *Message* | shown over everything for *Message duration* seconds |
| Switches *Split-flap*, *German* | settings |
| Numbers *Ticker step*, *Message duration* | settings |
| Button *Restart* | restarts the board |
| Sensors *WiFi signal*, *IP address* | diagnostics |

Messages with their own duration, for example from an automation:

```yaml
action: mqtt.publish
data:
  topic: slr2016/2ff798/message/set
  payload: '{"text": "Es klingelt!", "seconds": 30}'
```

The topics start with `slr2016/` and the last six digits of the board's MAC address (here `2ff798`);
the serial console prints them on connect, and *MQTT info* on the device page in Home Assistant
lists them too. The board sends its state retained to
`slr2016/xxxxxx/state` and `online`/`offline` to `slr2016/xxxxxx/status`.

## Case

A laser-cut case of 3 mm wood with a red acrylic front, leaning on a foot with the ESP32 and room for a cell:
see [case/](case/README.md). A first draft, not built yet.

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
