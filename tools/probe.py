"""Probe interface A only. No programming commands."""
import argparse
import time
import usb.core
import usb.util

RESET = '4b05ff'
SHIFT = '4b0382'
READ = '390300ffffffff'
CASES = {
    'sync': ['aa', '87'],
    'gpio-no-flush': ['81'],
    'gpio': ['81', '87'],
    'gpio-combined': ['8187'],
    'original': [RESET + SHIFT + READ + '87'],
    'split': [RESET, SHIFT, READ, '87'],
    'read-dr': [RESET, SHIFT, '28030087'],
    'read-dr-no-flush': [RESET, SHIFT, '280300'],
    'read-dr-split': [RESET, SHIFT, '280300', '87'],
}


def probe(dev, name, commands, mode=0x200, purge=False):
    def control(request, value):
        dev.ctrl_transfer(0x40, request, value, 1, b'', timeout=500)

    def send(hexdata):
        data = bytes.fromhex(hexdata)
        if dev.write(2, data, timeout=500) != len(data):
            raise IOError('short USB write')
        time.sleep(0.001)

    for request, value in [(0, 0), (11, 0), (0, 1), (0, 2), (9, 5), (11, mode)]:
        control(request, value)
    time.sleep(0.05)
    if purge:
        control(0, 1)
        control(0, 2)
    if not name.startswith('sync'):
        send('860500')
        send('80080b')
        send('82080b')
    five = name.startswith('clock')
    if five:
        if name == 'clock-purge':
            control(0, 1)
            control(0, 2)
        send('860500')
    gpio = name.startswith('gpio')
    expected = 2 if name.startswith('sync') else 1 if gpio else 4
    if five:
        expected = 5
    status = 0
    result = bytearray()
    try:
        for command in commands:
            send(command)
        packet = usb.util.find_descriptor(dev.get_active_configuration()[(0, 0)],
                                          bEndpointAddress=0x81).wMaxPacketSize
        deadline = time.monotonic() + 0.5
        while len(result) < expected and time.monotonic() < deadline:
            try:
                data = dev.read(0x81, packet, timeout=50)
                status += len(data) == 2
                result.extend(data[2:])
            except usb.core.USBTimeoutError:
                continue
        if name.startswith('sync') and result:
            return 'FA AA OK' if result == bytes.fromhex('faaa') else f'unexpected {result.hex()}'
        if gpio and len(result) == 1:
            return f'GPIO 0x{result[0]:02x}'
        if len(result) != expected:
            return f'{len(result)} payload bytes {result.hex()} ({status} status-only packets)'
        code = int.from_bytes(result[:4], 'little')
        match = code & 0x0fffffff == 0x81b
        return f'IDCODE 0x{code:08x} ' + ('GW2A-18' if match else 'unexpected')
    finally:
        if commands[0].startswith(RESET):
            send(RESET)


def check_init(dev):
    # Compare post-mode FIFO purge and the direction mask independently.
    for mode, purge in [(0x2fb, True), (0x2fb, False), (0x20b, False), (0x200, True), (0x200, False)]:
        print(f'[init] mode=0x{mode:04x} purge={purge}', flush=True)
        for name, commands in [('sync-alone', ['aa']), ('gpio', CASES['gpio']),
                               ('split', CASES['split'])]:
            try:
                result = probe(dev, name, commands, mode, purge)
            except usb.core.USBError as exc:
                print(f'  {name} USB error {exc}', flush=True)
                break
            print(f'  {name} {result}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--init', action='store_true', help='compare interface A initialization sequences')
    parser.add_argument('--clock', action='store_true', help='compare 5-byte IDCODE scans after clock changes')
    args = parser.parse_args()
    dev = usb.core.find(idVendor=0x0403, idProduct=0x6010,
                        custom_match=lambda d: d.serial_number == '2023081413')
    if dev is None:
        raise SystemExit('FT2232 2023081413 unavailable')
    detached = dev.is_kernel_driver_active(0)
    if detached:
        dev.detach_kernel_driver(0)
    try:
        usb.util.claim_interface(dev, 0)
        try:
            if args.clock:
                # TAP stays on IDCODE. Replay the same bytes without selecting SPI.
                for name in ('clock-no-purge', 'clock-purge', 'clock-no-purge'):
                    print(name, probe(dev, name, [RESET, SHIFT, '390400f900000000', '87']), flush=True)
                return
            if args.init:
                return check_init(dev)
            for name, commands in CASES.items():
                print(f'[probe] {name} ', end='', flush=True)
                print(probe(dev, name, commands), flush=True)
        finally:
            try:
                dev.ctrl_transfer(0x40, 11, 0, 1, b'', timeout=500)
            finally:
                usb.util.release_interface(dev, 0)
    finally:
        if detached:
            dev.attach_kernel_driver(0)
        usb.util.dispose_resources(dev)


if __name__ == '__main__':
    try:
        main()
    except (usb.core.NoBackendError, usb.core.USBError) as exc:
        raise SystemExit(f'{exc}. Check libusb and access to /dev/bus/usb.')
