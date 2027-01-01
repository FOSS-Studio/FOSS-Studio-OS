#!/usr/bin/env python3
"""O Java do app e o tools/osb.py leem o mesmo pacote e o mesmo aparelho, e montam a mesma linha do QEMU."""
import gzip
import hashlib
import io
import os
import shlex
import subprocess
import sys
import tarfile
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, "..", "..", "..", "tools")
sys.path.insert(0, TOOLS)
import osb  # noqa: E402

CLASSES = sys.argv[1]
OK = BAD = 0


def check(cond, what):
    global OK, BAD
    if cond:
        OK += 1
    else:
        BAD += 1
        print("FALHOU: " + what)


def java(*args, env=None):
    return subprocess.run(["java", "-cp", CLASSES, "Cli"] + [str(a) for a in args], capture_output=True, text=True, env=env)


def rewrite(src, dst, edit, fmt=tarfile.PAX_FORMAT):
    with tarfile.open(src, "r:gz") as t:
        items = [(ti, t.extractfile(ti).read()) for ti in t.getmembers()]
    with tarfile.open(dst, "w:gz", format=fmt) as t:
        for ti, data in edit(items):
            ti.size = len(data) if ti.isreg() else 0
            t.addfile(ti, io.BytesIO(data) if ti.isreg() else None)


def extra(name, data=b"x", kind=tarfile.REGTYPE, link=""):
    ti = tarfile.TarInfo(name)
    ti.type = kind
    ti.linkname = link
    return ti, data


with tempfile.TemporaryDirectory() as d:
    d = os.path.realpath(d)
    out = os.path.join(d, "output")
    os.mkdir(out)
    for name, byte, size in (("Image", b"K", 3000), ("ramdisk.img", b"I", 2048), ("rootfs.img", b"R", 500000)):
        with open(os.path.join(out, name), "wb") as f:
            f.write(byte * size)
    pkg = os.path.join(d, "a.osb")
    osb.pack(out, pkg)

    py_dir, manifest = osb.unpack(pkg, os.path.join(d, "py"))
    r = java("unpack", pkg, os.path.join(d, "java"), 1 << 20)
    check(r.returncode == 0, "java abre o pacote do osb.py: " + r.stderr)
    j_dir = r.stdout.strip()
    check(os.path.basename(j_dir) == os.path.basename(py_dir), "mesma chave")
    for name in osb.FILES:
        with open(os.path.join(j_dir, name), "rb") as a, open(os.path.join(py_dir, name), "rb") as b:
            check(a.read() == b.read(), "mesmo conteudo: " + name)
    check(java("unpack", pkg, os.path.join(d, "java"), 1 << 20).returncode == 0, "abrir de novo")
    check(java("unpack", pkg, os.path.join(d, "small"), 1000).returncode == 3, "limite de espaco")

    hostile = {
        "arquivo a mais": lambda it: it + [extra("evil")],
        "caminho para fora": lambda it: it + [extra("../evil")],
        "link no lugar do disco": lambda it: [x for x in it if x[0].name != "rootfs.img"] + [extra("rootfs.img", b"", tarfile.SYMTYPE, "/etc/passwd")],
        "arquivo repetido": lambda it: it + [it[1]],
        "falta arquivo": lambda it: it[:-1],
        "disco trocado": lambda it: [(ti, data + b"!" if ti.name == "rootfs.img" else data) for ti, data in it],
        "manifesto grande": lambda it: [(ti, data + b" " * 70000 if ti.name == "os.json" else data) for ti, data in it],
    }
    for what, edit in hostile.items():
        bad = os.path.join(d, "bad.osb")
        rewrite(pkg, bad, edit)
        root = os.path.join(d, "hostile")
        r = java("unpack", bad, root, 1 << 20)
        check(r.returncode == 3, "recusa: %s (%d %s)" % (what, r.returncode, r.stderr[:200]))
        check(not os.path.isdir(root) or os.listdir(root) == [], "nao sobra nada: " + what)
    check(not os.path.exists(os.path.join(d, "evil")), "nada escrito fora")
    with open(pkg, "rb") as f:
        whole = f.read()
    for what, data in (("cortado", whole[:-20]), ("nao e gzip", b"nada" * 100), ("tar vazio", gzip.compress(b""))):
        with open(os.path.join(d, "bad.osb"), "wb") as f:
            f.write(data)
        r = java("unpack", os.path.join(d, "bad.osb"), os.path.join(d, "hostile"), 1 << 20)
        check(r.returncode != 0, "recusa: " + what)
    for fmt in (tarfile.USTAR_FORMAT, tarfile.GNU_FORMAT):
        rewrite(pkg, os.path.join(d, "f.osb"), lambda it: it, fmt)
        check(java("unpack", os.path.join(d, "f.osb"), os.path.join(d, "fmt"), 1 << 20).returncode == 0, "formato tar %d" % fmt)

    # o osb.py nao guarda o os.json nem precisa; o app guarda para reabrir o sistema
    with tarfile.open(pkg, "r:gz") as t, open(os.path.join(py_dir, osb.MANIFEST), "wb") as f:
        f.write(t.extractfile(osb.MANIFEST).read())

    env = dict(os.environ, OSB_HOME=os.path.join(d, "home"), TMPDIR=d)
    devices = os.path.join(d, "home", "devices")
    cases = (("padrao", 0, 0, 0), ("pequeno", 480, 800, 1024), ("largo", 1280, 800, 0))
    for name, w, h, ram in cases:
        check(java("new", devices, name, os.path.basename(py_dir), w, h, ram).returncode == 0, "java cria " + name)
        vnc = os.path.join(d, "osb-%d" % os.getuid(), "vnc.sock")
        qmp = os.path.join(d, "qemu-qmp.sock")
        p = subprocess.run([sys.executable, "-B", os.path.join(TOOLS, "osb.py"), "run", pkg, "--device", name, "--cache",
                            os.path.join(d, "py"), "--shot", "--vnc", "--dry-run"], capture_output=True, text=True, env=env)
        check(p.returncode == 0, "osb.py le o aparelho do app: " + p.stderr)
        want = [a for line in p.stdout.splitlines() for a in shlex.split(line)]
        r = java("cmd", py_dir, devices, name, qmp, vnc)
        got = r.stdout.splitlines()
        check(got == want, "mesma linha do QEMU: %s\n  osb.py %s\n  java   %s %s" % (name, want, got, r.stderr))
        data = os.path.join(devices, name, "data.qcow2")
        open(data, "wb").close()
        p = subprocess.run([sys.executable, "-B", os.path.join(TOOLS, "osb.py"), "run", pkg, "--device", name, "--cache",
                            os.path.join(d, "py"), "--shot", "--vnc", "--dry-run", "--data", data],
                           capture_output=True, text=True, env=env)
        want_data = [a for line in p.stdout.splitlines() for a in shlex.split(line)]
        got_data = java("cmd", py_dir, devices, name, qmp, vnc).stdout.splitlines()
        check(got_data == want_data and "virtio-blk-device,drive=hd1,serial=fsdata" in got_data,
              "mesma linha com disco de dados: %s %s %s" % (name, want_data, got_data))
        check("-nic" in got and got[got.index("-nic") + 1] == "none", "sem rede: " + name)

print("cross: %d passaram, %d falharam" % (OK, BAD))
sys.exit(1 if BAD else 0)
