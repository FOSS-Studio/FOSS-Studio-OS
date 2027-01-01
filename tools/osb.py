#!/usr/bin/env python3
"""Pacote do sistema para o emulador (docs/emulador.md).

O build gera o sistema (Image, ramdisk.img, rootfs.img); `osb.py pack` junta isso num arquivo .osb, e
`osb.py run` (ou o app do emulador, que faz a mesma coisa) o roda. O emulador nao conhece o sistema:
tudo o que ele precisa saber esta no os.json de dentro do pacote. O sistema e o mesmo do aparelho,
sem nenhuma variante.

  osb.py pack [--output DIR] [--out ARQ.osb]
  osb.py run ARQ.osb [--state DIR | --device NOME] [--smp N] [--no-tune] [--shot] [--vnc] [--dry-run]
  osb.py device new NOME [--size LxA] [--ram MB] | list | rm NOME --yes

Um .osb pode vir de fora, entao e tratado como nao confiavel: so os arquivos do manifesto, so arquivos
comuns, hash conferido, e o manifesto so escolhe entre opcoes conhecidas (nunca argumentos livres).
"""
import argparse
import datetime
import fcntl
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
DATA_SIZE = "2G"  # tamanho virtual do disco de dados (UD-03)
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
        "cmdline": "root=/dev/vda rw console=ttyAMA0 printk.devkmsg=on vt.global_cursor_default=0 kpti=off init=/init",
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
    for k, top in (("data", 1), ("build", 10 ** 9)):  # opcionais: pacotes antigos nao tem
        v = m.get(k, 0)
        if type(v) is not int or not 0 <= v <= top:
            raise OsbError("campo invalido: " + k)
    files = m.get("files")
    if not isinstance(files, dict) or set(files) != set(FILES):
        raise OsbError("lista de arquivos errada")
    for k, v in files.items():
        if not isinstance(v, str) or not re.match(r"^[0-9a-f]{64}$", v):
            raise OsbError("hash invalido: " + k)
    return m


def build_number():
    """Numero de commits do repositorio, para o app avisar antes de voltar a um sistema mais antigo. 0 sem git."""
    try:
        r = subprocess.run(["git", "-C", os.path.dirname(os.path.abspath(__file__)), "rev-list", "--count", "HEAD"],
                           capture_output=True, text=True)
        return int(r.stdout) if r.returncode == 0 else 0
    except (OSError, ValueError):
        return 0


def pack(output, out):
    for f in FILES:
        if not os.path.isfile(os.path.join(output, f)):
            raise OsbError("falta %s (rode tools/build.sh e tools/rootfs-noroot.sh)" % os.path.join(output, f))
    m = default_manifest()
    m["files"] = {f: sha256(os.path.join(output, f)) for f in FILES}
    m["data"] = 1  # este sistema sabe usar o disco de dados (FSOS-008)
    m["build"] = build_number()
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


def qemu_cmd(m, folder, state, smp, tune, shot, qmp, vnc=None, data=None):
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
    if data:  # disco de dados: o init o reconhece pelo serial (system/init/datadisk.h)
        c += ["-drive", "file=%s,format=qcow2,if=none,id=hd1" % data, "-device", "virtio-blk-device,drive=hd1,serial=fsdata"]
    for d in m["devices"]:
        c += ["-device", d]
    c += ["-nic", "none"]  # sem isto o QEMU cria uma placa de rede por conta propria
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


DEVNAME_RE = re.compile(r"^[a-z0-9][a-z0-9_-]{0,31}$")


def devices_root():
    home = os.environ.get("OSB_HOME") or os.path.join(os.path.expanduser("~"), ".osb")
    return os.path.join(home, "devices")


def device_dir(name):
    if not isinstance(name, str) or not DEVNAME_RE.match(name):
        raise OsbError("nome de aparelho invalido (a-z, 0-9, '_' e '-', ate 32)")
    return os.path.join(devices_root(), name)


def parse_size(txt):
    mt = re.match(r"^([0-9]{2,4})x([0-9]{2,4})$", txt or "")
    if not mt:
        raise OsbError("tamanho deve ser LARGURAxALTURA (ex.: 1280x800)")
    w, h = int(mt.group(1)), int(mt.group(2))
    if not (64 <= w <= 4096 and 64 <= h <= 4096):
        raise OsbError("tamanho fora de 64 a 4096")
    return w, h


def check_profile(pr):
    if not isinstance(pr, dict) or set(pr) - {"ram_mb", "size"}:
        raise OsbError("perfil do aparelho invalido")
    if "ram_mb" in pr:
        r = pr["ram_mb"]
        if not isinstance(r, int) or isinstance(r, bool) or not 256 <= r <= 16384:
            raise OsbError("ram_mb do aparelho fora de 256 a 16384")
    if "size" in pr:
        z = pr["size"]
        if not (isinstance(z, list) and len(z) == 2 and all(isinstance(v, int) and not isinstance(v, bool) and 64 <= v <= 4096 for v in z)):
            raise OsbError("size do aparelho invalido")
    return pr


def device_load(name):
    d = device_dir(name)
    try:
        with open(os.path.join(d, "device.json")) as f:
            j = json.load(f)
    except (OSError, ValueError):
        raise OsbError("aparelho '%s' nao existe (osb.py device new %s)" % (name, name))
    if not isinstance(j, dict) or j.get("format") != 1 or j.get("name") != name:
        raise OsbError("device.json do aparelho '%s' esta errado" % name)
    check_profile(j.get("profile"))
    return d, j["profile"]


def device_new(name, size, ram):
    d = device_dir(name)
    pr = {}
    if size:
        pr["size"] = list(parse_size(size))
    if ram is not None:
        pr["ram_mb"] = ram
    check_profile(pr)
    os.makedirs(devices_root(), mode=0o700, exist_ok=True)
    try:
        os.mkdir(d, 0o700)
    except FileExistsError:
        raise OsbError("o aparelho '%s' ja existe" % name)
    with open(os.path.join(d, "device.json"), "w") as f:
        json.dump({"format": 1, "name": name, "profile": pr,
                   "created": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")}, f, indent=2, sort_keys=True)
        f.write("\n")


def device_list():
    root = devices_root()
    out = []
    for n in sorted(os.listdir(root)) if os.path.isdir(root) else []:
        try:
            _, pr = device_load(n)
        except OsbError:
            continue
        out.append((n, pr))
    return out


def device_rm(name):
    d, _ = device_load(name)  # so apaga pasta que tem um device.json valido deste nome
    if os.path.islink(d):
        raise OsbError("o caminho do aparelho e um link; nao apago")
    shutil.rmtree(d)


def lock_dir(path):
    """Trava exclusiva da pasta de estado: dois QEMU no mesmo disco o corrompem. O fd fica aberto e herdavel,
    entao a trava passa para o QEMU no exec e dura enquanto ele viver."""
    fd = os.open(os.path.join(path, ".lock"), os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        os.close(fd)
        raise OsbError("este aparelho ja esta rodando")
    os.set_inheritable(fd, True)
    return fd


def cmd_run(a):
    cache = a.cache or os.path.join(os.environ.get("TMPDIR", "/tmp"), "osb-cache-%d" % os.getuid())
    os.makedirs(cache, mode=0o700, exist_ok=True)
    folder, m = unpack(a.osb, cache)
    state = None
    profile = {}
    if a.device and a.state:
        raise OsbError("use --device ou --state, nao os dois")
    if a.device:
        state, profile = device_load(a.device)
    elif a.state:
        state = os.path.abspath(a.state)
        os.makedirs(state, mode=0o700, exist_ok=True)
    if state:
        marker = os.path.join(state, "base")
        key = os.path.basename(folder)
        if os.path.exists(marker):
            if open(marker).read().strip() != key:
                raise OsbError("este estado e de outra versao do sistema; apague %s (ou o aparelho) ou use outro" % state)
        elif not a.dry_run:
            with open(marker, "w") as o:
                o.write(key + "\n")
    if profile:
        m = dict(m)
        m["ram_mb"] = profile.get("ram_mb", m["ram_mb"])
        if "size" in profile:
            w, h = profile["size"]
            m["devices"] = [("virtio-gpu-pci,xres=%d,yres=%d" % (w, h)) if d == "virtio-gpu-pci" else d for d in m["devices"]]
    smp = a.smp or 1  # medido no celular: 4 CPUs triplicam o tempo de boot em TCG (docs/emulador.md)
    qmp = os.path.join(os.environ.get("TMPDIR", "/tmp"), "qemu-qmp.sock")
    vnc = None
    if a.vnc:
        vdir = os.path.join(os.environ.get("TMPDIR", "/tmp"), "osb-%d" % os.getuid())
        os.makedirs(vdir, mode=0o700, exist_ok=True)
        os.chmod(vdir, 0o700)
        vnc = os.path.join(vdir, "vnc.sock")
    data = os.path.abspath(a.data) if a.data else None
    pre, cmd = qemu_cmd(m, folder, state, smp, not a.no_tune, a.shot, qmp, vnc, data)
    if state and os.path.exists(os.path.join(state, "disk.qcow2")):
        pre = []
    if data and not os.path.exists(data):  # novo e em branco; so ocupa o que for gravado
        pre = pre + [["qemu-img", "create", "-q", "-f", "qcow2", data, DATA_SIZE]]
    if a.dry_run:
        for c in pre + [cmd]:
            print(" ".join(shlex.quote(x) for x in c))
        return 0
    for c in pre + [cmd]:
        if shutil.which(c[0]) is None:
            hint = {"qemu-img": "pkg install qemu-utils", "qemu-system-aarch64": "pkg install qemu-system-aarch64-headless"}.get(c[0])
            raise OsbError("falta o programa %s%s" % (c[0], " (no Termux: %s)" % hint if hint else ""))
    if state:
        lock_dir(state)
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
    r.add_argument("--device", help="aparelho criado com `osb.py device new`")
    r.add_argument("--smp", type=int)
    r.add_argument("--no-tune", action="store_true")
    r.add_argument("--shot", action="store_true")
    r.add_argument("--vnc", action="store_true", help="tela, teclado e toque por socket VNC (tools/osbview)")
    r.add_argument("--dry-run", action="store_true")
    r.add_argument("--cache")
    r.add_argument("--data", help="disco de dados (qcow2); criado em branco se nao existir")
    dv = sub.add_parser("device")
    ds = dv.add_subparsers(dest="dcmd", required=True)
    dn = ds.add_parser("new")
    dn.add_argument("name")
    dn.add_argument("--size")
    dn.add_argument("--ram", type=int)
    ds.add_parser("list")
    dr = ds.add_parser("rm")
    dr.add_argument("name")
    dr.add_argument("--yes", action="store_true")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "device":
            if a.dcmd == "new":
                device_new(a.name, a.size, a.ram)
                print("aparelho criado: " + device_dir(a.name))
            elif a.dcmd == "list":
                for n, pr in device_list():
                    print("%s %s" % (n, json.dumps(pr, sort_keys=True)))
            else:
                if not a.yes:
                    raise OsbError("apagar o aparelho '%s' perde tudo o que ele guardou; confirme com --yes" % a.name)
                device_rm(a.name)
                print("aparelho apagado: " + a.name)
            return 0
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
