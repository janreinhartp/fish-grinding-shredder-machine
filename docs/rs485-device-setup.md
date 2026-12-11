# RS485 device setup

Setup for the two slaves on the machine bus: the QLST load-cell transmitter and the N4D8B08 input/output module. The ESP32-S3 is the only master once the machine is running. Pin numbers, the XY-S485 plug, and the daisy-chain drawing are in [controller-wiring.md](controller-wiring.md).

Do this setup with one master on the bus. Unplug the ESP32 transmit and receive wires, or leave the controller powered off, while a USB-RS485 adapter is writing these settings. Two masters on the same pair will corrupt the frames.

Both slaves use the same serial settings the firmware opens on UART 1:

| Setting | Value |
|---|---|
| Baud | 9600 |
| Data bits | 8 |
| Parity | none |
| Stop bits | 1 |
| Protocol | Modbus RTU |

| Device | Slave ID | Role on this machine |
|---|---:|---|
| QLST load-cell transmitter | 1 | Weight, holding registers 0 and 1, function `0x03` |
| N4D8B08 | 2 | Shredder, grinder, and door outputs. Green and red inputs |

Those two IDs are compiled in `main/device/profile.c`. A different ID or baud needs a change there and a new firmware image. The panel cannot change them.

## Bus

Connect A to A and B to B on the XY-S485, the QLST, and the N4D8B08. Share one signal ground: XY-S485 GND, QLST PG, and the N4D8B08 signal ground. The pair is one daisy chain. Do not branch it into a star, and keep it away from the 220 V motor cables.

The XY-S485 board is marked 120 Ω beside the screw terminal. If that resistor is fitted, the controller end is already terminated. Put the other 120 Ω only at the far end of a long cable. Leave it off on a short bench lead.

If neither slave answers, swap A and B at the XY-S485 and test again. If only one slave answers, that slave's A and B are reversed relative to the other device.

## QLST load-cell transmitter

The module is the QLST series transmitter. Factory communication is slave ID 1, 9600, 8 data bits, no parity, 1 stop bit. Leave it there.

The datasheet is in `Knowledge/Datasheets/QLST-load-cell-transmitter-datasheet.pdf`. The register map, calibration steps, and the gaps the manual leaves are in `Knowledge/Components/QLST-load-cell-transmitter.md`.

> The firmware now follows the QLST manual: register 0 is the low word (`SCALE_DECODE_S32_LE_GRAMS`). The known-weight check below confirms it.

### Power and terminals

The terminal table says connect 12–24 V DC to `V+` and `V-`. The specification page says the supply range is 10–28 V DC. Use a supply inside both ranges, 12–24 V DC. Do not power `V+` from an ESP32 pin. The ESP32 pins are 3.3 V.

| Terminal | Connect |
|---|---|
| V+ V- | 12–24 V DC supply |
| A+ | RS485 A |
| B- | RS485 B |
| PG | RS485 signal ground |
| E+ E- | Load-cell excitation |
| S+ S- | Load-cell signal |

The load cell connects only to this module. Do not feed it from another excitation source, and do not share any load-cell wire with a second transmitter. The module's excitation is 5 V DC, 100 mA maximum, for up to six 350 Ω sensors. The signal input is ±39 mV. For a 6-wire cell, parallel each sense lead with the matching excitation lead. The wire colors belong to the cell manufacturer. This manual does not assign them.

`Y0`, `Y1`, `X0`, `X1`, `V0`, and `A0` are unused on this machine. Leave them open. The manual warns that 24 V on an expansion terminal can destroy that circuit.

### Address, baud, and the number the panel reads

Slave ID is register 1000. The allowed range is 1 to 250, and the factory value is 1. Baud, parity, and stop bits are packed in register 1001. A value of 0 is 9600, no parity, 1 stop bit. The hundreds digit is the baud (0 = 9600, 1 = 19200, 2 = 38400), the tens digit is the parity (0 = none, 1 = odd, 2 = even), and the units digit is the stop-bit code (0 = 1 stop bit). A baud or parity change takes effect after the module is powered off and on again. These registers are kept through power loss.

The OLED decimal point and the unit label do not change the Modbus value. Register 1004 is the decimal point, 0 through 5. Register 1005 is the unit: 1 is g. Set the decimal point to 0 and the unit to g. The integer on the OLED is then the integer the ESP32 treats as grams. `25000` on the OLED is `25.00 kg` on the panel.

The real-time net weight is a signed 32-bit value in holding registers 0 and 1, read with function `0x03`, count 2. The lower address holds the low word. The manual's own reply `04 D2 00 00` is the number 1234: register 0 is `0x04D2` and register 1 is `0x0000`.

The firmware decodes that pair with register 0 as the low word (`SCALE_DECODE_S32_LE_GRAMS` in `main/device/profile.c`). After the bus is connected, compare a known weight on the OLED with the kilograms on the panel. Agreement confirms the word order. This check has not been run, so the reading stays unverified on the bench.

The tare is the QLST's own peel, not a firmware offset. It is lost at power-up, so the panel asks for it after every boot. This reverses the earlier rule that the firmware never writes the scale. A long press of KO on the dashboard, while the absolute weight is within the tare tolerance, sends one function `0x06` write to slave 1, register `0x0011`, value `0x0001`. The frame, CRC included, is:

```text
01 06 00 11 00 01 18 0F
```

That write is a single try. A failed peel leaves the machine not tared. It is not an I/O-link fault. The cancel value `0x0002` (`01 06 00 11 00 02 58 0E`) is not sent. If the absolute weight is above the tare tolerance, the firmware sends nothing and the banner says `Empty the scale first`. The default tare tolerance is 50 g. That number is a placeholder and has not been measured. Confirm on the bench that a successful peel reads 0 g and that power-up clears the tare.

### Calibration

Calibrate in grams, with the cell cable dressed the way it will stay. Moving or bending the cable after calibration changes the reading. The menu password leaves the factory as 1111.

On the module buttons:

1. With the pan empty, open the manual calibration menu, select zero calibration, and press SET.
2. Place a known weight. Enter that weight in grams as the calibration value, then press SET.

The same two steps over Modbus, slave 1, are: write 1 to register 18 while the pan is empty, then write the gram value to registers 8 and 9 with the low word at register 8. The module stores the calibration. It reloads it at the next power-up.

Registers 1007 and 1008 are the automatic zero chase. The module recenters zero by itself when the net weight stays under that range. After calibration, an empty bin should sit near zero, and a test weight should stay on the display. If a real load walks back to zero, reduce the auto-zero range from the menu.

The firmware polls registers 0 and 1. It does not write the calibration registers. The only scale write is the peel in the section above.

## N4D8B08

The command sheet calls this the N4D8B08 8-channel RS485 I/O controller. Its factory baud is 9600, 8 data bits, no parity, 1 stop bit. The sheet does not state the module supply voltage. Use the voltage printed on the module. Do not take that supply from an ESP32 GPIO.

The datasheet is in `Knowledge/Datasheets/N4D8B08-datasheet.pdf`. Its specification summary and the gaps it leaves are in `Knowledge/Components/N4D8B08-rs485-io-module.md`. This machine's conflicts and bench checks are in [n4d8b08-reference.md](n4d8b08-reference.md).

### Address

Six DIP switches, A0 through A5, are the slave ID. A0 is the least significant bit. A switch toward the ON mark adds that bit. Set them before applying power.

| Slave ID | Switches toward ON |
|---:|---|
| 1 | A0 |
| 2 | A1 |
| 3 | A0 and A1 |
| 63 (`0x3F`) | A0 through A5 |

This machine uses slave 2, so only A1 is toward ON. A0, A2, A3, A4, and A5 stay away from ON. The examples in the command sheet use slave 1. Those frames will not reach a module set to 2.

### Baud

Register `0x00FE` holds the baud code: 0 = 1200, 1 = 2400, 2 = 4800, 3 = 9600, 4 = 19200. The factory value is 3. Leave it. The new baud is used after the next power-up. Value 5 is a factory reset, not a baud rate. Do not write 5.

### Input-to-output relationship

Register `0x00FD` decides whether an input operates a relay by itself. The factory value is `0x0001`, self-locking. In that mode a press on green or red can change a relay with no command from the ESP32.

The relationship must be `0x0000`, unrelated, before either button is wired. This reverses the earlier rule that the firmware never writes `0x00FD`. The piaya firmware writes close-all and `0x00FD = 0x0000` at init, and that works on its bench, so this firmware does the same. At boot, before any channel is driven, it sends function `0x06` register `0x0000` data `0x0800` (close all), then function `0x06` register `0x00FD` data `0x0000` (unlink). Each of those writes is tried three times. It then reads `0x00FD` back. When the I/O link returns later, it writes the unlink again and reads it back. It does not send close-all again on that recovery. `0x0000` is accepted. Any other read-back faults the machine, turns the outputs off, and blocks green, red, and Start. No channel write is sent until that read-back is `0x0000`. A failed read sends no channel write either. The panel names that fault I/O relay mode. A failed close-all, unlink, or read is an I/O link fault, not this one, and the failed write is not treated as confirmed. Outputs stay off. Clear fault is allowed only after the link is healthy and a read-back is `0x0000`. The firmware does not write the register again while the link stays up. If the read-back is still not `0x0000`, set the register by hand (the frame below), then power-cycle the module or reconnect. The firmware still never writes `0x00FE`. This check is a guard. The hardwired emergency stop and the motor overloads are unchanged.

Manual fallback, if the boot read-back is not `0x0000`. Slave 2, function `0x06`, register `0x00FD`, value `0x0000`. The RTU frame, CRC included, is:

```text
02 06 00 FD 00 00 18 09
```

Read it back with function `0x03`, register `0x00FD`, count 1:

```text
02 03 00 FD 00 01 15 C9
```

A stored value of 0 replies `02 03 02 00 00 FC 44`. After a manual write, remove power, power the module again, and read the register once more. Connect the buttons only after a read-back is still 0.

The other legal values are `0x0001` self-locking, `0x0002` interlocking, and `0x0003` momentary. This machine uses `0x0000` only.

### Green and red

The inputs are NPN. Function `0x03` reads them. `0x0000` is off and `0x0001` is on.

| Button | Input | Register |
|---|---|---|
| Green, start | 1 | `0x0081` |
| Red, stop | 2 | `0x0082` |

Use the input terminal legend printed on the module. A press has to read `0x0001`. The firmware accepts the press after two fresh on polls and does not repeat it while the button is held. A batch starts by itself when the machine is tared, the weight is at or above the target, and the reading is stable. Green is not required. Red stops the automatic cycle and drops the outputs. It does not run the timed door close. During manual, red leaves manual and forces the outputs off. Neither button clears a fault.

The hardware emergency stop stays off this module and off the ESP32.

### Outputs

On this machine the four relay commands are:

| Output | Bit | Register |
|---|---:|---|
| DO1 shredder | 0 | `0x0001` |
| DO2 grinder | 1 | `0x0002` |
| DO3 door forward | 2 | `0x0003` |
| DO4 door reverse | 3 | `0x0004` |

The firmware writes each channel with function `0x06`. Bit 0 is register `0x0001` (shredder), bit 1 is register `0x0002` (grinder), bit 2 is register `0x0003` (door forward), and bit 3 is register `0x0004` (door reverse). A set bit sends data `0x0100` (open). A clear bit sends data `0x0200` (close). Each write is one request and one reply, and each is tried three times. The four-channel image is sent when it changes and about every 500 ms. A failed write is not stored as a known image. The I/O link goes lost, and the machine uses the existing I/O-link fault. The firmware does not send function `0x0F`.

Door forward and door reverse are never both on. Before a direction change the firmware turns both off, then waits the door dead time before the new direction. The default dead time is 500 ms. That number is a placeholder and is marked TBD. It has not been measured. The electrical interlock and any relay ratings are outside this firmware. The door has no position feedback. Travel times are placeholders: door forward 2000 ms, door close and boot homing 4000 ms, manual door 2000 ms.

The command sheet also documents function `0x10` on channel registers `0x0001` through `0x0008`. This firmware sends `0x06` only. The data field is two bytes: the high byte is the command and the low byte is the delay, used only by delay mode.

| Data field | Command |
|---|---|
| `0x0100` | Open |
| `0x0200` | Close |
| `0x0300` | Toggle (self-locking) |
| `0x0400` | Latch |
| `0x0500` | Interlocking |
| `0x0600` | Momentary (fixed 1 s pulse) |
| `0x06NN` | Delay, NN = 0 to 255 s |

Register `0x0000` with data `0x0700` opens all channels. Data `0x0800` closes all of them. A function `0x03` read of a channel register returns `0x0001` for open and `0x0000` for closed.

The command table is from datasheet pages 5 and 6. The example frames there are for slave 1 and their CRCs check out:

```text
channel 1 toggle       01 06 00 01 03 00 D8 FA
channel 1 delay 10 s   01 06 00 01 06 0A 5B AD
open all               01 06 00 00 07 00 8B FA
```

`0x0600` is listed as momentary. Delay with NN = 0 would be the same data value. Unverified which one the module applies. The firmware sends `0x0100` and `0x0200` only. It does not send `0x0F`.

After the ESP32 is the master, open Manual on the panel and turn one output on. The System screen I/O link is the result of these `0x06` writes. The link should read OK. Whether open and close change the relay contact is still a bench measurement. Relays on this module switch the contactor and door-controller inputs. They do not switch 220 V directly.

## Check from the panel

Connect the daisy chain to the XY-S485, power the controller, and open System.

| Line | Expected |
|---|---|
| Scale link | OK, and the kilograms agree with the QLST OLED |
| I/O link | OK |
| Scale slave | 1 |
| I/O slave | 2 |
| Baud | 9600 |
| Last scale | OK |
| Last I/O | OK |

`Scale link Lost` or `I/O link Lost` means that slave did not answer a valid frame. Check power, A/B polarity, the shared ground, the slave ID, and that no second master is still connected.

A scale reading that is stable on the OLED and wrong on the panel is the word-order check in the QLST section. An I/O link that stays lost means a `0x06` write was not accepted. An I/O link that reads OK does not by itself show which contact state open and close produce. That still needs a meter on the bench.
