"""Connections to the display: Bluetooth LE (through BlueZ) and USB serial."""
import fcntl, os, select, termios, time, tty


class LinkError(Exception):
    pass


class Usb:
    name = 'USB'

    def __init__(self, port='/dev/ttyACM0'):
        self.port, self.fd = port, None

    def open(self):
        try:
            self.fd = os.open(self.port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            fcntl.ioctl(self.fd, termios.TIOCEXCL)
            tty.setraw(self.fd)
            a = termios.tcgetattr(self.fd)
            a[2] = (a[2] | termios.CLOCAL | termios.CREAD) & ~termios.HUPCL
            a[4] = a[5] = termios.B115200
            termios.tcsetattr(self.fd, termios.TCSANOW, a)
        except (OSError, termios.error) as e:
            self.close()
            raise LinkError(str(e))
        time.sleep(2)                      # opening the port restarts the board

    def send(self, data):
        try:
            os.write(self.fd, data)
        except OSError as e:
            raise LinkError(str(e))

    def ask(self):
        termios.tcflush(self.fd, termios.TCIFLUSH)
        self.send(b'?')
        got, end = b'', time.time() + 1
        while time.time() < end and b'\n' not in got:
            if select.select([self.fd], [], [], 0.1)[0]:
                got += os.read(self.fd, 200)
        return got.decode(errors='replace').strip()

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None


class Bluetooth:
    """Finds the board by the Bluno's own service, dfb0; dfb1 is its serial port."""
    name = 'Bluetooth'
    SERVICE = '0000dfb0-0000-1000-8000-00805f9b34fb'
    SERIAL = '0000dfb1-0000-1000-8000-00805f9b34fb'

    def __init__(self, address=None):
        self.address, self.device, self.serial = address, None, None

    def objects(self):
        return self.dbus.Interface(self.bus.get_object('org.bluez', '/'),
                                   'org.freedesktop.DBus.ObjectManager').GetManagedObjects()

    def interface(self, path, name):
        return self.dbus.Interface(self.bus.get_object('org.bluez', path), 'org.bluez.' + name)

    def find(self):
        for path, i in self.objects().items():
            d = i.get('org.bluez.Device1')
            if d and (d['Address'] == self.address if self.address else self.SERVICE in d.get('UUIDs', [])):
                return path

    def open(self):
        try:
            import dbus
        except ImportError:
            raise LinkError('the python-dbus package is missing')
        self.dbus = dbus
        try:
            self.bus = dbus.SystemBus(private=True)
            path = self.find()
            if not path:
                adapter = next((p for p, i in self.objects().items() if 'org.bluez.Adapter1' in i), None)
                if not adapter:
                    raise LinkError('no Bluetooth adapter')
                scan = self.interface(adapter, 'Adapter1')
                scan.SetDiscoveryFilter({'Transport': 'le'})
                scan.StartDiscovery()
                end = time.time() + 12
                while not path and time.time() < end:
                    time.sleep(0.5)
                    path = self.find()
                scan.StopDiscovery()
            if not path:
                raise LinkError('no Bluno in range')
            self.device = path
            for attempt in range(5):       # the first attempts often fail for no reason
                try:
                    self.interface(path, 'Device1').Connect(timeout=30)
                    break
                except dbus.DBusException:
                    if attempt == 4:
                        raise
                    time.sleep(1.5)
            end = time.time() + 15
            while time.time() < end:
                objects = self.objects()
                if objects.get(path, {}).get('org.bluez.Device1', {}).get('ServicesResolved'):
                    for p, i in objects.items():
                        c = i.get('org.bluez.GattCharacteristic1')
                        if c and p.startswith(path + '/') and c['UUID'] == self.SERIAL:
                            self.serial = self.interface(p, 'GattCharacteristic1')
                            return
                time.sleep(0.3)
            raise LinkError('the board did not list its serial service')
        except dbus.DBusException as e:
            self.close()
            raise LinkError(e.get_dbus_message() or e.get_dbus_name())
        except LinkError:
            self.close()
            raise

    def send(self, data):
        try:
            self.serial.WriteValue(self.dbus.Array(data, signature='y'),
                                   self.dbus.Dictionary({'type': 'command'}, signature='sv'), timeout=10)
        except self.dbus.DBusException as e:
            raise LinkError(e.get_dbus_message() or e.get_dbus_name())

    def close(self):
        try:
            if self.device:
                self.interface(self.device, 'Device1').Disconnect(timeout=5)
        except Exception:
            pass
        try:
            self.bus.close()
        except Exception:
            pass
        self.device = self.serial = None
