#!/usr/bin/python3
"""Debug tool: sliders that set the crab's colour live. Prints the colour when closed.
Needs the background service (host/install.py)."""
import json, os, socket, tkinter as tk

SOCKET = os.path.join(os.environ['XDG_RUNTIME_DIR'], 'arduino-screen.sock')
sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
root = tk.Tk()
root.title('Crab colour')
sliders, code = [], tk.StringVar()


def value():
    return '#' + ''.join(f'{s.get():X}' for s in sliders)


def send(_=None):
    if len(sliders) < 3:
        return
    code.set(value())
    try:
        sock.sendto(json.dumps({'show': value(), 'seconds': 4}).encode(), SOCKET)
    except OSError as e:
        code.set(f'service not running: {e.strerror}')


def repeat():              # the display goes back to normal once this stops
    send()
    root.after(1500, repeat)


for name, colour, start in (('Red', '#c00', 15), ('Green', '#080', 3), ('Blue', '#04c', 0)):
    s = tk.Scale(root, label=name, from_=0, to=15, orient='horizontal', length=420, width=26,
                 fg=colour, font=('sans', 12), command=send)
    s.set(start)
    s.pack(padx=16, pady=4)
    sliders.append(s)
row = tk.Frame(root)
row.pack(pady=6)
for preset in ('F42', 'F31', 'F41', 'F51', 'F62', 'F30', 'F40', 'F50'):
    tk.Button(row, text=preset, command=lambda p=preset: [s.set(int(d, 16)) for s, d in zip(sliders, p)]).pack(side='left')
tk.Label(root, textvariable=code, font=('monospace', 20)).pack(pady=4)
tk.Button(root, text='Use this colour', font=('sans', 12), command=root.quit).pack(pady=(0, 14))
root.protocol('WM_DELETE_WINDOW', lambda: (code.set('cancelled'), root.quit()))
repeat()
root.mainloop()
print('Chosen:', code.get())
