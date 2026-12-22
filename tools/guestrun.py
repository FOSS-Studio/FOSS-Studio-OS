#!/usr/bin/env python3
"""Sobe o pacote no QEMU sem tela, espera o boot e roda comandos no shell do guest, mostrando a saida de cada um.
Serve para olhar dentro do sistema (ps, ls, logs) sem abrir tela.

  python3 tools/guestrun.py [PACOTE.osb] [--espera S] [--timeout S] "comando 1" "comando 2" ...

--espera: segundos depois do shell subir antes do primeiro comando (padrao 30: o launcher e o appsd precisam de tempo).
--timeout: segundos por comando (padrao 30). Saida: 0 ok, 2 uso."""
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import selftest  # noqa: E402


def main(argv):
    pkg = None
    wait = 30
    tmo = 30
    cmds = []
    i = 1
    try:
        while i < len(argv):
            a = argv[i]
            if a in ("-h", "--help"):
                print(__doc__)
                return 0
            if a == "--espera":
                wait = int(argv[i + 1]); i += 2
            elif a == "--timeout":
                tmo = int(argv[i + 1]); i += 2
            elif a.endswith(".osb") and pkg is None:
                pkg = a; i += 1
            else:
                cmds.append(a); i += 1
    except (IndexError, ValueError):
        sys.stderr.write(__doc__)
        return 2
    pkg = pkg or os.path.join(os.environ.get("HOME", "."), "foss.osb")
    boot = os.environ.get("GUESTRUN_CMD")  # so para testes: outro jeito de subir o guest
    if not cmds or (not boot and not os.path.exists(pkg)):
        sys.stderr.write(__doc__)
        return 2
    log = os.path.join(os.environ.get("TMPDIR", "/tmp"), "guestrun.log")
    g = selftest.Guest(boot.split() if boot else [sys.executable, "-B", os.path.join(HERE, "osb.py"), "run", pkg], log)
    try:
        if not g.wait(r"init: shell: iniciado", 0, 240):
            print("o shell nao subiu em 240 s; fim do console:")
            print("\n".join(g.lines_since(max(0, g.mark() - 30))))
            return 1
        time.sleep(wait)
        for n, c in enumerate(cmds):
            at = g.mark()
            tag = "FIM-%d-%d" % (os.getpid(), n)
            g.send("%s; echo %s-$?" % (c, tag))
            r = g.wait(tag + r"-\d+", at, tmo)
            print("$ " + c)
            lines = g.lines_since(at)
            for ln in lines:
                if re.search(tag + r"-\d+\s*$", ln) and "echo" not in ln:
                    break
                if "echo " + tag in ln:  # o eco do proprio comando digitado
                    continue
                print(ln)
            if not r:
                print("(sem fim em %d s)" % tmo)
        return 0
    finally:
        g.stop()


if __name__ == "__main__":
    sys.exit(main(sys.argv))
