#!/usr/bin/python3
"""Background program: listens to the Claude Code hooks and drives the display.

    screen_service.py [--link auto|bluetooth|usb] [--brightness 0-9]

"auto" tries Bluetooth, then USB. Commands to a running service:
    screen_service.py --test      show each state for a few seconds
    screen_service.py --pattern   show the test pattern for 20 seconds
    screen_service.py --scenes    play every idle scene once
"""
import argparse, json, os, signal, socket, sys, threading, time

from links import Bluetooth, LinkError, Usb
from sessions import Sessions

SOCKET = os.path.join(os.environ.get('XDG_RUNTIME_DIR', '/tmp'), 'arduino-screen.sock')
REPEAT = 5           # seconds between reminders, so the display knows we are alive
RETRY = 15
# In the order of the firmware
SCENES = ('Wink', 'Look around', 'Stroll', 'Snooze', 'Bubbles', 'Stretch', 'Butterfly', 'Snowfall',
          'Umbrella', 'Tide', 'Fishing', 'Tea', 'Music', 'Little friend', 'Starry night')


class Display(threading.Thread):
    """Owns the connection, so that slow Bluetooth never delays the hooks."""

    def __init__(self, links, brightness):
        super().__init__(daemon=True)
        self.links, self.brightness = links, brightness
        self.state, self.changed, self.stopping = 'I', threading.Event(), False

    def show(self, state):
        if state != self.state:
            print(f'Showing {state}', flush=True)
            self.state = state
            self.changed.set()

    def run(self):
        said = None
        while not self.stopping:
            lost = False
            for link in self.links:
                try:
                    link.open()
                    lost = True
                    print(f'Connected over {link.name}', flush=True)
                    said = None
                    link.send(str(self.brightness).encode())
                    while not self.stopping:
                        self.changed.clear()
                        link.send(self.state.encode())
                        self.changed.wait(REPEAT)
                    link.send(b'I')
                    time.sleep(0.2)
                except LinkError as e:
                    if said != str(e):
                        print(f'{link.name}: {e}', flush=True)
                        said = str(e)
                finally:
                    link.close()
                if self.stopping:
                    return
                if lost:           # it worked until now: start again with the first link
                    break
            time.sleep(2 if lost else RETRY)


def test():
    s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    for event, pause in (('UserPromptSubmit', 5), ('PermissionRequest', 5), ('Stop', 7), ('SessionEnd', 0)):
        print(event)
        s.sendto(json.dumps({'session': 'test', 'event': event}).encode(), SOCKET)
        time.sleep(pause)


def pattern():
    s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    s.sendto(json.dumps({'show': 'T', 'seconds': 20}).encode(), SOCKET)


def scenes():
    s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    for letter, name in zip('abcdefghijklmno', SCENES):
        print(name)
        s.sendto(json.dumps({'show': 'S' + letter, 'seconds': 10}).encode(), SOCKET)
        time.sleep(8)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--link', choices=['auto', 'bluetooth', 'usb'], default='auto')
    ap.add_argument('--address', help='Bluetooth address, if there are several boards')
    ap.add_argument('--port', default='/dev/ttyACM0')
    ap.add_argument('--brightness', type=int, choices=range(10), default=6)
    ap.add_argument('--test', action='store_true')
    ap.add_argument('--pattern', action='store_true')
    ap.add_argument('--scenes', action='store_true')
    args = ap.parse_args()
    if args.test:
        return test()
    if args.pattern:
        return pattern()
    if args.scenes:
        return scenes()

    links = [Bluetooth(args.address)] if args.link != 'usb' else []
    if args.link != 'bluetooth':
        links.append(Usb(args.port))
    signal.signal(signal.SIGTERM, lambda *_: sys.exit())
    if os.path.exists(SOCKET):
        os.unlink(SOCKET)
    inbox = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    inbox.bind(SOCKET)
    os.chmod(SOCKET, 0o600)
    inbox.settimeout(1)
    display, sessions = Display(links, args.brightness), Sessions()
    display.start()
    override, until = None, 0
    try:
        while True:
            try:
                m = json.loads(inbox.recv(4096))
                if 'show' in m:
                    override, until = str(m['show'])[:4], time.time() + float(m['seconds'])
                else:
                    sessions.event(m['session'], m['event'], m.get('tool'), m.get('agent', False))
            except TimeoutError:
                pass
            except (ValueError, KeyError, TypeError, AttributeError, IndexError) as e:
                print(f'Ignored a bad message: {e!r}', flush=True)
            display.show(override if time.time() < until else sessions.display())
    except KeyboardInterrupt:
        pass
    finally:
        display.stopping = True
        display.changed.set()
        display.join(8)
        os.unlink(SOCKET)


if __name__ == '__main__':
    main()
