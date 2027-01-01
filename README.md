# ArduinoScreen

A little desk display that shows what [Claude Code](https://code.claude.com) is doing,
over Bluetooth.

| Display | Meaning |
| --- | --- |
| Orange spark, growing and shrinking | Claude Code is working |
| Crab waving one claw, then the other | It needs your permission or an answer |
| Crab popping up and hopping | It is done |
| Dim crab, with a little scene about once a minute | Idle; only the dimmest scenes after 30 minutes |

With several sessions open, the first of these that applies to any of them is shown, so
the crab only hops once all of them are done.

The hardware is an Arduino-compatible DFRobot Bluno with two 8×8 RGB LED panels side by
side on a home-made shield. It used to be a
[PhD countdown](https://github.com/EiffL/phd_countdown).

## How it works

```
Claude Code --hook--> host/hook.py --> host/screen_service.py --Bluetooth or USB--> board
```

- `host/hook.py` runs at each Claude Code event and passes on the event name, session
  id and tool name. Prompts, commands and file contents are never passed on.
- `host/screen_service.py` runs in the background, combines all sessions, and sends one
  letter to the board. It tries Bluetooth first, then USB, and reconnects by itself.
- `firmware/screen` holds the animations.

## Installing

Needs Linux with systemd and BlueZ, `python-dbus`, and `arduino-cli` with the
`arduino:avr` core. For USB, your user must be in the `uucp` group (Arch) or `dialout`.

```
arduino-cli compile -b arduino:avr:uno --output-dir build firmware/screen
tools/upload.py build/screen.ino.hex
host/install.py
```

The last command adds a user service and hooks to `~/.claude/settings.json`, keeping a
copy in `settings.json.before-screen`. `host/install.py --remove` undoes both.

## Using it

```
host/screen_service.py --test             # show each state
host/screen_service.py --scenes           # play every idle scene once
host/screen_service.py --pattern          # test pattern: F at the top left, then red, green, blue
journalctl --user -u arduino-screen -f    # what the service is doing
```

Brightness goes from 0 to 9 (6 by default): add `--brightness 3` to `ExecStart` in
`~/.config/systemd/user/arduino-screen.service`, then run
`systemctl --user daemon-reload` and `systemctl --user restart arduino-screen`.
Re-running the installer resets this. Lower it if the board resets on USB power.

## Known limits

- After you grant a permission, the crab keeps waving until that command finishes:
  Claude Code has no event for the moment you answer.
- If a terminal is killed while Claude Code works, its spark can stay for up to an hour.
- The Bluetooth link has no password: anyone in range could connect to the board and
  change the animation.

## Tests

```
python3 test/test_sessions.py                 # which state is shown when
cd test && npm install && npm test            # the compiled firmware, in a simulator
```

`simulator/index.html` previews animations in a browser, including ones not in the firmware.
`simulator/crab.html` adjusts the crab's shape and timing there; it does not change the board.
`simulator/animations.html` shows the crab's idle scenes, and ideas that are not in the firmware.

## More

- [docs/hardware.md](docs/hardware.md): the board, LED panels, clock and pins
- [docs/programming.md](docs/programming.md): uploading, and pitfalls to know
