# Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
"""Small VNC client used by the tests: strict decoder for Raw, Hextile and ZRLE, no display.

It stops with an error on anything unexpected, where an ordinary viewer might carry on.
Needs numpy, and Pillow to save pictures.
"""
import socket
import struct
import time
import zlib

import numpy as np

RAW, HEXTILE, ZRLE = 0, 5, 16
# colour formats: name -> (bits per pixel, depth, red/green/blue maximum, red/green/blue shift); None = palette
FORMATS = {
    'palette': None,
    'rgb222': (8, 6, (3, 3, 3), (4, 2, 0)),
    'rgb565': (16, 16, (31, 63, 31), (11, 5, 0)),
    'rgb888': (32, 24, (255, 255, 255), (16, 8, 0)),
}


class Client:
    def __init__(self, host, port=5900, fmt='palette', encodings=(ZRLE, HEXTILE, RAW), timeout=15):
        self.sock = socket.create_connection((host, port), timeout)
        self.timeout = timeout
        self.received = 0
        self.inflate = zlib.decompressobj()  # one zlib stream for the whole session
        self.receive(12)
        self.sock.sendall(b'RFB 003.008\n')
        types = self.receive(self.receive(1)[0])
        if 1 not in types:
            raise SystemExit('This server asks for a password: remove CEREMOTE.INF to run the tests')
        self.sock.sendall(b'\1')
        self.receive(4)
        self.sock.sendall(b'\1')
        self.w, self.h = struct.unpack('>HH', self.receive(4))
        self.receive(16)
        self.name = self.receive(struct.unpack('>I', self.receive(4))[0]).decode('latin-1')
        self.palette = np.zeros((256, 3), np.uint8)
        self.set_format(fmt)
        self.sock.sendall(struct.pack('>BxH', 2, len(encodings)) + b''.join(struct.pack('>i', e) for e in encodings))

    def close(self):
        self.sock.close()

    def receive(self, n):
        data = bytearray()
        while len(data) < n:
            chunk = self.sock.recv(n - len(data))
            if not chunk:
                raise EOFError('closed by the server')
            data += chunk
        self.received += n
        return bytes(data)

    # ---- messages sent
    def set_format(self, name):
        self.fmt = FORMATS[name]
        self.size = 1
        if self.fmt:
            bpp, depth, maxima, shifts = self.fmt
            self.size = bpp // 8
            self.sock.sendall(struct.pack('>B3xBBBBHHHBBB3x', 0, bpp, depth, 0, 1, *maxima, *shifts))
        self.frame = np.zeros((self.h, self.w, self.size), np.uint8)

    def request(self, incremental):
        self.sock.sendall(struct.pack('>BBHHHH', 3, incremental, 0, 0, self.w, self.h))

    def key(self, keysym, down):
        self.sock.sendall(struct.pack('>BBxxI', 4, down, keysym))

    def pointer(self, x, y, buttons=0):
        self.sock.sendall(struct.pack('>BBHH', 5, buttons, x, y))

    # ---- messages received
    def message(self):
        """Reads one message. Returns the number of pixels updated, 0 for a palette message."""
        kind = self.receive(1)[0]
        if kind == 1:
            first, count = struct.unpack('>xHH', self.receive(5))
            colours = np.frombuffer(self.receive(6 * count), '>u2').reshape(count, 3)
            self.palette[first:first + count] = colours >> 8
            return 0
        assert kind == 0, 'unknown message %d' % kind
        area = 0
        for _ in range(struct.unpack('>xH', self.receive(3))[0]):
            x, y, w, h, encoding = struct.unpack('>HHHHi', self.receive(12))
            assert w and h and x + w <= self.w and y + h <= self.h, 'rectangle outside the screen'
            area += w * h
            {RAW: self.raw, HEXTILE: self.hextile, ZRLE: self.zrle}[encoding](x, y, w, h)
        return area

    def raw(self, x, y, w, h):
        self.frame[y:y + h, x:x + w] = np.frombuffer(self.receive(w * h * self.size), np.uint8).reshape(h, w, self.size)

    def hextile(self, x, y, w, h):
        def pixel():
            return np.frombuffer(self.receive(self.size), np.uint8)

        background = foreground = None
        for ty in range(y, y + h, 16):
            for tx in range(x, x + w, 16):
                flags = self.receive(1)[0]
                if flags & 1:
                    self.raw(tx, ty, 16, 16)
                    background = foreground = None
                    continue
                if flags & 2:
                    background = pixel()
                if flags & 4:
                    foreground = pixel()
                assert background is not None, 'background never sent'
                self.frame[ty:ty + 16, tx:tx + 16] = background
                if flags & 8:
                    for _ in range(self.receive(1)[0]):
                        colour = pixel() if flags & 16 else foreground
                        assert colour is not None, 'foreground never sent'
                        xy, wh = self.receive(2)
                        rx, ry, rw, rh = tx + (xy >> 4), ty + (xy & 15), (wh >> 4) + 1, (wh & 15) + 1
                        self.frame[ry:ry + rh, rx:rx + rw] = colour

    def zrle(self, x, y, w, h):
        data = self.inflate.decompress(self.receive(struct.unpack('>I', self.receive(4))[0]))
        compact = 3 if self.size == 4 else self.size  # CPIXEL
        pos = 0

        def pixels(count):
            nonlocal pos
            p = np.frombuffer(data[pos:pos + count * compact], np.uint8).reshape(count, compact)
            pos += count * compact
            return np.hstack([p, np.zeros((count, self.size - compact), np.uint8)])

        for ty in range(y, y + h, 64):
            for tx in range(x, x + w, 64):
                tw, th = min(64, x + w - tx), min(64, y + h - ty)
                colours = data[pos]
                pos += 1
                assert 1 <= colours <= 16, 'tile type %d is never sent by this server' % colours
                palette = pixels(colours)
                if colours == 1:
                    self.frame[ty:ty + th, tx:tx + tw] = palette[0]
                    continue
                bits = 1 if colours == 2 else 2 if colours <= 4 else 4
                line = (tw * bits + 7) // 8
                packed = np.frombuffer(data[pos:pos + line * th], np.uint8).reshape(th, line)
                pos += line * th
                index = np.unpackbits(packed, axis=1)[:, :tw * bits].reshape(th, tw, bits).astype(int)
                index = sum(index[:, :, k] << (bits - 1 - k) for k in range(bits))
                self.frame[ty:ty + th, tx:tx + tw] = palette[index]
        assert pos == len(data), '%d bytes left over' % (len(data) - pos)

    # ---- higher level
    def picture(self):
        """Asks for the whole screen and waits until it is complete."""
        self.request(0)
        area = 0
        while area < self.w * self.h:
            pixels = self.message()
            area += pixels
            if pixels and area < self.w * self.h:
                self.request(1)

    def run(self, seconds):
        """Keeps asking for updates for a while, as a viewer does."""
        end = time.time() + seconds
        self.request(1)
        self.sock.settimeout(0.3)
        while time.time() < end:
            try:
                if self.message():
                    self.request(1)
            except socket.timeout:
                pass
        self.sock.settimeout(self.timeout)

    def rgb(self):
        """Current picture as an array of 8-bit red, green, blue."""
        if not self.fmt:
            return self.palette[self.frame[:, :, 0]]
        value = sum(self.frame[:, :, k].astype(int) << (8 * k) for k in range(self.size))
        _, _, maxima, shifts = self.fmt
        return np.dstack([(value >> s & m) * 255 // m for m, s in zip(maxima, shifts)]).astype(np.uint8)

    def save(self, name):
        from PIL import Image
        Image.fromarray(self.rgb()).save(name)
