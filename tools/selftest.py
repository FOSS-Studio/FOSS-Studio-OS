#!/usr/bin/env python3
"""Autoteste do sistema dentro do QEMU: sobe o pacote, abre um app de demonstracao, fecha e confere, so pelo
console, que cada etapa aconteceu. Sem tela, sem toque, sem olhar nada: imprime PASSA ou FALHOU por etapa.

  python3 tools/selftest.py [PACOTE.osb] [--timeout S] [--log ARQ] [--app UID] [--launcher UID]
                            [--install /CAMINHO/NO/GUEST.app [--id ID]]
                            [--data]        (liga um disco de dados novo e confere que ele sobrevive a reiniciar)
                            [--cmd "COMANDO"]   (outro jeito de subir o guest: para testes)

O que confere (as linhas vem do log do dds e do appsd, o mesmo que aparece no console):
  1. o appsd subiu;  2. o launcher abriu sozinho, criou a janela e mostrou o primeiro quadro;
  3. `appctl open UID` abre o app, que cria a janela, vai para a frente e mostra um quadro;
  4. o app fecha (kill) e o launcher volta para a frente e mostra um quadro de novo.
Com --install CAMINHO (um .app dentro do guest) confere tambem o installd, mais 3 etapas:
  5. `instctl install` instala e devolve o uid;  6. o app instalado abre, aparece e fecha;
  7. `instctl remove ID` remove e o appsd passa a recusar o uid.
Com --data, mais 2 etapas: o disco em branco e formatado e montado; num segundo boot ele so e montado e o
arquivo gravado no primeiro continua la.
O pacote precisa ter o app de demonstracao (rootfs com WITH_DEMO_APPS=1). Veja docs/emulador.md.
Saida: 0 = tudo passou; 1 = alguma etapa falhou (mostra o fim do console); 2 = uso.
"""
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
STEPS = 5  # etapas que `run` anuncia quando tudo passa (sem --install)
INSTALL_STEPS = 3  # etapas a mais com --install: instalar, abrir o app instalado, remover
DATA_STEPS = 2
USER_UID = 11000  # primeiro uid de app da pessoa (kFirstUserUid em sdk/app/lib/registry.h)


class Guest:
    """O guest como um processo cujo stdout e o console. Guarda as linhas e deixa esperar por padroes."""

    def __init__(self, cmd, log_path=None):
        self.p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0)
        self.lines = []
        self.cv = threading.Condition()
        self.t0 = time.time()
        self.log = open(log_path, "w", encoding="utf-8", errors="replace") if log_path else None
        self.closed = False
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        buf = b""
        while True:
            try:
                chunk = self.p.stdout.read(1)  # sem buffer: o prompt "/ #" nao termina em \n
            except (OSError, ValueError):
                break
            if not chunk:
                break
            if chunk in (b"\n", b"\r"):
                self._push(buf)
                buf = b""
            else:
                buf += chunk
        self._push(buf)
        with self.cv:
            self.closed = True
            self.cv.notify_all()

    def _push(self, raw):
        text = raw.decode("utf-8", "replace").rstrip()
        if not text:
            return
        with self.cv:
            self.lines.append(text)
            if self.log:
                self.log.write("%7.1f %s\n" % (time.time() - self.t0, text))
                self.log.flush()
            self.cv.notify_all()

    def mark(self):
        with self.cv:
            return len(self.lines)

    def lines_since(self, start):
        with self.cv:
            return list(self.lines[start:])

    def send(self, text):
        try:
            self.p.stdin.write(text.encode() + b"\n")
            self.p.stdin.flush()
        except OSError:
            pass

    def find(self, pattern, start):
        rx = re.compile(pattern)
        for i in range(start, len(self.lines)):
            m = rx.search(self.lines[i])
            if m:
                return i, m
        return None

    def wait(self, pattern, start, timeout):
        """Espera uma linha que case, a partir da linha `start`. Devolve (indice, match) ou None."""
        end = time.time() + timeout
        with self.cv:
            while True:
                r = self.find(pattern, start)
                if r:
                    return r
                left = end - time.time()
                if left <= 0 or self.closed:
                    return self.find(pattern, start)
                self.cv.wait(min(left, 1.0))

    def stop(self):
        if self.p.poll() is None:
            self.send("poweroff -f")
            try:
                self.p.wait(5)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait()
        for f in (self.p.stdin, self.p.stdout):
            try:
                f.close()
            except OSError:
                pass
        if self.log:
            self.log.close()


def run(guest, app_uid, launcher_uid, timeout, out, install=None):
    """Roda as etapas. Devolve quantas passaram (STEPS se tudo passou). Cada etapa e um grupo de padroes que pode chegar em qualquer
    ordem (o appsd e o dds escrevem em momentos proximos e a ordem entre eles varia)."""
    results = []

    def say(ok, name, detail=""):
        out.write("%s [%6.1f s] %s%s\n" % ("PASSA " if ok else "FALHOU", time.time() - guest.t0, name, (" (" + detail + ")") if detail else ""))
        out.flush()
        results.append(ok)
        return ok

    def group(name, patterns, start):
        """Todos os padroes (cada um e (rotulo, regex)) em qualquer ordem. Devolve o indice seguinte ou None."""
        last = start
        miss = []
        for label, rx in patterns:
            r = guest.wait(rx, start, timeout)
            if r:
                last = max(last, r[0] + 1)
            else:
                miss.append(label)
        if miss:
            say(False, name, "faltou: " + ", ".join(miss))
            return None
        say(True, name)
        return last

    # 1. o appsd subiu
    pos = group("o appsd subiu", [("init: appsd: iniciado", r"init: appsd: iniciado")], 0)
    if pos is None:
        return sum(results)

    # 2. o launcher abriu sozinho
    r = guest.wait(r"dds: janela (\d+) criada \(uid %d\)" % launcher_uid, pos, timeout)
    if not r:
        say(False, "o launcher abriu sozinho", "faltou: janela do launcher (uid %d) criada" % launcher_uid)
        return sum(results)
    lw = r[1].group(1)
    pos = group("o launcher abriu sozinho e mostrou o primeiro quadro",
                [("janela %s do launcher na frente" % lw, r"appsd: dds FOREGROUND janela %s\b" % lw),
                 ("primeiro quadro da janela %s" % lw, r"dds: janela %s mostrou um quadro" % lw)], pos)
    if pos is None:
        return sum(results)

    # 3. abrir o app
    at = guest.mark()
    guest.send("appctl open %d" % app_uid)
    r = guest.wait(r"uid %d: (.*)" % app_uid, at, timeout)
    if not r or "aberto" not in r[1].group(1):
        say(False, "appctl open %d" % app_uid, "resposta: " + (r[1].group(1) if r else "nenhuma"))
        return sum(results)
    say(True, "appctl open %d" % app_uid)
    r = guest.wait(r"dds: janela (\d+) criada \(uid %d\)" % app_uid, at, timeout)
    if not r:
        say(False, "o app abriu uma janela", "faltou: janela do uid %d criada" % app_uid)
        return sum(results)
    aw = r[1].group(1)
    pos = group("o app foi para a frente e mostrou um quadro",
                [("janela %s do app na frente" % aw, r"appsd: dds FOREGROUND janela %s\b" % aw),
                 ("quadro da janela %s" % aw, r"dds: janela %s mostrou um quadro" % aw)], at)
    if pos is None:
        return sum(results)

    # 4. fechar o app: o launcher volta
    at = guest.mark()
    guest.send("kill $(ps | grep ' %d ' | grep -v grep | cut -c1-5)" % app_uid)
    pos = group("o app fechou e o launcher voltou para a frente com um quadro novo",
                [("janela %s do app fechada" % aw, r"dds: janela %s fechada" % aw),
                 ("janela %s do launcher na frente de novo" % lw, r"appsd: dds FOREGROUND janela %s\b" % lw),
                 ("quadro novo da janela %s" % lw, r"dds: janela %s mostrou um quadro" % lw)], at)
    if pos is None or not install:
        return sum(results)

    # 5. o installd instala um pacote de verdade (instctl, como root no console)
    path, app_id = install
    at = guest.mark()
    guest.send("instctl install %s; echo instctl-rc=$?" % path)
    r = guest.wait(r"instctl-rc=(\d+)", at, timeout)
    shown = " / ".join(guest.lines_since(at)[-4:])
    if not r or r[1].group(1) != "0":
        say(False, "instctl install " + path, "saida: " + (shown or "nenhuma"))
        return sum(results)
    m = None
    for line in guest.lines_since(at):
        m = re.search(r"instalado \(uid (\d+)", line) or m
    if not m:
        say(False, "instctl install " + path, "sem o uid na saida: " + shown)
        return sum(results)
    new_uid = int(m.group(1))
    if new_uid < USER_UID:  # uid de app do sistema: installd velho na imagem
        say(False, "instctl install " + path, "uid %d, mas app instalado comeca em %d" % (new_uid, USER_UID))
        return sum(results)
    say(True, "instctl install %s (uid %d)" % (path, new_uid))

    # 6. o app instalado abre, aparece e fecha
    at = guest.mark()
    guest.send("appctl open %d" % new_uid)
    r = guest.wait(r"uid %d: (.*)" % new_uid, at, timeout)
    if not r or "aberto" not in r[1].group(1):
        say(False, "appctl open %d (app instalado)" % new_uid, "resposta: " + (r[1].group(1) if r else "nenhuma"))
        return sum(results)
    r = guest.wait(r"dds: janela (\d+) criada \(uid %d\)" % new_uid, at, timeout)
    if not r:
        say(False, "o app instalado abriu uma janela", "faltou: janela do uid %d criada" % new_uid)
        return sum(results)
    nw = r[1].group(1)
    pos = group("o app instalado foi para a frente e mostrou um quadro",
                [("janela %s na frente" % nw, r"appsd: dds FOREGROUND janela %s\b" % nw),
                 ("quadro da janela %s" % nw, r"dds: janela %s mostrou um quadro" % nw)], at)
    if pos is None:
        return sum(results)
    at = guest.mark()
    guest.send("kill $(ps | grep ' %d ' | grep -v grep | cut -c1-5)" % new_uid)
    guest.wait(r"dds: janela %s fechada" % nw, at, timeout)

    # 7. remover: o installd apaga e o appsd passa a recusar
    at = guest.mark()
    guest.send("instctl remove %s; echo instctl-rc=$?" % app_id)
    r = guest.wait(r"instctl-rc=(\d+)", at, timeout)
    if not r or r[1].group(1) != "0":
        say(False, "instctl remove " + app_id, "saida: " + (" / ".join(guest.lines_since(at)[-4:]) or "nenhuma"))
        return sum(results)
    at = guest.mark()
    guest.send("appctl open %d" % new_uid)
    r = guest.wait(r"uid %d: (.*)" % new_uid, at, timeout)
    if not r or "nao instalado" not in r[1].group(1):
        say(False, "depois de remover, appctl open %d recusa" % new_uid, "resposta: " + (r[1].group(1) if r else "nenhuma"))
        return sum(results)
    say(True, "instctl remove %s; o appsd recusa o uid %d" % (app_id, new_uid))
    return sum(results)


def data_first_boot(guest, timeout, out):
    """Depois das etapas: o disco novo foi formatado e montado; grava o arquivo que o segundo boot le."""
    ok = bool(guest.wait(r"init: disco de dados em branco", 0, timeout) and guest.wait(r"init: disco de dados montado", 0, timeout))
    if ok:
        at = guest.mark()
        guest.send("echo fica > /data/prova && sync; echo prova-rc=$?")
        r = guest.wait(r"prova-rc=(\d+)", at, timeout)
        ok = bool(r and r[1].group(1) == "0")
    out.write("%s [%6.1f s] disco de dados em branco formatado e montado\n" % ("PASSA " if ok else "FALHOU", time.time() - guest.t0))
    return int(ok)


def data_second_boot(guest, timeout, out):
    ok = bool(guest.wait(r"init: disco de dados montado", 0, timeout) and guest.wait(r"init: appsd: iniciado", 0, timeout))
    if ok:
        at = guest.mark()
        guest.send("echo prova=$(cat /data/prova)")
        ok = bool(guest.wait(r"prova=fica", at, timeout)) and not guest.find(r"init: disco de dados em branco", 0)
    out.write("%s [%6.1f s] depois de reiniciar, o disco so e montado e o arquivo continua\n" % ("PASSA " if ok else "FALHOU", time.time() - guest.t0))
    return int(ok)


def main(argv):
    pkg = None
    timeout = 240
    log = None
    app_uid, launcher_uid = 10010, 10001
    cmd = None
    install = None
    app_id = "br.foss.instalado"
    data = False
    i = 1
    try:
        while i < len(argv):
            a = argv[i]
            if a in ("-h", "--help"):
                print(__doc__)
                return 0
            if a == "--timeout":
                timeout = int(argv[i + 1]); i += 2
            elif a == "--log":
                log = argv[i + 1]; i += 2
            elif a == "--app":
                app_uid = int(argv[i + 1]); i += 2
            elif a == "--launcher":
                launcher_uid = int(argv[i + 1]); i += 2
            elif a == "--install":
                install = argv[i + 1]; i += 2
            elif a == "--data":
                data = True; i += 1
            elif a == "--id":
                app_id = argv[i + 1]; i += 2
            elif a == "--cmd":
                cmd = shlex.split(argv[i + 1]); i += 2
            elif a.startswith("-"):
                raise ValueError(a)
            else:
                pkg = a; i += 1
    except (IndexError, ValueError):
        sys.stderr.write(__doc__)
        return 2
    if cmd is None:
        pkg = pkg or os.path.join(os.environ.get("HOME", "."), "foss.osb")
        if not os.path.exists(pkg):
            sys.stderr.write("selftest: nao achei o pacote %s (rode tools/dev.sh build)\n" % pkg)
            return 2
        cmd = [sys.executable, "-B", os.path.join(HERE, "osb.py"), "run", pkg]
    log = log or os.path.join(os.environ.get("TMPDIR", "/tmp"), "selftest.log")
    tmp = tempfile.mkdtemp(prefix="selftest-data-") if data else None
    if tmp:
        cmd = cmd + ["--data", os.path.join(tmp, "data.qcow2")]
    g = Guest(cmd, log)
    try:
        total = STEPS + (INSTALL_STEPS if install else 0) + (DATA_STEPS if data else 0)
        passed = run(g, app_uid, launcher_uid, timeout, sys.stdout, (install, app_id) if install else None)
        if data:
            passed += data_first_boot(g, timeout, sys.stdout)
            if passed == total - 1:
                g.stop()
                g = Guest(cmd, log + ".2")
                passed += data_second_boot(g, timeout, sys.stdout)
                log += ".2"
        ok = passed == total
        if not ok:
            sys.stdout.write("\n--- fim do console (log completo em %s) ---\n" % log)
            with g.cv:
                tail = g.lines[-30:]
            sys.stdout.write("\n".join(tail) + "\n")
        sys.stdout.write("\nselftest: %d de %d etapas passaram em %.0f s\n" % (passed, total, time.time() - g.t0))
        return 0 if ok else 1
    finally:
        g.stop()
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
