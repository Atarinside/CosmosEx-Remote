#!/usr/bin/env python3
# Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
"""Checks a running CosmosEx Remote, on a real Atari or in an emulator.

    python3 check.py <address> [pictures] [speed] [connections] [reboot]

Without a list, everything runs except reboot. Leave the mouse alone meanwhile.
  pictures     the same screen, in every encoding and colour format, must give the same picture
  speed        time needed to receive the whole screen
  connections  connections in a row, sudden losses, a second client taking over
  reboot       Ctrl+Alt+Del: THIS REBOOTS THE ATARI. Time until it can be reached again
"""
import random
import socket
import statistics
import struct
import sys
import time

import numpy as np

from vnc_client import FORMATS, HEXTILE, RAW, ZRLE, Client

ENCODINGS = {'ZRLE': (ZRLE, HEXTILE, RAW), 'Hextile': (HEXTILE, RAW), 'Raw': (RAW,)}
failures = 0


def report(ok, text):
    global failures
    failures += not ok
    print(' ', 'ok    ' if ok else 'FAILED', text, flush=True)


def grab(host, fmt, encodings):
    client = Client(host, fmt=fmt, encodings=encodings)
    client.picture()
    picture = client.rgb().astype(int)
    client.close()
    time.sleep(0.3)
    return picture


def pictures(host):
    print('Pictures')
    reference = grab(host, 'rgb888', ENCODINGS['Raw'])
    for name, encodings in ENCODINGS.items():
        for fmt in FORMATS:
            for _ in range(4):  # the clock of the desktop or a blinking cursor may change the screen: try again
                picture = grab(host, fmt, encodings)
                tolerance = {'rgb222': 45, 'rgb565': 9}.get(fmt, 0)  # fewer bits per colour
                wrong = int((np.abs(picture - reference).max(axis=2) > tolerance).sum())
                if not wrong:
                    break
                reference = grab(host, 'rgb888', ENCODINGS['Raw'])
            report(not wrong, '%-8s %-8s %d wrong pixels' % (name, fmt, wrong))


def speed(host):
    print('Speed (median of 7)')
    for name, fmt in (('ZRLE', 'palette'), ('ZRLE', 'rgb888'), ('Hextile', 'palette'), ('Hextile', 'rgb888')):
        times = []
        for _ in range(7):
            client = Client(host, fmt=fmt, encodings=ENCODINGS[name])
            client.run(0.8)
            before, start = client.received, time.time()
            client.picture()
            times.append(time.time() - start)
            size = client.received - before
            client.close()
            time.sleep(0.5)
        print('  %-8s %-8s %4.0f ms, %d bytes' % (name, fmt, statistics.median(times) * 1000, size), flush=True)


def connections(host):
    print('Connections')

    def clean():
        client = Client(host, fmt=random.choice(list(FORMATS)))
        client.picture()
        client.close()

    def sudden_loss():
        client = Client(host, fmt='rgb888')
        client.request(0)
        time.sleep(random.random() / 2)
        client.sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))  # reset, no goodbye
        client.close()

    def takeover():
        first = Client(host)
        first.picture()
        second = Client(host, port=5901)
        second.picture()
        second.close()
        first.close()

    for name, test, count in (('in a row', clean, 15), ('sudden losses', sudden_loss, 12), ('after the losses', clean, 3),
                              ('second client on port 5901', takeover, 6), ('after that', clean, 3)):
        good = 0
        for _ in range(count):
            time.sleep(0.2)
            try:
                test()
                good += 1
            except (OSError, EOFError) as error:
                print('   ', type(error).__name__, error)
                time.sleep(1)
        report(good == count, '%s: %d of %d' % (name, good, count))


def reboot(host):
    print('Reboot')
    control, alt, delete = 0xFFE3, 0xFFE9, 0xFFFF
    client = Client(host)
    client.run(1)
    for modifiers in ((control,), (alt,), ()):  # none of these may reboot
        for key in (*modifiers, delete):
            client.key(key, 1)
        for key in (delete, *modifiers):
            client.key(key, 0)
    try:
        client.run(3)
        report(True, 'Ctrl+Del, Alt+Del and Del alone: session still open')
    except (OSError, EOFError):
        report(False, 'Ctrl+Del, Alt+Del or Del alone: session lost')
        return
    start = time.time()
    try:
        for key in (control, alt, delete):
            client.key(key, 1)
        client.run(12)
        report(False, 'Ctrl+Alt+Del: nothing happened')
        return
    except (OSError, EOFError):
        report(True, 'Ctrl+Alt+Del: session closed after %.1f s' % (time.time() - start))
    while time.time() - start < 180:
        try:
            Client(host, timeout=5).close()
            report(True, 'reachable again after %.0f s' % (time.time() - start))
            return
        except (OSError, EOFError):
            time.sleep(1)
    report(False, 'not reachable after 3 minutes')


if __name__ == '__main__':
    TESTS = {'pictures': pictures, 'speed': speed, 'connections': connections, 'reboot': reboot}
    if len(sys.argv) < 2 or any(name not in TESTS for name in sys.argv[2:]):
        sys.exit(__doc__)
    address = sys.argv[1]
    probe = Client(address)
    print('%s: %s, %dx%d' % (address, probe.name, probe.w, probe.h))
    probe.close()
    for test_name in sys.argv[2:] or ['pictures', 'speed', 'connections']:
        time.sleep(1)  # connecting again right after closing may be refused
        TESTS[test_name](address)
    print('%d failure(s)' % failures)
    sys.exit(failures > 0)
