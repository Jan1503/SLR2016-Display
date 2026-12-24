# SLR2016-Display case (3 mm wood, red acrylic front)

<p align="center">
<img src="slr2016-front.png" width="400" alt="The case from the front"> <img src="slr2016-back.png" width="400" alt="The case from the back">
</p>

**A first draft, not built yet.** Head 111 × 153 mm and 45 mm deep, leaning back 10° on a wedge-shaped foot
(111 × 95 mm, 44 mm high at the front, 29 mm at the back). Assembly: `slr2016-exploded.png`, the foot from behind
without its top: `slr2016-foot.png`, all parts: `slr2016-sheets.png`. All dimensions are at the top of
`slr2016_case.py`; after a change run `python slr2016_case.py` (needs numpy and Pillow, takes a few minutes). The script
checks that no parts collide, that the front, board and back of the foot come out, and that every opening keeps
1 mm of wood.

## How it works
- **Head:** a stack of 12 wooden frames, glued, with the back glued on. The board goes in from the front.
  Four pads of 3 layers, glued to the back of the mask, press on its free edges (above the displays and in the lower
  corners beside the UCN5833A); frame 5 has a 3 mm lip that holds it from behind (with a strip of foam). The displays sit
  2 mm behind the acrylic, the socketed UCN5833A keeps 1 mm off the mask. The board's corner holes are not used.
- **Front:** red acrylic, and behind it a wooden mask with a window over the displays only: the board, the UCN5833A and
  the capacitor stay hidden. Both are held by 4 × M3×12 into nuts in frame 2, so they come off as one with the pads.
- **Cables:** behind the board the frames are open at the bottom across 76 mm, and so is the top of the foot. The plugs on the
  two pin strips at the lower corners point backwards, their wires go straight down into the foot. Nothing to unsolder.
- **Foot:** finger-jointed box, glued; the head stands in it with tabs. The back is held by 2 × M3×10 in nut blocks and
  carries the USB-C socket for power, the ESP32's own USB-C (for flashing) and the HW-775's button.
- **Inside the foot:** ESP32-S3-Zero on two layers of wood with foam tape, USB-C socket board and HW-775 as in Phosphor,
  and room for a 5000 mAh cell (955465 and similar) lying flat in front.

## Measure before cutting
| What | assumed | variable |
|---|---|---|
| Board | 92 × 134 mm (measured) | `PCB` |
| Front of the displays above the board | 10 mm (measured) | `DISP_UP` |
| Everything else on the front | at most 8 mm high: it must pass under the mask. The capacitor (11 mm) **comes out or lies down** | |
| UCN5833A in its socket | 8 mm high (measured), 52 × 15 mm in the middle below the displays (**place assumed**) | `UCN` |
| Free edges of the board for the pads | 12 × 8 mm, 2 mm from the top and lower edge, 3 to 15 mm from the sides: nothing higher than the board there | `PAD` |
| Window over the displays | the displays cover 81 × 99 mm from 22 mm above the board's lower edge (measured), sideways in the middle (**assumed**); the window has 1 mm of play around them | `DISP_WIN` |
| Behind the board | 25 mm: pin strips with Dupont plugs (2.5 + 14) and the bend of the wires (**not measured**) | `REAR` |
| Pins and plugs | at least 4 mm from the board's edges (lip 3 mm) | `LIP` |
| Wood, acrylic | 3.0 mm each | `T`, `AT` |
| Cell | at most 11 × 57 × 77 mm | `CELL` |
| ESP32-S3-Zero | 18 × 23.5 mm | `ESP` |

Then print `slr2016-paper.pdf` at 100 % ("Actual size") on A4, measure the 100 mm bar and lay the board face down on the
mask: all displays must be inside the window, the mounting holes and the UCN5833A outside it.

## Cutting
Import the SVGs into LightBurn and turn on "Cut inner shapes first" (small parts lie inside the frames). The dimensions are
nominal: set the cut width as "Kerf Offset". Cut `fit-test.svg` first and change the kerf offset until parts A and B fit
tightly. Four sheets of wood (up to 341 × 227 mm) and one piece of acrylic (113 × 155 mm).

**Red acrylic on a blue diode laser (Falcon A10 Pro, 450 nm):** red absorbs blue light, so it cuts; clear, blue and many
white sheets let the beam through and do not. Take **cast** acrylic (GS), not extruded (XT): it cuts cleaner and does not
melt back together. Leave the protective film on, use air assist, cut in several passes and try the settings on a scrap
first (LightBurn: Material Test). The fumes are unpleasant: vent them outside. Take PLEXIGLAS GS **3C01** "red
transparent", the usual red for display filters: you can read through it. 3H01 is opaque, 3H55 and 3H67 are translucent
(milky) and would blur the displays. Shops cut it to size, for example alles-aus-plexiglas.de or bervita.de.

**Or let a shop cut the acrylic:** `slr2016-acrylic.dxf` is the front in mm, with true arcs and circles, as seen from the
front (it is symmetrical anyway). Upload it where shapes are cut from DXF (expresszuschnitt.de, for example) in
PLEXIGLAS GS 3C01, 3 mm. The size is nominal (111 × 153 mm, holes 3.4 mm): the shop cuts to the line.

## Assembly
1. Glue the foot: floor, front, top and sides; not the back. Glue the four nut blocks in the back corners: the one with the
   hexagonal pocket inside, press an M3 nut in, a drop of superglue on its edge, none in the thread. Use the back as a gauge.
2. Glue the frames onto each other in order 1 to 12, with M3 screws through the corner holes of 1 and 2 so they line up;
   press the four M3 nuts into the pockets of frame 2 from the front first. Glue the head back on. Then glue the head into
   the top of the foot (tabs into slots).
3. Inside the foot: USB-C socket board on its riser with 2 × M2.5 through floor, base and riser; HW-775 on the base with
   1 mm foam tape against the stop; ESP32 on its risers with foam tape, its socket at the hole in the back. Cell with soft
   foam tape on the floor in front.
4. Stick a strip of 2 mm foam on the lip of frame 5. Plug the cables onto the board, feed them down into the foot and put
   the board in from the front, displays to the front.
5. Glue the pads onto the back of the mask, three layers each, using the paper template to place them. Lay the mask and
   the acrylic on and screw them on with 4 × M3×12.
6. Wire as in the main README, power as in the Regie panel: USB-C socket → HW-775 IN, HW-775 OUT → 5 V of the board and
   the ESP32. Without a cell the USB-C socket goes straight to 5 V. All 32 displays at full brightness draw up to about
   2 A: wires of at least 0.5 mm². A 5000 mAh cell lasts roughly 2 hours at full brightness, longer when dimmed. Do not flash over the ESP32's USB-C
   while the power supply is plugged in, or use the web update.
