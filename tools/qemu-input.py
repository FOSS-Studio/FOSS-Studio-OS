#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
"""Toque e tecla de fora para o QEMU de tools/run-shot.sh, pelo socket QMP (virtio-tablet e
virtio-keyboard). Em outro terminal, com o QEMU rodando:

  python3 tools/qemu-input.py tap 640 400
  python3 tools/qemu-input.py swipe 100 100 900 600
  python3 tools/qemu-input.py key a        # tecla pelo nome do QEMU (a, esc, ret, shift...)

As coordenadas sao pixels da tela (padrao 1280x800: --size LxA para outra). O socket e
$TMPDIR/qemu-qmp.sock (ou o de --sock)."""
import argparse
import json
import os
import socket
import sys
import time

AXIS_MAX = 0x7FFF  # faixa do QMP para eixos absolutos


def qmp(path):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(path)
    f = s.makefile("rw")
    json.loads(f.readline())  # saudacao
    send(f, "qmp_capabilities")
    return s, f


def send(f, cmd, **args):
    f.write(json.dumps({"execute": cmd, "arguments": args} if args else {"execute": cmd}) + "\n")
    f.flush()
    while True:  # ignora eventos assincronos ate a resposta
        r = json.loads(f.readline())
        if "event" in r:
            continue
        if "error" in r:
            sys.exit("qemu: " + r["error"]["desc"])
        return r


def pos_events(x, y, size):
    w, h = size
    return [
        {"type": "abs", "data": {"axis": "x", "value": min(AXIS_MAX, x * AXIS_MAX // max(1, w - 1))}},
        {"type": "abs", "data": {"axis": "y", "value": min(AXIS_MAX, y * AXIS_MAX // max(1, h - 1))}},
    ]


def button(down):
    return {"type": "btn", "data": {"down": down, "button": "left"}}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--sock", default=os.path.join(os.environ.get("TMPDIR", "/tmp"), "qemu-qmp.sock"))
    p.add_argument("--size", default="1280x800")
    p.add_argument("--steps", type=int, default=20, help="passos do swipe")
    p.add_argument("cmd", choices=["tap", "swipe", "key"])
    p.add_argument("args", nargs="+")
    a = p.parse_args()
    try:
        size = tuple(int(v) for v in a.size.lower().split("x"))
        assert len(size) == 2 and min(size) > 0
    except (ValueError, AssertionError):
        sys.exit("--size deve ser LARGURAxALTURA")
    s, f = qmp(a.sock)

    def ev(events):
        send(f, "input-send-event", events=events)

    if a.cmd == "key":
        if len(a.args) != 1:
            sys.exit("uso: key NOME")
        k = {"type": "qcode", "data": a.args[0]}
        ev([{"type": "key", "data": {"down": True, "key": k}}])
        time.sleep(0.05)
        ev([{"type": "key", "data": {"down": False, "key": k}}])
    elif a.cmd == "tap":
        if len(a.args) != 2:
            sys.exit("uso: tap X Y")
        x, y = int(a.args[0]), int(a.args[1])
        ev(pos_events(x, y, size))
        time.sleep(0.05)
        ev([button(True)])
        time.sleep(0.12)
        ev([button(False)])
    else:
        if len(a.args) != 4:
            sys.exit("uso: swipe X0 Y0 X1 Y1")
        x0, y0, x1, y1 = (int(v) for v in a.args)
        ev(pos_events(x0, y0, size))
        time.sleep(0.05)
        ev([button(True)])
        for i in range(1, a.steps + 1):
            time.sleep(0.03)
            ev(pos_events(x0 + (x1 - x0) * i // a.steps, y0 + (y1 - y0) * i // a.steps, size))
        time.sleep(0.05)
        ev([button(False)])
    s.close()


main()
