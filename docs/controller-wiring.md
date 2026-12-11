# Controller Wiring

Wiring for the ESP32-S3 controller: the 2.4-inch SPI TFT, the EC11 encoder, and the RS485 bus. Pin numbers are the ESP32-S3 GPIO numbers compiled in `main/device/profile.c`. On a development board, use the GPIO number printed on the silk, not the header position.

The ESP32-S3 GPIOs are 3.3 V. Do not connect a 5 V logic output to any GPIO. That includes a 5 V RS485 module's receiver pin. The display header's `VCC` pin is marked 3.3 V/5 V; the signal pins on that header are still driven by 3.3 V GPIOs.

Share one logic ground between the ESP32 board, the TFT, the encoder, and the RS485 module.

## 1. Display header

The board on the bench is marked V1.2. The back legend says:

```text
2.4 TFT + EC11
2.4 TFT : 320*240 RGB
TFT Drive IC : ST7789
TFT Interface : 4-SPI
EC11 Interface : A, B, PUSH
START KEY : KO
VCC: 3.3V/5V
```

The 12-pin header is labeled from the end next to the `V1.2` mark:

```text
KO  PUSH  B  A  BLK  CS  DC  RES  SDA  SCL  VCC  GND
```

`SCL` and `SDA` are the 4-wire SPI clock and the SPI data into the panel. This header is not I2C, and it has no MISO pin. The controller is an ST7789, 320×240. SPI mode 0, 20 MHz, SPI2. Backlight turns on when GPIO 10 is high.

`main/hmi/display.c` initializes this panel as an ST7789 and turns color inversion on. Before that firmware runs, VCC already lights the backlight, so the glass is blank white. That white field is the reset state, not a sign the panel is dead.

| Silk | ESP32-S3    | Function                                                  |
| ---- | ----------- | --------------------------------------------------------- |
| KO   | GPIO 6      | OK key, active low. Confirms the selected row. It does not start or stop a batch. |
| PUSH | GPIO 13     | Encoder push button                                       |
| B    | GPIO 12     | Encoder quadrature B                                      |
| A    | GPIO 11     | Encoder quadrature A                                      |
| BLK  | GPIO 10     | Backlight, active high                                    |
| CS   | GPIO 7      | Chip select, active low                                   |
| DC   | GPIO 8      | Data / command                                            |
| RES  | GPIO 9      | Panel reset, active low                                   |
| SDA  | GPIO 5      | SPI data, ESP32 to panel                                  |
| SCL  | GPIO 4      | SPI clock                                                 |
| VCC  | 3.3 V       | Module supply. The silk also allows 5 V on this pin only. |
| GND  | GND         | Logic ground                                              |

`A`, `B`, and `PUSH` are the EC11. The ESP32 enables internal pull-ups on GPIO 11, 12, 13, and 6. Both switches are active low. `KO` is the square OK key on the same header, not the encoder common. It confirms the selected menu, settings, or manual row. It does not start or stop a batch.

Use the ESP32 3.3 V pin for `VCC`. The silk allows 5 V on `VCC`, and the signal pins must still come from the 3.3 V GPIOs above.

Use short wires for `SCL`, `SDA`, and `CS`. Keep them away from motor cables and the RS485 pair.

One detent is four quadrature edges in the firmware. The firmware crosses phases A and B, so turning the knob clockwise moves the selection down. Leave GPIO 11 on `A` and GPIO 12 on `B`.

| Action | Result on the panel |
|---|---|
| Rotate | Move the selection, or change the value being edited |
| Short press on `PUSH` on the dashboard | Open Auto, Manual, and Settings |
| Short press on `PUSH` on any other screen | Return to the dashboard. An unsaved settings edit is discarded. From Manual the machine also leaves manual. |
| `KO` | Confirm the selected row |
| Hold `PUSH` | Nothing |

The profile swaps X and Y and mirrors X, so the picture is upright with the encoder on the right. `mirror_y` stays off. Changing those flags requires a rebuild.

## 2. RS485 module to ESP32-S3

The converter is the HW-097 MAX485 RS485 module. Its TTL-side header is marked, in order (verify each pin by continuity before wiring; this label set comes from the earlier XY-S485 and is not yet confirmed for the HW-097):

```text
GND  RXD  TXD  VCC
```

The HW-097 has a MAX485 transceiver with DE and RE brought to the header. On the bench, solder DE and RE together so one pin controls direction: high transmits, low receives. The firmware drives that pin from GPIO 17 (`de_pin = 17`, `use_de = true`), and the UART runs in RS485 half-duplex mode. GPIO 16 is the UART receive pin.

The silk names are from the module. `TXD` is the module's output, and `RXD` is the module's input, so the pair crosses:

| Module silk | ESP32-S3 | Direction |
|---|---|---|
| GND | GND | Common |
| RXD | GPIO 15 | ESP32 transmits into the module |
| TXD | GPIO 16 | Module sends received bus data into the ESP32 |
| DE and RE (bridged) | GPIO 17 | Direction: high = transmit, low = receive |
| VCC | 5 V | HW-097 supply, from a 5 V source (not an ESP32 3.3 V pin). Level shifter on RO and TXD lines. |

Follow the letters under the white plug, not the wire colors. The two screws on the black terminal are the bus pins A and B. UART 1 stays at 9600 baud, 8 data bits, no parity, 1 stop bit.

The HW-097 is a 5 V module (bench reading). Its `TXD` output swings to 5 V, so a bidirectional 4-channel level shifter sits between the ESP32 and the HW-097:

| Shifter side | Connect | Signal |
|---|---|---|
| LV reference | ESP32 3.3 V | Low-voltage side |
| HV reference | 5 V step-down output | High-voltage side |
| LV channel 1 | GPIO 16 (UART RX) | RO from HW-097 (HV side) |
| LV channel 2 | GPIO 15 (UART TX) | DI to HW-097 (HV side) |
| LV channel 3 | GPIO 17 (DE/RE) | DE and RE bridged to HW-097 (HV side) |
| LV channel 4 | Unused | Leave per the shifter's datasheet; not yet verified for this board |

Common GND between the ESP32, the shifter, the 5 V supply, and the HW-097. The ESP32 `RXD`, `DE`, and `RE` inputs are driven from 3.3 V GPIOs; confirm the MAX485 input thresholds at 5 V before relying on them. Check the bus termination on the board before adding a resistor; the HW-097 termination is not yet verified.

## 3. RS485 bus

The ESP32 is the only master. The scale and the N4D8B08 are slaves. Wire them as one daisy chain, not a star. Slave addresses, the QLST calibration, and the N4D8B08 input-to-output setting are in [rs485-device-setup.md](rs485-device-setup.md).

```text
ESP32-S3 GPIO 15 TX ---- XY-S485 RXD
ESP32-S3 GPIO 16 RX ---- XY-S485 TXD
ESP32-S3 GND ---------- XY-S485 GND
ESP32-S3 3.3 V -------- XY-S485 VCC
ESP32-S3 GPIO 17 ------- HW-097 DE and RE (bridged)

XY-S485 A ---- twisted pair ---- scale A ---- twisted pair ---- N4D8B08 A
XY-S485 B ---- twisted pair ---- scale B ---- twisted pair ---- N4D8B08 B
XY-S485 GND -- common reference -- scale GND -- N4D8B08 GND
```

| Device | Slave ID | What the master does |
|---|---:|---|
| Scale monitor | 1 | Read holding registers 0 and 1, function `0x03` |
| N4D8B08 | 2 | Write registers `0x0001`, `0x0002`, `0x0003`, and `0x0004`, function `0x06` (`0x0100` open, `0x0200` close). Read inputs 1 and 2 from holding registers `0x0081` and `0x0082`, function `0x03`. |

Register `0x0001` is the shredder contactor command (DO1). Register `0x0002` is the grinder (DO2). Register `0x0003` is door forward (DO3). Register `0x0004` is door reverse (DO4). Those outputs stay on the N4D8B08. They do not land on ESP32 pins. The firmware never turns forward and reverse on together. Before a direction change it turns both off, then waits the door dead time. The default is 500 ms, a placeholder marked TBD, and it has not been measured. The electrical interlock and any relay rating are outside this firmware.

Input 1 is the green start button. Input 2 is the red stop button. A register value of `0x0001` means pressed. The firmware reads those two registers on each poll. At boot it closes every channel and writes `0x00FD = 0x0000`, then reads `0x00FD` back. It writes that unlink again when the I/O link returns. It never writes `0x00FE`. A read-back other than `0x0000` faults and sends no channel write. If that write does not stick, set `0x00FD` by hand so an input cannot operate a relay by itself. The hardware emergency stop stays off the ESP32.

Bus rules:

- Use one twisted pair for A and B.
- Connect A to A and B to B on every device.
- Check the converter's own termination before adding a 120 Ω resistor. Put a second 120 Ω only at the far end of a long cable. Omit it on a short bench lead.
- Do not branch the pair into a star.
- Keep the pair away from the 220 V motor cables.
- Give the slaves the same baud, parity, and stop bits as the ESP32: 9600, 8 data bits, no parity, 1 stop bit. Those values are in `main/device/profile.c`. A different scale map or baud rate is changed there and rebuilt, not on the TFT.

If neither slave answers, swap A and B at the RS485 module and test again. If only one slave answers, that slave's A and B are reversed relative to the other device.

The System screen shows the scale link, the I/O link, both slave IDs, the baud rate, and the last Modbus results. `Scale link OK` and `I/O link OK` mean those devices answered a valid Modbus frame.

## 4. What stays off the ESP32

Motor power, the contactor coils, and the emergency stop are not wired to the ESP32. The N4D8B08 outputs switch the contactor and door-controller inputs through the interface the module requires. They do not switch 220 V directly.

The door has no position feedback into the ESP32. Travel is timed only. GPIO 16 is the UART receive pin, and GPIO 17 drives the converter's direction pin (DE and RE bridged). Door forward, door close, manual door, and the dead time are placeholders and have not been measured.
