# KTypeZigbee — ESP32-C6 Zigbee K-Type Thermocouple Probe for Homey

A modern Zigbee 3.0 replacement for the legacy ESP8266 Wi-Fi/Homeyduino `KTypeHomey` project. Built on **ESP32-C6-DevKitC-1** (PlatformIO / `pioarduino 55.03.39` + Arduino-ESP32 3.3.9 / ESP-IDF 5.5.4 + official Zigbee 3.0 stack) and a custom **Athom Homey SDK v3** app (`homey-zigbeedriver` + `zigbee-clusters`).

## Why Analog Input (`0x000C`) instead of Temperature Measurement (`0x0402`)?

Standard Zigbee Temperature Measurement (`0x0402`) encodes temperature as a signed 16-bit integer in `0.01 °C` steps, capping out at **327.67 °C**. Because a K-type thermocouple with a MAX6675 measures **0 °C to 1023.75 °C** (0.25 °C resolution), this project exposes:

- **Endpoint 1 — ZCL Analog Input (`0x000C`)**: IEEE 754 `float32` `presentValue` in °C (`0.00` – `1023.75 °C`), mapped in Homey to standard `measure_temperature`.
- **Endpoint 2 — ZCL Binary Input (`0x000F`)**: Boolean `presentValue` (`true` = thermocouple open circuit or SPI bus fault), mapped in Homey to `alarm_probe_fault`.
- **Zigbee Role**: Always-on **Zigbee Router** (`ZIGBEE_ROUTER`), USB-powered, strengthening your Zigbee mesh.

---

## Hardware Wiring (`ESP32-C6-DevKitC-1` <-> `MAX6675`)

> **Important:** Power the MAX6675 from **3V3** (not 5V) so its SPI logic levels stay safe for ESP32-C6 GPIOs.

| MAX6675 Pin | ESP32-C6-DevKitC-1 Pin | Notes |
|---|---|---|
| `VCC` | `3V3` | 3.3 V supply (MAX6675 supports 3.0–5.5 V) |
| `GND` | `GND` | Common ground |
| `SCK` | `GPIO21` | Hardware SPI2 SCK (editable in `firmware/include/config.h`) |
| `SO` (MISO) | `GPIO20` | Hardware SPI2 MISO (read-only; MOSI unused) |
| `CS` | `GPIO18` | Chip Select (active-low) |

All three SPI pins avoid ESP32-C6 boot-strapping pins (`GPIO4`, `GPIO5`, `GPIO8`, `GPIO9`, `GPIO15`).

---

## Onboard LED & BOOT Button Controls

- **RGB LED (`GPIO8`)**:
  - **Blinking amber**: Searching / waiting to pair with Zigbee network
  - **Steady dim green**: Connected to Zigbee network and probe healthy
  - **Brief cyan pulse**: Temperature or fault report transmitted
  - **Blinking red**: Thermocouple open/disconnected or SPI sensor fault
  - **Solid purple**: Zigbee factory reset triggered
- **BOOT Button (`GPIO9`)**:
  - **Short press**: Immediately sends current temperature & fault status over Zigbee
  - **Hold 3 seconds**: Factory-resets Zigbee NVS (`Zigbee.factoryReset()`) and reboots into pairing mode

---

## Building & Flashing Firmware (`firmware/`)

```powershell
# Compile firmware
python -m platformio run -d firmware -e esp32-c6-devkitc-1

# Flash production MAX6675 firmware to ESP32-C6 on COM5
python -m platformio run -d firmware -e esp32-c6-devkitc-1 -t upload

# Flash simulated thermocouple test firmware (sweeps 0.00-1023.75 C in +/-10.25 C steps every ~5 s; keeps pairing!)
python -m platformio run -d firmware -e esp32-c6-devkitc-1-sim -t upload

# Open serial monitor (115200 baud)
python -m platformio device monitor -d firmware -e esp32-c6-devkitc-1

# Run MAX6675 parser & median filter unit tests on target (or -e native if gcc is installed)
python -m platformio test -d firmware -e esp32-c6-devkitc-1
```

---

## Installing the Homey SDK v3 App & Pairing (`homey-app/`)

1. Authenticate Homey CLI once and select your Homey Pro:
   ```powershell
   cd homey-app
   homey login
   ```
2. Validate and install the app onto your Homey Pro:
   ```powershell
   homey app validate --level debug
   homey app install
   ```
3. Pair the sensor in the Homey app:
   - Go to **Devices -> + (Add Device) -> K-Type Zigbee Probe -> K-Type Thermocouple Probe**.
   - Power the ESP32-C6 over USB (or hold **BOOT** for 3 seconds until the LED turns purple to clear any old Zigbee pairing).
   - Once paired, the LED switches to steady dim green (or blinking red if the thermocouple isn't connected yet).
4. Calibration, reporting settings & Flows (English / Swedish):
   - Open the device's **Advanced Settings / Avancerade inställningar** in Homey to configure:
     - **Temperature offset / Temperaturjustering** (`-50` to `+50 °C`, step `0.25 °C`)
     - **Minimum reporting interval / Minsta rapporteringsintervall** (`1–3600 s`, default `5 s`)
     - **Maximum reporting interval / Största rapporteringsintervall** (`5–3600 s`, default `60 s`)
     - **Temperature change threshold / Temperaturändring för rapport** (`0.25–50 °C`, default `0.5 °C`)
   - Changes to reporting settings are pushed live to the ESP32-C6 over standard ZCL `Configure Reporting` (no reflashing needed).
   - Use built-in `measure_temperature` / `alarm_probe_fault` cards or the dedicated **Temperature is higher/lower than...** (*Temperaturen är högre/lägre än...*) Flow condition cards.
