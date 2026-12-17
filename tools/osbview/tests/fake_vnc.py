#!/usr/bin/env python3
"""Servidor VNC falso para o teste ponta a ponta do osbview: desenha uma tela de cores conhecidas e
grava os eventos do cliente em um arquivo. Uso: fake_vnc.py SOCKET LOG W H"""
import os
import socket
import struct
import sys
import time

path, log, W, H = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])

def pixel(x, y):
    # B, G, R, X: metade esquerda vermelha, direita azul, uma faixa verde no meio
    if W // 2 - 10 <= x < W // 2 + 10:
        return bytes([0, 255, 0, 0])
    return bytes([0, 0, 255, 0]) if x < W // 2 else bytes([255, 0, 0, 0])

def rect(x, y, w, h):
    return struct.pack(">HHHHi", x, y, w, h, 0) + b"".join(
        b"".join(pixel(xx, yy) for xx in range(x, x + w)) for yy in range(y, y + h))

def rd(c, n):
    b = b""
    while len(b) < n:
        d = c.recv(n - len(b))
        if not d:
            raise EOFError
        b += d
    return b

if os.path.exists(path):
    os.unlink(path)
s = socket.socket(socket.AF_UNIX)
s.bind(path)
s.listen(1)
open(log, "w").close()
c, _ = s.accept()
f = open(log, "a", buffering=1)
c.sendall(b"RFB 003.008\n")
assert rd(c, 12) == b"RFB 003.008\n"
c.sendall(bytes([1, 1]))
assert rd(c, 1) == bytes([1])
c.sendall(struct.pack(">I", 0))
assert rd(c, 1) == bytes([1])
name = b"falso"
c.sendall(struct.pack(">HH", W, H) + bytes([32, 24, 0, 1]) + struct.pack(">HHH", 255, 255, 255) + bytes([16, 8, 0, 0, 0, 0]) + struct.pack(">I", len(name)) + name)
sent_full = False
while True:
    try:
        t = rd(c, 1)[0]
    except EOFError:
        f.write("fim\n")
        break
    if t == 0:
        rd(c, 19)
        f.write("pixelformat\n")
    elif t == 2:
        _, n = struct.unpack(">BH", rd(c, 3))
        encs = struct.unpack(">%di" % n, rd(c, 4 * n))
        f.write("encodings %s\n" % list(encs))
    elif t == 3:
        inc, x, y, w, h = struct.unpack(">BHHHH", rd(c, 9))
        f.write("pedido inc=%d %d,%d %dx%d\n" % (inc, x, y, w, h))
        if not inc and not sent_full:
            sent_full = True
            c.sendall(struct.pack(">BBH", 0, 0, 1) + rect(0, 0, W, H))
    elif t == 4:
        down, _, key = struct.unpack(">BHI", rd(c, 7))
        f.write("tecla %d %#x\n" % (down, key))
    elif t == 5:
        m, x, y = struct.unpack(">BHH", rd(c, 5))
        f.write("ponteiro %d %d %d\n" % (m, x, y))
    else:
        f.write("tipo-estranho %d\n" % t)
        break
