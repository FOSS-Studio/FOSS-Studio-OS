#!/usr/bin/env python3
"""Pacote do sistema para o emulador (docs/emulador.md).

O build gera o sistema (Image, ramdisk.img, rootfs.img); `osb.py pack` junta isso num arquivo .osb, e
`osb.py run` (ou o app do emulador, que faz a mesma coisa) o roda. O emulador nao conhece o sistema:
tudo o que ele precisa saber esta no os.json de dentro do pacote. O sistema e o mesmo do aparelho,
sem nenhuma variante.

  osb.py pack [--output DIR] [--out ARQ.osb]
  osb.py run ARQ.osb [--state DIR] [--smp N] [--no-tune] [--shot] [--vnc] [--dry-run]

Um .osb pode vir de fora, entao e tratado como nao confiavel: so os arquivos do manifesto, so arquivos
comuns, hash conferido, e o manifesto so escolhe entre opcoes conhecidas (nunca argumentos livres).
"""
import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile

FORMAT = 1
MANIFEST = "os.json"
FILES = ("Image", "ramdisk.img", "rootfs.img")
BLOCK = 1 << 20

NAME_RE = re.compile(r"^[a-z0-9][a-z0-9._-]{0,31}$")
DEVICE_RE = re.compile(r"^virtio-[a-z0-9-]{1,32}$")
CMDLINE_RE = re.compile(r"^[ -~]{1,512}$")


class OsbError(Exception):
    pass


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(BLOCK)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def default_manifest():
    return {
        "format": FORMAT,
        "name": "foss-studio-os",
        "arch": "aarch64",
        "machine": "virt",
        "cpu": "cortex-a57",
        "ram_mb": 2048,
        "kernel": "Image",
        "initrd": "ramdisk.img",
        "disk": "rootfs.img",
        "cmdline": "root=/dev/vda rw console=ttyAMA0 init=/init",
        "devices": ["virtio-gpu-pci", "virtio-keyboard-pci", "virtio-tablet-pci"],
    }


def check_manifest(m):
    """Valida o manifesto de um pacote. Levanta OsbError com o motivo."""
    if not isinstance(m, dict):
        raise OsbError("manifesto nao e um objeto")
    if m.get("format") != FORMAT:
        raise OsbError("formato de pacote desconhecido: %r" % (m.get("format"),))
    if m.get("arch") != "aarch64":
        raise OsbError("so aarch64")
    for k in ("name", "machine", "cpu"):
        if not isinstance(m.get(k), str) or not NAME_RE.match(m[k]):
            raise OsbError("campo invalido: " + k)
    ram = m.get("ram_mb")
    if not isinstance(ram, int) or isinstance(ram, bool) or not 256 <= ram <= 16384:
        raise OsbError("ram_mb fora de 256 a 16384")
    for k, fixed in (("kernel", "Image"), ("initrd", "ramdisk.img"), ("disk", "rootfs.img")):
        if m.get(k) != fixed:
            raise OsbError("%s deve ser %s" % (k, fixed))
    if not isinstance(m.get("cmdline"), str) or not CMDLINE_RE.match(m["cmdline"]):
        raise OsbError("cmdline invalida")
    dev = m.get("devices")
    if not isinstance(dev, list) or not 1 <= len(dev) <= 16:
        raise OsbError("devices deve ter de 1 a 16 itens")
    for d in dev:
        if not isinstance(d, str) or not DEVICE_RE.match(d):
            raise OsbError("dispositivo nao permitido: %r" % (d,))
    files = m.get("files")
    if not isinstance(files, dict) or set(files) != set(FILES):
        raise OsbError("lista de arquivos errada")
    for k, v in files.items():
        if not isinstance(v, str) or not re.match(r"^[0-9a-f]{64}$", v):
            raise OsbError("hash invalido: " + k)
    return m


def pack(output, out):
    for f in FILES:
        if not os.path.isfile(os.path.join(output, f)):
            raise OsbError("falta %s (rode tools/build.sh e tools/rootfs-noroot.sh)" % os.path.join(output, f))
    m = default_manifest()
    m["files"] = {f: sha256(os.path.join(output, f)) for f in FILES}
    check_manifest(m)
    tmp = out + ".tmp"
    with tarfile.open(tmp, "w:gz", compresslevel=6) as t:
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as mf:
            json.dump(m, mf, indent=2, sort_keys=True)
            mf.write("\n")
        try:
            t.add(mf.name, arcname=MANIFEST, filter=_plain)
        finally:
            os.unlink(mf.name)
        for f in FILES:
            t.add(os.path.join(output, f), arcname=f, filter=_plain)
    os.replace(tmp, out)
    return m


def _plain(ti):
    ti.uid = ti.gid = 0
    ti.uname = ti.gname = ""
    ti.mode = 0o644
    ti.mtime = 0
    return ti


def unpack(osb, cache):
    """Extrai (se preciso) e confere. Devolve (pasta, manifesto). A pasta leva o hash do manifesto no nome."""
    with tarfile.open(osb, "r:gz") as t:
        members = {ti.name: ti for ti in t.getmembers()}
        allowed = {MANIFEST} | set(FILES)
        if set(members) != allowed:
            raise OsbError("o pacote deve ter exatamente: " + ", ".join(sorted(allowed)))
        for ti in members.values():
            if not ti.isreg():
                raise OsbError("so arquivos comuns: " + ti.name)
        mf = t.extractfile(members[MANIFEST])
        raw = mf.read(1 << 16)
        if mf.read(1):
            raise OsbError("manifesto grande demais")
        try:
            m = check_manifest(json.loads(raw))
        except ValueError:
            raise OsbError("manifesto nao e JSON")
        key = hashlib.sha256(raw).hexdigest()[:16]
        dest = os.path.join(cache, key)
        ok = os.path.join(dest, ".ok")
        if os.path.exists(ok):
            return dest, m
        shutil.rmtree(dest, ignore_errors=True)
        os.makedirs(dest, mode=0o700)
        try:
            for f in FILES:
                src = t.extractfile(members[f])
                p = os.path.join(dest, f)
                h = hashlib.sha256()
                with open(p, "wb") as o:
                    while True:
                        b = src.read(BLOCK)
                        if not b:
                            break
                        h.update(b)
                        o.write(b)
                if h.hexdigest() != m["files"][f]:
                    raise OsbError("hash nao confere: " + f)
        except Exception:
            shutil.rmtree(dest, ignore_errors=True)
            raise
        with open(ok, "w") as o:
            o.write(key + "\n")
    return dest, m


def qemu_cmd(m, folder, state, smp, tune, shot, qmp, vnc=None):
    """Monta a linha do QEMU. Devolve (comandos_previos, comando)."""
    pre = []
    p = lambda f: os.path.join(folder, f)
    base = p(m["disk"])
    if state:
        disk = os.path.join(state, "disk.qcow2")
        pre.append(["qemu-img", "create", "-q", "-f", "qcow2", "-b", base, "-F", "raw", disk])
        drive = "file=%s,format=qcow2,if=none,id=hd0" % disk
    else:
        drive = "file=%s,format=raw,if=none,id=hd0,snapshot=on" % base  # descartavel: nada e gravado no pacote
    c = ["qemu-system-aarch64", "-M", m["machine"]]
    if tune:
        # uma thread por vCPU e cache de traducao maior (256 MB com menos de 2 GB de RAM, senao 512 MB)
        c += ["-accel", "tcg,thread=multi,tb-size=%d" % (512 if m["ram_mb"] >= 2048 else 256)]
    c += ["-cpu", m["cpu"], "-smp", str(smp), "-m", str(m["ram_mb"]),
          "-kernel", p(m["kernel"]), "-initrd", p(m["initrd"]),
          "-drive", drive, "-device", "virtio-blk-device,drive=hd0"]
    for d in m["devices"]:
        c += ["-device", d]
    if shot or vnc:
        c += ["-display", "none", "-serial", "mon:stdio"]
        if shot:
            c += ["-qmp", "unix:%s,server,nowait" % qmp]
        if vnc:
            c += ["-vnc", "unix:%s" % vnc]  # tela, teclado e toque para o tools/osbview (so o dono acessa a pasta)
    else:
        c += ["-nographic"]
    c += ["-append", m["cmdline"]]
    return pre, c


def cmd_run(a):
    cache = a.cache or os.path.join(os.environ.get("TMPDIR", "/tmp"), "osb-cache-%d" % os.getuid())
    os.makedirs(cache, mode=0o700, exist_ok=True)
    folder, m = unpack(a.osb, cache)
    state = None
    if a.state:
        state = os.path.abspath(a.state)
        os.makedirs(state, mode=0o700, exist_ok=True)
        marker = os.path.join(state, "base")
        key = os.path.basename(folder)
        if os.path.exists(marker):
            if open(marker).read().strip() != key:
                raise OsbError("este estado e de outra versao do sistema; apague %s ou use outro --state" % state)
        elif not a.dry_run:
            with open(marker, "w") as o:
                o.write(key + "\n")
    smp = a.smp or 1  # medido no celular: 4 CPUs triplicam o tempo de boot em TCG (docs/emulador.md)
    qmp = os.path.join(os.environ.get("TMPDIR", "/tmp"), "qemu-qmp.sock")
    vnc = None
    if a.vnc:
        vdir = os.path.join(os.environ.get("TMPDIR", "/tmp"), "osb-%d" % os.getuid())
        os.makedirs(vdir, mode=0o700, exist_ok=True)
        os.chmod(vdir, 0o700)
        vnc = os.path.join(vdir, "vnc.sock")
    pre, cmd = qemu_cmd(m, folder, state, smp, not a.no_tune, a.shot, qmp, vnc)
    if state and os.path.exists(os.path.join(state, "disk.qcow2")):
        pre = []
    if a.dry_run:
        for c in pre + [cmd]:
            print(" ".join(shlex.quote(x) for x in c))
        return 0
    for c in pre:
        subprocess.run(c, check=True)
    if a.shot and os.path.exists(qmp):
        os.unlink(qmp)
    if vnc and os.path.exists(vnc):
        os.unlink(vnc)
    if vnc:
        print("osb: tela em %s (rode tools/osbview/build/osbview nesse caminho)" % vnc, file=sys.stderr)
    os.execvp(cmd[0], cmd)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("pack")
    p.add_argument("--output", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "output"))
    p.add_argument("--out")
    r = sub.add_parser("run")
    r.add_argument("osb")
    r.add_argument("--state")
    r.add_argument("--smp", type=int)
    r.add_argument("--no-tune", action="store_true")
    r.add_argument("--shot", action="store_true")
    r.add_argument("--vnc", action="store_true", help="tela, teclado e toque por socket VNC (tools/osbview)")
    r.add_argument("--dry-run", action="store_true")
    r.add_argument("--cache")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "pack":
            out = a.out or os.path.join(a.output, "foss-studio-os.osb")
            m = pack(a.output, out)
            print("pacote: %s (%d MB de RAM, %s)" % (out, m["ram_mb"], ", ".join(m["devices"])))
            return 0
        if a.smp is not None and not 1 <= a.smp <= 16:
            raise OsbError("--smp fora de 1 a 16")
        return cmd_run(a)
    except OsbError as e:
        print("osb: " + str(e), file=sys.stderr)
        return 1
    except (OSError, tarfile.TarError) as e:
        print("osb: " + str(e), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
