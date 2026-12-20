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
    out("[    9.1] init: spawnd: iniciado (pid 52)")
    if mode != "sem_appsd":
        out("[   10.5] appsd: abrindo o launcher")
    if mode == "morre_cedo":
        sys.exit(0)
    if mode == "sem_appsd":
        time.sleep(30)
    out("[   13.2] appsd: dds FOREGROUND janela 1")
    out("[   13.2] dds: janela 1 criada (uid 10001)")
    out("[   13.2] dds: janela 1 viva")
    out("[   18.1] dds: janela 1 mostrou um quadro (quadros do dds: 2)")
    sys.stdout.write("/ # "); sys.stdout.flush()
    for line in sys.stdin:
        line = line.strip()
        if line.startswith("appctl open"):
            uid = line.split()[2]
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

    def go(self, mode, timeout=2):
        out = io.StringIO()
        g = selftest.Guest([sys.executable, "-u", self.fake, mode], os.path.join(self.d, "log"))
        try:
            n = selftest.run(g, 10010, 10001, timeout, out)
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
        self.assertIn("appsd: abrindo o launcher", out)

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


if __name__ == "__main__":
    unittest.main()
