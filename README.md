# Fish shredder and grinder

Firmware for one weight-triggered fish batch on an ESP32-S3. The operator loads fish. When the weight is at or above the target and stable, the controller starts the grinder, then the shredder, opens the weighing-bin door, closes it, runs the motors on, and stops.

Motor power, overload protection, and the emergency stop stay in the hardwired electrical system. The firmware commands three outputs. It does not sense door position, and it does not resume a batch after reset.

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

The knob moves the selection. A press on the dashboard opens Auto, Manual, and Settings. A press on any other screen returns to the dashboard and discards an unsaved settings edit. A hold does nothing. KO confirms the selected row. It does not start or stop.

Green starts a batch only from the dashboard or Auto, and only when the machine is idle, armed, the weight is ready, and the I/O relationship read is unrelated. Red stops the automatic cycle. During manual, red leaves manual and turns the outputs off. Neither button clears a fault. Clear fault is a menu row. It works only when the I/O link is healthy. A relationship fault also needs the last read to be unrelated.

If the bin does not read empty within the maximum discharge time, the machine faults and turns every output off. The default is 10 s and the shortest setting is 1 s. A stored record below 1 s fails validation and the defaults load. The batch latches that time, so a settings change during the batch does not move it. Process shows the field as Max discharge, in seconds. The state line names the cause `Discharge timeout`, `I/O link`, or `I/O relay mode`. When the link is healthy, the instruction band says Open the menu to clear. After Clear fault, the machine is idle and arms again only when the bin reads empty and stable. This timeout is a process fault. The hardwired emergency stop and the motor overloads are unchanged.

At boot, before any channel is driven, the firmware closes every N4D8B08 channel and writes relationship register `0x00FD` to `0x0000`, then reads it back. It writes that unlink again whenever the I/O link returns. It never writes `0x00FE`. This reverses the earlier never-write rule because the piaya firmware does the same and works on its bench, and the relationship must be `0x0000` before any button is wired. Until that read succeeds, green, red, and Start do nothing and the machine does not fault for this reason. A value other than `0x0000` faults, turns every output off, sends no channel write, and the state line says `I/O relay mode`. System shows the last value. A failed close-all, unlink, or read counts as an I/O link fault and is not treated as confirmed. Clear fault then needs a healthy link and a later read of `0x0000`. If the boot write does not stick, correct the module by hand and then power-cycle it or reconnect. This is a guard. The hardwired emergency stop and the motor overloads are unchanged.

Green and red are N4D8B08 inputs, not ESP32 pins. A press is two fresh on polls and does not repeat while held. KO is GPIO 6, active low, and must stay down for 20 ms. Saving settings writes them to NVS and publishes them to the core. Back, or a knob press, throws away an unsaved edit. Weights on the panel are kilograms with two decimals. `25000` grams is `25.00 kg`.

## Changing the machine

Chip options live in `sdkconfig.defaults`: 16 MB flash, octal PSRAM, and a 1000 Hz tick. Slave IDs, baud, parity, pins, and the scale map live in `main/device/profile.c`. Either change needs a rebuild and flash. The panel edits weights and timers only.

Initial profile:

| Bus | Value |
|---|---|
| UART | UART 1, TX GPIO 15, RX GPIO 16, 9600 8N1, RS485 half-duplex. Direction pin DE on GPIO 17 (`use_de` true). |
| Scale | Slave 1, function `0x03`, register 0, count 2, signed 32-bit, low word first (QLST manual), unverified on the bench |
| Outputs | Slave 2, function `0x06`, registers `0x0001` to `0x0003`. Bit 0 shredder, bit 1 grinder, bit 2 door open. Data `0x0100` open, `0x0200` close |
| Inputs | Same slave, function `0x03`, registers `0x0081` and `0x0082`. Input 1 green, input 2 red. `0x0001` is pressed. The module's input-to-output relationship must be unrelated. |
| Panel | ST7789 on SPI2, SCLK 4, MOSI 5, CS 7, DC 8, RST 9, backlight 10 active high, 20 MHz, `swap_xy` on, `mirror_x` on, color inversion on. No MISO. |
| Encoder | A GPIO 11, B GPIO 12, switch GPIO 13, OK GPIO 6, active low, pull-ups |

The decoder treats a low switch as pressed. Quadrature debounce (2 ms), steps per detent (4), button debounce (20 ms), and long press (800 ms) are compiled into `main/ui/encoder_decode.c`. The same numbers are stored on the profile for the record. Editing only `profile.timing` does not change the decoder.

NVS namespace is `machine`, key `cfg`. The record is 54 bytes: version 1, twelve little-endian fields, then CRC-16/MODBUS of the first 52 bytes. A failed load keeps the defaults and raises `settings_reset`, including the first boot when no record exists.

## Layout

| Path | Role |
|---|---|
| `main/machine/` | State machine and the 10 ms control task |
| `main/modbus/` | RTU master, scale poll, coil writer, and the green/red input poll |
| `main/settings/` | Settings codec and NVS store |
| `main/status/` | Mutex snapshots and the operator command queue |
| `main/ui/` | Encoder decoder, OK key, green/red edges, and screen logic, host-tested |
| `main/hmi/` | ST7789, encoder GPIO, and the LVGL task |
| `main/device/` | Compiled profile, scale decode, and the UART board |
| `test/host/` | Host test programs |
| `docs/superpowers/specs/` | Firmware contract |
| `docs/superpowers/plans/` | Implementation plan this tree was built from |

Three tasks run after boot: HMI (priority 5, CPU 0), Modbus (priority 9, CPU 1), then control (priority 10, CPU 1). Control decides the outputs. Modbus is the only owner of the RS485 UART. The HMI task is the only caller of `lv_timer_handler`.
