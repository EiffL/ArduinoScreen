#!/usr/bin/env python3
"""Upload a compiled sketch to the Bluno over USB, then read it back to check it.

avrdude cannot sync with this board: the bootloader only answers about 0.4 s after a
reset. This speaks the same protocol (STK500v1) with the right timing.

    arduino-cli compile -b arduino:avr:uno --output-dir build firmware/screen
    tools/upload.py build/screen.ino.hex
"""
import argparse, fcntl, os, select, struct, sys, termios, time, tty

PAGE, BOOTLOADER = 128, 0x7E00
SIGNATURE = bytes.fromhex('1e950f')          # ATmega328P


class BoardError(Exception):
    pass


class Board:
    def __init__(self, port):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        fcntl.ioctl(self.fd, termios.TIOCEXCL)
        tty.setraw(self.fd)
        a = termios.tcgetattr(self.fd)
        a[2] |= termios.CLOCAL | termios.CREAD
        a[4] = a[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, a)

    def lines(self, on):
        bits = struct.pack('I', termios.TIOCM_DTR | termios.TIOCM_RTS)
        fcntl.ioctl(self.fd, termios.TIOCMBIS if on else termios.TIOCMBIC, bits)

    def command(self, data, answer=0, timeout=1.0):
        out = data + b' '
        while out:
            select.select([], [self.fd], [], 1)
            out = out[os.write(self.fd, out):]
        got, end = b'', time.time() + timeout
        while len(got) < answer + 2 and time.time() < end:
            if select.select([self.fd], [], [], 0.02)[0]:
                got += os.read(self.fd, answer + 2 - len(got))
        if len(got) != answer + 2 or got[0] != 0x14 or got[-1] != 0x10:
            raise BoardError(f'command {data[:4].hex()} got {got[:8].hex() or "no answer"}')
        return got[1:-1]

    def connect(self):
        for delay in (0.40, 0.45, 0.35, 0.50, 0.30, 0.60) * 2:
            self.lines(False)
            time.sleep(0.1)
            termios.tcflush(self.fd, termios.TCIOFLUSH)
            self.lines(True)
            time.sleep(delay)
            try:
                self.command(b'0', timeout=0.25)
                break
            except BoardError:
                time.sleep(0.3)
        else:
            raise BoardError('the bootloader does not answer')
        signature = self.command(b'u', 3)
        if signature != SIGNATURE:
            raise BoardError(f'unexpected chip {signature.hex()}')

    def page(self, address, data=None):
        self.command(b'U' + struct.pack('<H', address // 2))
        size = struct.pack('>H', PAGE) + b'F'
        if data is None:
            return self.command(b't' + size, PAGE)
        self.command(b'd' + size + data)


def read_hex(path):
    memory, base = {}, 0
    for line in open(path):
        raw = bytes.fromhex(line.strip()[1:])
        if sum(raw) & 0xFF:
            raise SystemExit(f'{path}: bad checksum')
        count, address, kind = raw[0], raw[1] << 8 | raw[2], raw[3]
        if kind == 0:
            for i, b in enumerate(raw[4:4 + count]):
                memory[base + address + i] = b
        elif kind == 1:
            break
        elif kind == 2:
            base = (raw[4] << 8 | raw[5]) << 4
        elif kind == 4:
            base = (raw[4] << 8 | raw[5]) << 16
    if not memory or max(memory) >= BOOTLOADER:
        raise SystemExit(f'{path}: empty, or would overwrite the bootloader')
    size = (max(memory) // PAGE + 1) * PAGE
    return bytes(memory.get(i, 0xFF) for i in range(size))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('hex')
    ap.add_argument('--port', default='/dev/ttyACM0')
    args = ap.parse_args()
    image = read_hex(args.hex)
    pages = range(0, len(image), PAGE)
    board = Board(args.port)
    for attempt in range(3):
        try:
            board.connect()
            board.command(b'P')
            for a in pages:
                board.page(a, image[a:a + PAGE])
            back = b''.join(board.page(a) for a in pages)
            if back != image:
                raise BoardError('the board holds something else than what was sent')
            board.command(b'Q')
            print(f'Uploaded and checked {len(image)} bytes.')
            return
        except BoardError as e:
            print(f'Attempt {attempt + 1}: {e}', file=sys.stderr)
    sys.exit('Upload failed. The bootloader is untouched, so it can be tried again.')


if __name__ == '__main__':
    main()
