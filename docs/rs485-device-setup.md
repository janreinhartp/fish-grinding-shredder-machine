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

### Calibration

Calibrate in grams, with the cell cable dressed the way it will stay. Moving or bending the cable after calibration changes the reading. The menu password leaves the factory as 1111.

On the module buttons:

1. With the pan empty, open the manual calibration menu, select zero calibration, and press SET.
2. Place a known weight. Enter that weight in grams as the calibration value, then press SET.

The same two steps over Modbus, slave 1, are: write 1 to register 18 while the pan is empty, then write the gram value to registers 8 and 9 with the low word at register 8. The module stores the calibration. It reloads it at the next power-up.

Registers 1007 and 1008 are the automatic zero chase. The module recenters zero by itself when the net weight stays under that range. After calibration, an empty bin should sit near zero, and a test weight should stay on the display. If a real load walks back to zero, reduce the auto-zero range from the menu.

The firmware polls registers 0 and 1 only. It does not write the calibration registers.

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

Set the register to `0x0000`, unrelated, before either button is wired. The firmware never writes `0x00FD` or `0x00FE`. It reads `0x00FD` once after boot, before it trusts the green and red inputs, and again every time the I/O link goes from lost to OK. `0x0000` is accepted. Any other value faults the machine, turns the outputs off, and blocks green, red, and Start. The panel names that fault I/O relay mode. A failed read is an I/O link fault, not this one. Clear fault is allowed only after the link is healthy and a read returns `0x0000`. The firmware does not re-read while the link stays up, so the fix is to correct the module by hand, then power-cycle it or reconnect. This check is a guard. The hardwired emergency stop and the motor overloads are unchanged.

With a single Modbus master, slave 2, function `0x06`, register `0x00FD`, value `0x0000`. The RTU frame, CRC included, is:

```text
02 06 00 FD 00 00 18 09
```

Read it back with function `0x03`, register `0x00FD`, count 1:

```text
02 03 00 FD 00 01 15 C9
```

A stored value of 0 replies `02 03 02 00 00 FC 44`. Remove power, power the module again, and read the register once more. Connect the buttons only after that second read is still 0.

The other legal values are `0x0001` self-locking, `0x0002` interlocking, and `0x0003` momentary. This machine uses `0x0000` only.

### Green and red

The inputs are NPN. Function `0x03` reads them. `0x0000` is off and `0x0001` is on.

| Button | Input | Register |
|---|---|---|
| Green, start | 1 | `0x0081` |
| Red, stop | 2 | `0x0082` |

Use the input terminal legend printed on the module. A press has to read `0x0001`. The firmware accepts the press after two fresh on polls and does not repeat it while the button is held. Green starts a batch only from the dashboard or Auto, and only when the machine is idle, armed, and the weight is ready. Red stops the automatic cycle. During manual, red leaves manual and forces the outputs off. Neither button clears a fault.

The hardware emergency stop stays off this module and off the ESP32.

### Outputs

On this machine the three relay commands are:

| Output | Firmware coil | Command |
|---|---:|---|
| DO1 | 0 | Shredder contactor |
| DO2 | 1 | Grinder contactor |
| DO3 | 2 | Door open |

The firmware writes them with function `0x0F`, starting at coil 0, count 3. It rewrites that image about every 500 ms.

The command sheet documents a different write. Function `0x06` or `0x10` on holding registers `0x0001` through `0x0008` sends a command in the data field: `0x0100` opens a channel, `0x0200` closes it, and other values toggle, latch, pulse, or delay. A function `0x03` read of those registers returns `0x0001` for open and `0x0000` for closed. The sheet does not document coil function `0x0F`.

After the ESP32 is the master, open Manual on the panel and turn one output on. The System screen I/O link is the result of the coil write. The link should read OK, and the matching relay should change. Relays on this module switch the contactor and door-controller inputs. They do not switch 220 V directly.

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

A scale reading that is stable on the OLED and wrong on the panel is the word-order check in the QLST section. An I/O link that stays lost is a coil write the module did not accept. An I/O link that reads OK while the relay stays still is the function-`0x06` command path in the command sheet, which this firmware does not send.
