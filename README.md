# ArduinoScreen

Little display powered by an Arduino Bluno: two DFRobot 8×8 RGB LED panels side by
side on a home-made shield, and a real-time clock with a battery.

The device was built as a [PhD countdown](https://github.com/EiffL/phd_countdown)
and is being reused here for a new purpose.

- [docs/hardware.md](docs/hardware.md): the board, LED panels, clock and pins
- [docs/programming.md](docs/programming.md): reading, building, uploading, and
  pitfalls to know before writing new code

## Status

| Part | State |
| --- | --- |
| USB connection | Works |
| Bluetooth chip | Answers commands, firmware V1.8 |
| Main chip and bootloader | Work, with the right timing after a reset |
| Uploading a new program | **Not tried yet** |
| LED panels, clock | Not tested directly; described from the original program |

The board still holds the original countdown. A full copy of its program memory is
in the `phd_countdown` repository, under `firmware/`.
