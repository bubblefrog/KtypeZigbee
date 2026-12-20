# MAX31856MUD+ & Waveshare ESP32-C6-Zero Carrier Board (KiCad 10, Rev 2.2)

An ultra-compact, **inline case-ready Zigbee 3.0 K-Type Thermocouple Sensor PCB (`37.0 × 24.0 mm`)** combining an **Analog Devices / Maxim MAX31856MUD+** (TSSOP-14) on the **top** layer with a flush-soldered **Waveshare ESP32-C6-Zero** on the **bottom** layer — with the **thermocouple terminal facing left** and the **USB-C port protruding ~1.3 mm past the right edge** for a clean enclosure cutout.

## Design Highlights (Rev 2.2)

- **Inline Case-Ready Form Factor**: **`37.0 × 24.0 mm`**, 2-layer `1.6 mm` FR4, `1.2 mm` rounded corners, 2× M2.5 mounting holes (`H1`, `H2`) on the left corners.
  - **Left edge (`-X`)**: `J1` 2-pin `5.08 mm` horizontal thermocouple screw terminal (`T-` / `T+`).
  - **Right edge (`+X`)**: ESP32-C6-Zero PCB edge sits flush with the carrier PCB right edge (`X1`), so the **USB-C receptacle protrudes ~1.3 mm** past the board edge just like on the bare Waveshare board.
- **Top Layer (`F.Cu`) — Single-Sided JLCPCB Economic PCBA**:
  - `U1` (`MAX31856MUD+`, TSSOP-14) and all 10 `0603` passives (`R1–R3`, `C1–C6`, `FB1`) sit on the **top side only**, keeping assembly on **JLCPCB Economic PCBA (Top side)** with zero bottom-side PCBA fees.
- **Bottom Layer (`B.Cu`) — Flush-Soldered Waveshare ESP32-C6-Zero (`U2`)**:
  - Custom project-local KiCad symbol, castellated SMD footprint, and aligned **official Waveshare 3D STEP model** (`libs/3dmodels/ESP32-C6-Zero.step`) verified to 0.01 mm in KiCad's 3D Viewer (`Alt+3`).
  - **Castellated SMD pads (`3.00 × 1.55 mm`)** extend `1.0 mm` past the module edges for easy hand-soldering, with **no paste aperture** and `exclude_from_pos_files` so JLCPCB leaves the bottom pads completely flat.
  - `J1`'s two THT pins sit **`~5.4 mm` clear** of the ESP32-C6-Zero; BOOT/RESET buttons and WS2812 RGB LED remain directly accessible on the outward face.
- **Dual-Layer RF Antenna Keepout**:
  - A dedicated copper/trace/via keepout zone (`RF_ANTENNA_KEEPOUT`, `5.2 × 8.8 mm`) clears **both `F.Cu` and `B.Cu`** directly over the ESP32-C6-Zero's 2.4 GHz ceramic antenna (`C3`), with the symmetric `/TC_N` and `/TC_P` traces skirting cleanly above and below it.
- **Datasheet EMI / RF Thermocouple Front-End & Analog Supply Filtering**:
  - `R1`, `R2` (`100 Ω`) + `C1` (`100 nF` diff) + `C2`, `C3` (`10 nF` CM to GND); `BIAS` (Pin 2) tied directly to `T-` (Pin 3).
  - `FB1` (`600 Ω @ 100 MHz` ferrite bead) wired in series between `+3V3` (`DVDD`) and `AVDD` (`C4` `100 nF` to GND) to keep ESP32-C6 SPI/RF switching noise out of the analog ADC; `C5` (`100 nF`) + `C6` (`1 µF`) decouple `+3V3` to GND directly over `U2`'s `3V3`/`GND` pins; `R3` (`10 kΩ`) pulls `/CS` high.
- **Verified Clean in KiCad 10.0.6**:
  - **ERC**: `0 Errors`, `0 Warnings`
  - **DRC + Schematic Parity**: `0 Violations`, `0 Unconnected pads`, `0 Footprint / Parity errors`

---

## Project Files

| File | Description |
| :--- | :--- |
| `max31856-breakout.kicad_pro` | KiCad 10 project file |
| `max31856-breakout.kicad_sch` | Schematic (Rev 2.2, ERC clean) |
| `max31856-breakout.kicad_pcb` | Routed `37 × 24 mm` inline PCB with RF keepout, 3D model & filled GND zones (DRC clean) |
| `libs/KTypeZigbee.kicad_sym` | Project-local symbol library (`Waveshare_ESP32-C6-Zero`) |
| `libs/KTypeZigbee.pretty/` | Project-local footprint library (`Waveshare_ESP32-C6-Zero_Castellated`) |
| `libs/3dmodels/ESP32-C6-Zero.step` | Official Waveshare ESP32-C6-Zero 3D STEP model (aligned for `Alt+3` 3D Viewer) |
| `sym-lib-table` / `fp-lib-table` | Project-local KiCad library tables |
| `production/max31856-breakout-gerbers.zip` | Ready-to-upload JLCPCB Gerber + Excellon drill archive |
| `production/bom_jlcpcb.csv` | JLCPCB BOM with LCSC part numbers |
| `production/cpl_jlcpcb.csv` | JLCPCB Top-side SMD Pick-and-Place (excludes bottom hand-soldered `U2`) |
| `production/render-3d-*.png` | Raytraced 3D clearance renders (top, bottom, front profile, isometric) |
| `production/schematic.pdf` | Printable schematic PDF |
| `production/pcb-front.svg` / `pcb-back.svg` | Vector PCB previews |

---

## Bill of Materials (BOM)

All JLCPCB-assembled passives are `0603` Basic parts; only `U1` is an Extended part.

| Designator | Value / Part | Footprint | Qty | LCSC Part # | Side / Assembly |
| :--- | :--- | :--- | :---: | :--- | :--- |
| `U1` | MAX31856MUD+ | TSSOP-14 (0.65 mm pitch) | 1 | `C53506` | Top — JLCPCB Economic PCBA |
| `R1, R2` | 100 Ω ±1% | 0603 | 2 | `C22775` | Top — JLCPCB Economic PCBA |
| `R3` | 10 kΩ ±1% | 0603 | 1 | `C25804` | Top — JLCPCB Economic PCBA |
| `C1, C4, C5` | 100 nF 50 V X7R | 0603 | 3 | `C14663` | Top — JLCPCB Economic PCBA |
| `C2, C3` | 10 nF 50 V X7R | 0603 | 2 | `C57112` | Top — JLCPCB Economic PCBA |
| `C6` | 1 µF 25 V X5R | 0603 | 1 | `C15849` | Top — JLCPCB Economic PCBA |
| `FB1` | 600 Ω @ 100 MHz | 0603 | 1 | `C1015` | Top — JLCPCB Economic PCBA |
| `J1` | 2-pin 5.08 mm Screw Terminal | Phoenix MKDS 1,5/2-5,08 | 1 | `C8465` | Top — Hand-solder (THT) |
| `U2` | Waveshare ESP32-C6-Zero | Castellated SMD (18×23.5 mm) | 1 | *(Waveshare)* | Bottom — Hand-solder flush |

---

## Internal GPIO Mapping (`U2` ↔ `U1`)

Matches [`firmware/include/config.h`](../../firmware/include/config.h) (all non-strapping GPIOs; onboard RGB LED = `GPIO8`, BOOT button = `GPIO9`):

| Signal | `U1` (MAX31856) Pin | `U2` (ESP32-C6-Zero) Pin | GPIO | Notes |
| :--- | :---: | :---: | :---: | :--- |
| `SCK` | 10 | 11 | `GPIO21` | Matches `PIN_MAX6675_SCK` |
| `SDO` (MISO) | 11 | 12 | `GPIO20` | Matches `PIN_MAX6675_MISO` |
| `SDI` (MOSI) | 12 | 13 | `GPIO19` | FSPI MOSI |
| `CS` | 9 | 14 | `GPIO18` | Matches `PIN_MAX6675_CS` (10 kΩ pull-up `R3`) |
| `DRDY` | 7 | 10 | `GPIO22` | Active-low conversion-ready interrupt (optional) |
| `FAULT` | 13 | 16 | `GPIO14` | Active-low fault alert (optional) |
| `+3V3` | 8 (`DVDD`), 5 (`AVDD` via `FB1`) | 3 (`3V3`) | — | Regulated 3.3 V output from ESP32-C6-Zero |
| `GND` | 1 (`AGND`), 14 (`DGND`) | 2 (`GND`) | — | Common ground plane |

---

## Ordering on JLCPCB & Assembly Guide

1. Upload `production/max31856-breakout-gerbers.zip` to [JLCPCB](https://jlcpcb.com/) (`2 Layers`, `1.6 mm`, `FR-4`, lead-free `HASL` or `ENIG`).
2. Enable **PCB Assembly → Economic → Assemble Top Side**, and upload `production/bom_jlcpcb.csv` + `production/cpl_jlcpcb.csv` (leave `J1` and `U2` unchecked/DNP).
3. **Important (PCBA 3D Viewer Check)**: Confirm **`U1` (MAX31856MUD+) Pin 1 dot** is at the **top-left** corner (facing `R2`/`C3` and `J1`).
4. **Hand-soldering `U2` (Waveshare ESP32-C6-Zero) onto the BOTTOM side**:
   - Flip the carrier PCB over to view the **bottom (`B.Cu`)** side (with `J1` THT pads on the right).
   - Place the ESP32-C6-Zero **component-side UP** with its **USB-C port pointing outward past the outer edge (`USB-C` silkscreen)** and **red ceramic antenna (`C3`) facing inward toward `J1` (`ANT` silkscreen)**.
   - Tack two opposite corner pads first (`5V` and `22`) to hold it flat, then solder all 18 castellated pads.
5. Flip back to the top side and solder `J1` (5.08 mm screw terminal) with wire entry facing outward to the left.
