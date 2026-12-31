#!/usr/bin/env python3
"""Testes do selftest.py: python3 tools/test_selftest.py. Usam um guest falso (um script que imprime as linhas
do log do dds e do appsd e responde aos comandos do shell), sem QEMU."""
import io
import os
import subprocess
import sys
import tempfile
import textwrap
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import selftest  # noqa: E402

FAKE = textwrap.dedent('''
    import sys, time
    mode = sys.argv[1]
    def out(s):
        print(s, flush=True)
    import os
    data = sys.argv[sys.argv.index("--data") + 1] if "--data" in sys.argv else None
    if data:
        if not os.path.exists(data) or mode == "disco_esquece":
            out("[    1.0] init: disco de dados em branco: formatando /dev/vdb")
            open(data, "w").close()
        out("[    2.0] init: disco de dados montado (/dev/vdb)")
    out("[    9.1] init: spawnd: iniciado (pid 52)")
    if mode != "sem_appsd":
        out("[   10.5] init: appsd: iniciado")
    if mode == "morre_cedo":
        sys.exit(0)
    if mode == "sem_appsd":
        time.sleep(30)
    out("[   13.2] appsd: dds FOREGROUND janela 1")
    out("[   13.2] dds: janela 1 criada (uid 10001)")
    out("[   13.2] dds: janela 1 viva")
    out("[   18.1] dds: janela 1 mostrou um quadro (quadros do dds: 2)")
    sys.stdout.write("/ # "); sys.stdout.flush()
    installed = True
    for line in sys.stdin:
        line = line.strip()
        if line.startswith("echo fica"):
            open(data, "w").write("fica")
            out("prova-rc=0")
        elif line.startswith("echo prova="):
            out("prova=" + ("" if mode == "disco_esquece" else open(data).read()))
        elif line.startswith("appctl open"):
            uid = line.split()[2]
            if uid == "11030" and not installed:
                out("uid 11030: app nao instalado")
                continue
            if mode == "recusa":
                out("uid %s: app nao instalado" % uid)
                continue
            out("uid %s: aberto" % uid)
            if mode == "sem_janela":
                continue
            out("[   20.0] dds: janela 2 criada (uid %s)" % uid)
            out("[   20.0] dds: janela 2 viva")
            out("[   20.1] appsd: dds BACKGROUND janela 1")
            out("[   20.1] appsd: dds FOREGROUND janela 2")
            out("[   21.0] dds: janela 2 mostrou um quadro (quadros do dds: 5)")
        elif line.startswith("instctl install"):
            if mode == "instctl_recusa":
                out("instctl: recusado: o decodificador foi morto")
                out("instctl-rc=1")
                continue
            out("br.foss.instalado 1.0.0 instalado (uid %d)" % (10000 if mode == "uid_de_sistema" else 11030))
            out("instctl-rc=0")
        elif line.startswith("instctl remove"):
            installed = False
            out("br.foss.instalado removido")
            out("instctl-rc=0")
        elif line.startswith("kill"):
            out("[   30.0] dds: janela 2 fechada")
            if mode == "nao_volta":
                continue
            if mode == "ordem_trocada":
                out("[   30.0] dds: janela 1 mostrou um quadro (quadros do dds: 9)")
                out("[   30.0] appsd: dds FOREGROUND janela 1")
                continue
            out("[   30.1] appsd: dds FOREGROUND janela 1")
            out("[   30.9] dds: janela 1 mostrou um quadro (quadros do dds: 9)")
        elif line.startswith("poweroff"):
            sys.exit(0)
''')


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.d = tempfile.mkdtemp()
        cls.fake = os.path.join(cls.d, "fake.py")
        with open(cls.fake, "w") as f:
            f.write(FAKE)

    def go(self, mode, timeout=2, install=None):
        out = io.StringIO()
        g = selftest.Guest([sys.executable, "-u", self.fake, mode], os.path.join(self.d, "log"))
        try:
            n = selftest.run(g, 10010, 10001, timeout, out, install)
        finally:
            g.stop()
        return n, out.getvalue()

    def cli(self, mode, *extra):
        return subprocess.run([sys.executable, os.path.join(HERE, "selftest.py"), "--cmd", "%s -u %s %s" % (sys.executable, self.fake, mode), "--timeout", "2", "--log", os.path.join(self.d, "cli.log")] + list(extra),
                              capture_output=True, text=True, timeout=60)

    def test_tudo_passa(self):
        n, out = self.go("ok")
        self.assertEqual(n, selftest.STEPS, out)
        self.assertNotIn("FALHOU", out)
        self.assertEqual(out.count("PASSA"), selftest.STEPS)

    def test_ordem_trocada_entre_appsd_e_dds_passa(self):
        n, out = self.go("ordem_trocada")
        self.assertEqual(n, selftest.STEPS, out)

    def test_sem_appsd(self):
        n, out = self.go("sem_appsd", timeout=1)
        self.assertEqual(n, 0)
        self.assertIn("FALHOU", out)
        self.assertIn("init: appsd: iniciado", out)

    def test_guest_que_morre_cedo(self):
        n, out = self.go("morre_cedo")
        self.assertEqual(n, 1, out)  # o appsd subiu, o launcher nunca veio
        self.assertIn("faltou", out)

    def test_appctl_recusado(self):
        n, out = self.go("recusa")
        self.assertLess(n, selftest.STEPS)
        self.assertIn("app nao instalado", out)

    def test_app_sem_janela(self):
        n, out = self.go("sem_janela")
        self.assertLess(n, selftest.STEPS)
        self.assertIn("o app abriu uma janela", out)
        self.assertIn("FALHOU", out)

    def test_launcher_nao_volta(self):
        n, out = self.go("nao_volta")
        self.assertEqual(n, selftest.STEPS - 1, out)
        self.assertIn("faltou", out)
        self.assertIn("janela 1 do launcher na frente de novo", out)

    def test_instalacao_passa(self):
        n, out = self.go("ok", install=("/test/demo.app", "br.foss.instalado"))
        self.assertEqual(n, selftest.STEPS + selftest.INSTALL_STEPS, out)
        self.assertIn("instctl install /test/demo.app (uid 11030)", out)
        self.assertNotIn("FALHOU", out)

    def test_instctl_recusa_mostra_o_motivo(self):
        n, out = self.go("instctl_recusa", install=("/test/demo.app", "br.foss.instalado"))
        self.assertEqual(n, selftest.STEPS, out)
        self.assertIn("o decodificador foi morto", out)
        self.assertIn("FALHOU", out)

    def test_instalado_com_uid_de_sistema_falha(self):
        n, out = self.go("uid_de_sistema", install=("/test/demo.app", "br.foss.instalado"))
        self.assertEqual(n, selftest.STEPS, out)
        self.assertIn("app instalado comeca em 11000", out)

    def test_cli_disco_de_dados(self):
        r = self.cli("ok", "--install", "/test/demo.app", "--data")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("10 de 10 etapas passaram", r.stdout)

    def test_cli_disco_que_nao_persiste(self):
        r = self.cli("disco_esquece", "--data")
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertIn("6 de 7 etapas passaram", r.stdout)

    def test_cli_com_install(self):
        r = self.cli("ok", "--install", "/test/demo.app")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("8 de 8 etapas passaram", r.stdout)

    def test_cli_sucesso_e_codigo_de_saida(self):
        r = self.cli("ok")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("5 de 5 etapas passaram", r.stdout)
        self.assertTrue(os.path.getsize(os.path.join(self.d, "cli.log")) > 0)

    def test_cli_falha_mostra_o_fim_do_console(self):
        r = self.cli("nao_volta")
        self.assertEqual(r.returncode, 1)
        self.assertIn("fim do console", r.stdout)
        self.assertIn("dds: janela 2 fechada", r.stdout)

    def test_cli_uso_errado(self):
        r = subprocess.run([sys.executable, os.path.join(HERE, "selftest.py"), "--nao-existe"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)
        r = subprocess.run([sys.executable, os.path.join(HERE, "selftest.py"), "/nao/existe.osb"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)


GUESTSH = textwrap.dedent('''
    import sys
    print("[ 1.0] init: shell: iniciado (pid 5)", flush=True)
    for l in sys.stdin:
        l = l.strip()
        if l.startswith("poweroff"):
            break
        print(l, flush=True)  # eco do comando digitado, como o console de verdade
        if "; echo FIM" in l:
            print("saida de " + l.split(";")[0], flush=True)
            print(l.split("echo ")[1].replace("$?", "0"), flush=True)
''')


class GuestRun(unittest.TestCase):
    def test_mostra_a_saida_de_cada_comando(self):
        d = tempfile.mkdtemp()
        f = os.path.join(d, "g.py")
        with open(f, "w") as fh:
            fh.write(GUESTSH)
        env = dict(os.environ, GUESTRUN_CMD="%s -u %s" % (sys.executable, f), TMPDIR=d)
        r = subprocess.run([sys.executable, os.path.join(HERE, "guestrun.py"), "--espera", "0", "--timeout", "3", "ls -l", "ps"],
                           capture_output=True, text=True, timeout=60, env=env)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(r.stdout.splitlines(), ["$ ls -l", "saida de ls -l", "$ ps", "saida de ps"])

    def test_uso_errado(self):
        r = subprocess.run([sys.executable, os.path.join(HERE, "guestrun.py")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main()
