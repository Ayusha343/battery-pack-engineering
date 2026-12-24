# Repository Changes Summary

**Date:** 2026-12-25

## Firmware

### `Energy Meter/Code/main/main.ino`

- Added battery chemistry support for LFP, NMC, and lead-acid batteries.
- Replaced the nominal-voltage setting with a configuration based on:
  - Series or 12 V block count
  - Capacity in Ah
  - Per-cell cutoff voltage
  - Overcurrent limit
- Added persisted configuration and SoC state in NVS.
- Added undervoltage and overcurrent alarms with configurable trigger and clear timers.
- Added a non-blocking alarm LED pattern on GPIO 1.
- Added an option to reset SoC to 100%.
- Updated CSV logging with alarm status and configuration-reset markers.
- Added validated `/config` and `/config/get` web endpoints.
- Improved Wi-Fi startup, SD file handling, periodic log flushing, and file downloads.

### `Energy Meter/Code/main/setup.h`

- Added the alarm LED pin and battery chemistry constants.
- Added cutoff, overcurrent, current-deadband, and timer constants.
- Changed the first-boot defaults to:
  - 4 series elements
  - 15 Ah capacity
- Removed `DEFAULT_DESIGN_V`.

## Web Dashboard

### `Energy Meter/Code/main/web.h`

- Added chemistry and series/block configuration controls.
- Added capacity, cutoff, and overcurrent fields.
- Added undervoltage and overcurrent status display.
- Added a **Reset SoC to 100%** button.
- Added configuration loading and validated saving.
- Improved file-list rendering and downloads.

## Schematic

### `Energy Meter/Schematic/energy meter/energy meter.kicad_sch`

- Added a buzzer component (`BZ1`) and an additional ESP32 connector/power symbol.
- Updated the schematic with additional ESP32 GPIO and ground connections.

### `Energy Meter/Schematic/DC_meter.pdf`

- The PDF is modified.

### `.history`

- The nested schematic subproject pointer changed.

### KiCad Lock File

- `~energy meter.kicad_sch.lck` is deleted.

## VS Code Configuration

### `.vscode/arduino.json`

- Added a new Arduino configuration for the ESP32-C3.
- Configures board settings, COM port `COM8`, and the esptool programmer.

## Git State

- 7 tracked files are modified.
- 1 KiCad lock file is deleted.
- `.vscode/` is untracked.
- Nothing is currently staged.
