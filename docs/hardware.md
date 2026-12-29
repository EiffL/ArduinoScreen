# Hardware

How each fact was established:

- **Measured**: the device itself answered.
- **DFRobot, Schematic**: from the maker's wiki or the panel schematic, revision 1.2.
- **From code**: deduced from the original program, by disassembling it and
  running it in a simulator. Not checked against the wiring.
- **Unknown**: still to be checked on the device.

## Overview

```
 USB / Bluetooth LE
        |
   Bluno (ATmega328P)
        |-- SPI: D11 data, D13 clock, D8 latch --> panel --> panel (two 8x8 RGB)
        '-- I2C: A4 SDA, A5 SCL -----------------> real-time clock (0x68)
```

## Board

| Property | Value | Source |
| --- | --- | --- |
| Model | DFRobot Bluno V1.8 (SKU DFR0267) | Read off the board |
| USB identity | `2341:0043`, seen as an Arduino Uno R3 | Measured |
| Linux port | `/dev/ttyACM0`, group `uucp` on Arch | Measured |
| Main chip | ATmega328P, signature `1e950f` | Measured |
| Memory | 32 KB flash, 2 KB RAM, 1 KB EEPROM | Datasheet |
| Clock speed | 16 MHz | From code |
| Bootloader | Answers at 115200 baud, not at 57600 | Measured |
| Bluetooth chip | TI CC2540 | DFRobot |
| Power | USB, or 7-12 V external | DFRobot |

### Bluetooth chip

It shares the serial port with USB. Settings read from the device:

| Command | Answer |
| --- | --- |
| `AT+VERSION=?` | `V1.8` |
| `AT+ROLE=?` | `ROLE_PERIPHERAL` |
| `AT+SETTING=?` | `UNKNOWN` |
| `AT+BLUNODEBUG=?` | `ON` |
| `AT+USBDEBUG=?` | `ON` |
| `AT+UART=?` | `115200,8,N,1` |

To enter command mode, send `+++` **without** a line ending at 115200 baud; it
answers `Enter AT Mode`. End each command with CR LF, and leave with `AT+EXIT`.

The board advertises itself as **Calenduino**. Its serial port is the characteristic
`dfb1` of the service `dfb0`: bytes written there reach the main chip as if they came
from USB. While a Bluetooth connection is open, USB cannot be used to talk to the main
chip.

The board has a small switch. On versions before V1.7, an AT/NORM switch selected
command mode; from V1.8 the typed commands replace it, and a
[forum post](https://www.dfrobot.com/forum/topic/3161) says it no longer has any
effect. The label on this board's switch was not checked.

## LED panels

Two **DFRobot 8×8 RGB LED Matrix V1.2** panels (SKU DFR0202, discontinued), side by
side, used as one 16-column × 8-row display. They sit on a home-made shield, so there
is no published schematic for the shield itself, but there is
[one for the panels](https://dfimg.dfrobot.com/wiki/19375/DFR0202_8-8-led-7-color-matrix_schematics_v1.2.pdf).

| Property | Value | Source |
| --- | --- | --- |
| Size | 60 × 60 mm each | DFRobot |
| Supply | 5 V, 300 mA maximum each | DFRobot |
| Chaining | Up to 3 × 3 panels | DFRobot |
| Row driver | 74HC595 shift register + UDN2981 | Schematic |
| Colour drivers | 3 × TLC5916, one each for red, green, blue | Schematic |

| Signal | Pin | Source |
| --- | --- | --- |
| Data (MOSI) | D11 | From code, same as DFRobot's example |
| Clock (SCK) | D13 | From code, same as DFRobot's example |
| Latch | D8 | From code, same as DFRobot's example |

D10 (SS) is set as an output by the SPI library, and D12 (MISO) is taken over as
its input. The panels use neither.

Input header of a panel (JP5):

| | | | |
| --- | --- | --- | --- |
| 1 | Clock | 2 | 5 V in |
| 3 | Latch | 4 | 5 V in |
| 5 | Data | 6 | Ground |

### Power

Two panels can draw up to 600 mA by DFRobot's figure, more than the 500 mA of a
standard USB 2.0 port. Limit the number of LEDs lit or their brightness on USB
power, or use an external supply. How the shield feeds the panels was not checked.

### Protocol

Each panel holds four 8-bit registers: one for the row and one per colour. Side by
side, the colours are chained, while both row registers listen to the same data line:

```
data --+--> row, panel 0 --> red --> green --> blue --> red --> green --> blue
       |                     (------ panel 0 -----)     (------ panel 1 -----)
       '--> row, panel 1
```

So one row byte serves both panels. This is how the schematic reads, and it matches
the original program, which sends 7 bytes per row and not 8.

The first bytes sent travel furthest, hence the order below. It was deduced from the
original program, and the schematic confirms it. The panels do not store a picture: the
program must keep redrawing them, one row at a time.

SPI settings: 8 MHz, most significant bit first, mode 0. For each row:

1. Set the latch low.
2. Send the second panel, "panel 1" (columns 8-15): blue, green, red. One byte each.
3. Send the first panel, "panel 0" (columns 0-7): blue, green, red.
4. Send the row byte, `1 << row`.
5. Set the latch high.

In a colour byte, bit `i` is column `i` of that panel, and 1 means lit. Sending 7
zero bytes turns everything off.

```cpp
// Light one row. r, g, b: one byte per panel.
void showRow(uint8_t row, const uint8_t r[2], const uint8_t g[2], const uint8_t b[2]) {
  digitalWrite(8, LOW);
  for (int8_t p = 1; p >= 0; p--) {
    SPI.transfer(b[p]);
    SPI.transfer(g[p]);
    SPI.transfer(r[p]);
  }
  SPI.transfer(1 << row);
  digitalWrite(8, HIGH);
}
```

### Orientation

The panels are mounted upside down in the case: row 0 is at the bottom. The firmware
turns the picture by 180° (`ROTATED`).

### Colours

Each LED is only on or off, which gives 7 colours besides black. The
original program made shades by scanning the display 10 times per refresh and
lighting each colour for 0 to 7 of these scans, so it used 8 levels per colour and at
most 70% of the scans.

### Unknown

- Current actually drawn.

## Real-time clock

| Property | Value | Source |
| --- | --- | --- |
| Type | Small separate board with a DS1307 or compatible chip | Owner, from code |
| Bus | I2C, address `0x68`, SDA A4, SCL A5 | From code |
| Year range | 2000-2099, stored as two digits | From code |

Registers used, in BCD (each half-byte is one decimal digit):

| Register | Content |
| --- | --- |
| 0 | Seconds; bit 7 set means the clock is stopped |
| 1 | Minutes |
| 2 | Hours, 24-hour mode |
| 3 | Day of the week |
| 4 | Day |
| 5 | Month |
| 6 | Year |
| 7 | Square-wave output, set to 0 (off) |

A DS3231 has the same address and time registers, so the program alone cannot tell
them apart. Its register 7 belongs to an alarm instead: check the chip's marking
before using registers 7 and above.

### Unknown

- Whether the clock still works, and what time it holds.
- The state of its backup battery (it has one). After more than 11 years it is probably empty.

The original program sets the clock to 8 October 2014, 9:15:01 whenever it reports
a year before 2014.

## Pins

| Pins | Use |
| --- | --- |
| D0, D1 | Serial, shared by USB and Bluetooth |
| D8 | Panel latch |
| D10-D13 | SPI |
| A4, A5 | I2C |
| D2-D7, D9, A0-A3 | Not used by the original program |

"Not used by the program" does not mean that nothing is connected. Wires were
also removed from the D0 / D1 / RESET area while trying to reach the board; what
they were for was not recorded.
