# Fish shredder and grinder

Firmware for one weight-triggered fish batch on an ESP32-S3. After every boot the door homes in reverse, then the scale must be tared. When the weight is tared, at or above the target, and stable, the controller starts the grinder, then the shredder, runs the door forward, holds it, runs the door reverse, runs the motors on, and homes the door again.

Motor power, overload protection, and the emergency stop stay in the hardwired electrical system. The firmware commands four outputs. It does not sense door position, and it does not resume a batch after reset. Door times and the tare tolerance below are placeholders. The dead time is TBD. None of them are measured.

The behavior contract is [docs/superpowers/specs/2026-11-21-fish-shredder-grinder-firmware-design.md](docs/superpowers/specs/2026-11-21-fish-shredder-grinder-firmware-design.md).

## What you need

- ESP-IDF 6.1 (`>=6.1.0,<6.2.0`). This tree was built with 6.1.0. Stay on build system v1. ESP-IDF 6.1.1 build system v2 fails the bootloader when octal PSRAM is enabled (IDFGH-18754). The root `CMakeLists.txt` keeps the classic project form for that reason.
- A host C compiler, CMake, and Ninja, for the tests that do not need a board. On the development machine those are GCC 15.2.0, the CMake and Ninja shipped with ESP-IDF, and a PowerShell ESP-IDF environment.
- The module is an ESP32-S3 N16R8: 16 MB flash and octal PSRAM. The panel is an ST7789, 320 by 240, driven by LVGL 9.5.0 and the ESP-IDF ST7789 driver. Color inversion is on.

No Arduino framework and no Arduino libraries.

## Host tests

From the repository root, in a shell where `cmake`, `ninja`, and `gcc` are on `PATH`:

```powershell
cmake -S test/host -B build/host -G Ninja -DCMAKE_C_COMPILER=gcc
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

A good run ends with `100% tests passed`. The nine programs cover CRC-16/MODBUS, the settings record, the batch state machine, the Modbus master, scale decode and the compiled profile, the encoder, screen navigation, the green and red button edges, and the OK-key debounce. They compile plain C and do not include ESP-IDF headers.

## Build and flash

Open an ESP-IDF 6.1 shell, then from the repository root:

```powershell
idf.py -B build/idf set-target esp32s3
idf.py -B build/idf build
idf.py -B build/idf -p COM5 flash monitor
```

Replace `COM5` with the board's serial port. `set-target` is only needed once. It writes `sdkconfig`. Commit `sdkconfig.defaults`, not `sdkconfig`.

Use `-B build/idf` when `build/host` also exists. `idf.py set-target` refuses to wipe a `build/` directory that is not its own CMake tree, and the host tests live at `build/host`.

`idf.py build` prints `Project build complete` when the image links. The image is about 575 KB in a 3 MB factory partition. Live scale, contactor, actuator, and fish checks are commissioning steps and are not part of the host suite.

## Operator panel

The knob moves the selection. A press on the dashboard opens Auto, Manual, and Settings. A press on any other screen returns to the dashboard and discards an unsaved settings edit. A hold of the knob does nothing. A short KO press confirms the selected row on a menu. On the dashboard a short KO press does nothing. A long KO press on the dashboard tares the scale. KO does not start or stop.

The batch starts on its own when the machine is tared, idle, armed, the weight is ready, and the I/O relationship read is unrelated. Green is not required. Red stops the automatic cycle. During manual, red leaves manual and turns the outputs off. Neither button clears a fault. Clear fault is a menu row. It works only when the I/O link is healthy. A relationship fault also needs the last read to be unrelated.

If the bin does not read empty and stable within the maximum discharge time, the machine faults, turns both motors off, and then runs door reverse for the door-close time. The default discharge hold is 10 s and the shortest setting is 1 s. A stored record below 1 s fails validation and the defaults load. The batch latches that time, so a settings change during the batch does not move it. Process shows the field as Max discharge, in seconds. The state line names the cause `Discharge timeout`, `I/O link`, or `I/O relay mode`. The banner also says `Homing door`, `Tare needed`, or `Empty the scale first`. When the link is healthy, the instruction band says Open the menu to clear. After Clear fault, the machine is idle if it is already tared, and it arms again only when the bin reads empty and stable. If it is not tared, clear returns to `Tare needed`. A lost I/O link keeps the fault until the link returns, then the door-reverse close runs. This timeout is a process fault. The hardwired emergency stop and the motor overloads are unchanged.

A confirmed stop drops every output and goes idle. It does not run the timed reverse close. The batch starts with no green press once the machine is tared, the weight is ready, and the reading is stable. Door forward and door reverse are never both on. A direction change waits the dead time with both off. The default dead time is 500 ms, a placeholder marked TBD. Door forward defaults to 2000 ms, door close to 4000 ms, and manual door to 2000 ms. The tare tolerance defaults to 50 g. All of those are placeholders and are not measured. The tare is the QLST peel. The firmware writes it. It is lost at power-up and is not stored in NVS. The cancel value `0x0002` is not sent. A fresh sample counts for control when it is at least minus the tare tolerance. Below that it is ignored. A negative reading does not start a batch. It can re-arm when it is stable and below the reset threshold.

At boot, before any channel is driven, the firmware closes every N4D8B08 channel and writes relationship register `0x00FD` to `0x0000`, then reads it back. It writes that unlink again whenever the I/O link returns. It never writes `0x00FE`. This reverses the earlier never-write rule because the piaya firmware does the same and works on its bench, and the relationship must be `0x0000` before any button is wired. Until that read succeeds, green, red, and Start do nothing and the machine does not fault for this reason. A value other than `0x0000` faults, turns every output off, sends no channel write, and the state line says `I/O relay mode`. System shows the last value. A failed close-all, unlink, or read counts as an I/O link fault and is not treated as confirmed. Clear fault then needs a healthy link and a later read of `0x0000`. If the boot write does not stick, correct the module by hand and then power-cycle it or reconnect. This is a guard. The hardwired emergency stop and the motor overloads are unchanged.

Green and red are N4D8B08 inputs, not ESP32 pins. A press is two fresh on polls and does not repeat while held. KO is GPIO 6, active low, and must stay down for 20 ms. Saving settings writes them to NVS and publishes them to the core. Back, or a knob press, throws away an unsaved edit. Weights on the panel are kilograms with two decimals. `25000` grams is `25.00 kg`.

## Changing the machine

Chip options live in `sdkconfig.defaults`: 16 MB flash, octal PSRAM, and a 1000 Hz tick. Slave IDs, baud, parity, pins, and the scale map live in `main/device/profile.c`. Either change needs a rebuild and flash. The panel edits weights and timers only.

Initial profile:

| Bus | Value |
|---|---|
| UART | UART 1, TX GPIO 15, RX GPIO 16, 9600 8N1, RS485 half-duplex. Direction pin DE on GPIO 17 (`use_de` true). |
| Scale | Slave 1, function `0x03`, register 0, count 2, signed 32-bit, low word first (QLST manual), unverified on the bench |
| Outputs | Slave 2, function `0x06`, registers `0x0001` to `0x0004`. Bit 0 shredder, bit 1 grinder, bit 2 door forward, bit 3 door reverse. Data `0x0100` open, `0x0200` close |
| Scale tare | Slave 1, function `0x06`, register `0x0011`, value `0x0001` (`01 06 00 11 00 01 18 0F`). Sent once when a dashboard long-press is within the tare tolerance. Cancel `0x0002` is not sent |
| Inputs | Same slave, function `0x03`, registers `0x0081` and `0x0082`. Input 1 green, input 2 red. `0x0001` is pressed. The module's input-to-output relationship must be unrelated. |
| Panel | ST7789 on SPI2, SCLK 4, MOSI 5, CS 7, DC 8, RST 9, backlight 10 active high, 20 MHz, `swap_xy` on, `mirror_x` on, color inversion on. No MISO. |
| Encoder | A GPIO 11, B GPIO 12, switch GPIO 13, OK GPIO 6, active low, pull-ups |

The decoder treats a low switch as pressed. Quadrature debounce (2 ms), steps per detent (4), button debounce (20 ms), and long press (800 ms) are compiled into `main/ui/encoder_decode.c`. The same numbers are stored on the profile for the record. Editing only `profile.timing` does not change the decoder.

NVS namespace is `machine`, key `cfg`. The record is 66 bytes: version 2, fifteen little-endian fields, then CRC-16/MODBUS of the first 64 bytes. An older 54-byte record fails the length check and the defaults load. A failed load keeps the defaults and raises `settings_reset`, including the first boot when no record exists. The tare itself is not in this record.

## Layout

| Path | Role |
|---|---|
| `main/machine/` | State machine and the 10 ms control task |
| `main/modbus/` | RTU master, scale poll, QLST peel, channel writer, and the green/red input poll |
| `main/settings/` | Settings codec and NVS store |
| `main/status/` | Mutex snapshots and the operator command queue |
| `main/ui/` | Encoder decoder, OK key, green/red edges, and screen logic, host-tested |
| `main/hmi/` | ST7789, encoder GPIO, and the LVGL task |
| `main/device/` | Compiled profile, scale decode, and the UART board |
| `test/host/` | Host test programs |
| `docs/superpowers/specs/` | Firmware contract |
| `docs/superpowers/plans/` | Implementation plan this tree was built from |

Three tasks run after boot: HMI (priority 5, CPU 0), Modbus (priority 9, CPU 1), then control (priority 10, CPU 1). Control decides the outputs. Modbus is the only owner of the RS485 UART. The HMI task is the only caller of `lv_timer_handler`.
