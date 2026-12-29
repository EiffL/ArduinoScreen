# Programming the board

## Setup

```
arduino-cli core install arduino:avr
arduino-cli compile -b arduino:avr:uno <sketch folder>
```

On Arch Linux, your user must be in the `uucp` group to open the port.

## Reaching the bootloader

**`avrdude` 8.0 never managed to connect**, at 115200 or 57600 baud:

```
Warning: attempt 1 of 10: not in sync: resp=0x00
```

The bootloader itself works. When a script reset the board through the DTR and RTS
lines and then kept calling, the first answer came after about 0.44 s, at 115200
baud only. Waiting 0.40 s before the first call connected at the first try, twice.
Why `avrdude` fails was not established.

The script `tools/read_flash.py` in the
[phd_countdown](https://github.com/EiffL/phd_countdown) repository uses this
timing. It read the whole flash memory twice, with identical results.

The wires near D0, D1 and RESET were off by then. `avrdude` still failed with them
off, and the script was never tried with them on. If the connection stops working
once they are back, suspect them first.

### Uploading: to do

No upload has been tried. The usual upload uses `avrdude`, so expect it to fail the
same way. The reading script would need to be extended to write. A sensible first
test is to write the original program back, then read it again and compare.

- Never write the last 512 bytes (`0x7E00` and up): that is the bootloader.
- Do not reinstall the bootloader. It works, and that usually erases the chip.
- The EEPROM has not been backed up. The original program does not use it.

### Opening the port restarts the program

Opening the serial port resets the board, as on an Uno. Allow for it in any program
on the computer that talks to the device.

## Pitfalls

### Refreshing the display starves everything else

The original refreshes the panels inside a timer interrupt, which blocks all other
interrupts meanwhile. Measured in a simulator:

| | Original program | Reconstruction |
| --- | --- | --- |
| Refreshes per second | 88 | 122 |
| Time blocked per refresh | 8.3 ms | 5.1 ms |
| Speed of `millis()` | 36% of real time | 50% of real time |
| A nominal 10 s delay lasts | about 28 s | about 20 s |
| Commands understood, sent at full speed | 8 of 50 | 1 of 50 |

The simulator's serial port is simplified, so take the last line as a sign of the
problem rather than an exact rate.

For new code, especially if it receives data over USB or Bluetooth:

- Light **one row per interrupt** and return, instead of a full refresh.
- Set bits with direct port access rather than `digitalWrite()`.
- Take the time from the clock chip, not from `millis()`, if blocking remains.

### Memory

RAM is the tight resource, with 2 KB in all. A 16×8 picture with one byte per colour
takes 384 bytes. The reconstruction uses 943 bytes of RAM and 8,340 bytes of flash,
so about 24 KB of flash are free.

## Reusable pieces

From the `phd_countdown` repository:

- **`week_countdown/week_countdown.ino`**: working code for the panels (`setPixel`,
  `setPixelHSV`, `refreshPanels`) and the clock (`readClock`, `writeClock`). Tested
  in a simulator only.
- **A text font**, left in the flash memory by an older sketch: in
  `firmware/original_flash.bin`, offsets `0x3821` to `0x39FB`. It has the 95
  characters from space to `~`, 5 bytes each. Each byte is a column from left to
  right, with the top LED in the highest bit.

That older sketch also contained the command names `plot`, `clear`, `print`,
`put_char`, `add_layer`, `remove_layer`, `move` and `set_cur`. These are the commands
of DFRobot's own example for the panels, so it was probably based on that library.

DFRobot's `rgb_matrix` library
([v0.1](https://dfimg.dfrobot.com/wiki/19375/DFR0202_8-8-led-7-color-matrix_library_v0.1.zip))
is another starting point. It dates from 2012 and has not been downloaded or tried here.

## Sources

- [DFRobot Bluno wiki](https://wiki.dfrobot.com/Bluno_SKU_DFR0267)
- [Bluno wireless programming and AT mode](https://wiki.dfrobot.com/dfr0267/docs/22357)
- [DFRobot 8×8 RGB LED Matrix wiki](https://wiki.dfrobot.com/dfr0202) and
  [its Arduino example](https://wiki.dfrobot.com/dfr0202/docs/19792)
- [Panel schematic, revision 1.2](https://dfimg.dfrobot.com/wiki/19375/DFR0202_8-8-led-7-color-matrix_schematics_v1.2.pdf)
- [Bluno schematic, V1.0](https://dfimg.dfrobot.com/wiki/21787/DFR0267_bluno_schematics_V1.0.pdf) (not reviewed)
