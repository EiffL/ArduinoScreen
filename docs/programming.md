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

### Uploading

`tools/upload.py` uploads with this timing, then reads everything back to check it. It
refuses to touch the bootloader (`0x7E00` and up), so a failed upload can be repeated.
Stop the background service first, as it may hold the USB port:

```
systemctl --user stop arduino-screen
arduino-cli compile -b arduino:avr:uno --output-dir build firmware/screen
tools/upload.py build/screen.ino.hex
systemctl --user start arduino-screen
```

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

`firmware/screen` does the first two: 119 refreshes per second, and 40 of 40 bursts of
commands at full speed understood in the simulator.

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
