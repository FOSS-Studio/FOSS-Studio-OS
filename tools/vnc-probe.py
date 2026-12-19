#!/usr/bin/env python3
"""Sonda do VNC do QEMU (tools/osb.py run --vnc): conecta no socket, pede a tela inteira uma vez e diz
quantos pixels nao sao pretos. Serve para separar "o guest nao desenhou" de "o osbview nao mostrou".

  vnc-probe.py CAMINHO_DO_SOCKET [--ppm ARQ.ppm]
"""
import socket
import struct
import sys


def rd(s, n):
    b = b""
    while len(b) < n:
        c = s.recv(n - len(b))
        if not c:
            raise SystemExit("o servidor fechou a conexao")
        b += c
    return b


def main(argv):
    if len(argv) < 2 or argv[1].startswith("-"):
        raise SystemExit(__doc__)
    ppm = argv[argv.index("--ppm") + 1] if "--ppm" in argv else None
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(30)
    s.connect(argv[1])
    ver = rd(s, 12)
    print("versao:", ver.strip().decode("ascii", "replace"))
    s.sendall(b"RFB 003.008\n")
    n = rd(s, 1)[0]
    if n == 0:
        raise SystemExit("recusou: " + rd(s, struct.unpack(">I", rd(s, 4))[0]).decode("utf-8", "replace"))
    types = list(rd(s, n))
    print("seguranca:", types)
    if 1 not in types:
        raise SystemExit("sem o tipo 'nenhuma'")
    s.sendall(bytes([1]))
    if struct.unpack(">I", rd(s, 4))[0] != 0:
        raise SystemExit("seguranca falhou")
    s.sendall(bytes([1]))  # ClientInit: compartilhado
    w, h = struct.unpack(">HH", rd(s, 4))
    pf = rd(s, 16)
    nl = struct.unpack(">I", rd(s, 4))[0]
    name = rd(s, nl).decode("utf-8", "replace")
    print("tela %dx%d, nome %r" % (w, h, name))
    # 32 bits, profundidade 24, little endian, true color, R=16 G=8 B=0 (xRGB)
    s.sendall(bytes([0, 0, 0, 0]) + struct.pack(">BBBBHHHBBB", 32, 24, 0, 1, 255, 255, 255, 16, 8, 0) + bytes(3))
    s.sendall(struct.pack(">BBH", 2, 0, 1) + struct.pack(">i", 0))
    s.sendall(struct.pack(">BBHHHH", 3, 0, 0, 0, w, h))  # tela inteira, nao incremental
    data = bytearray(w * h * 4)
    got = 0
    while got < w * h:
        t = rd(s, 1)[0]
        if t != 0:
            raise SystemExit("mensagem inesperada do servidor: %d" % t)
        rd(s, 1)
        nr = struct.unpack(">H", rd(s, 2))[0]
        for _ in range(nr):
            x, y, rw, rh, enc = struct.unpack(">HHHHi", rd(s, 12))
            if enc != 0:
                raise SystemExit("codificacao %d (so Raw)" % enc)
            px = rd(s, rw * rh * 4)
            for row in range(rh):
                o = ((y + row) * w + x) * 4
                data[o:o + rw * 4] = px[row * rw * 4:(row + 1) * rw * 4]
            got += rw * rh
    nonblack = sum(1 for i in range(0, len(data), 4) if data[i] | data[i + 1] | data[i + 2])
    print("pixels nao pretos: %d de %d" % (nonblack, w * h))
    if ppm:
        with open(ppm, "wb") as f:
            f.write(b"P6\n%d %d\n255\n" % (w, h))
            f.write(b"".join(bytes((data[i + 2], data[i + 1], data[i])) for i in range(0, len(data), 4)))
        print("gravado", ppm)


if __name__ == "__main__":
    main(sys.argv)
