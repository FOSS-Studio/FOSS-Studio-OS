#!/usr/bin/env python3
"""Testes do osb.py: python3 tools/test_osb.py"""
import io
import json
import os
import subprocess
import sys
import tarfile
import tempfile
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import osb  # noqa: E402


def fake_output(d, rootfs=b"R" * 5000):
    os.makedirs(d, exist_ok=True)
    for name, data in (("Image", b"K" * 3000), ("ramdisk.img", b"I" * 2000), ("rootfs.img", rootfs)):
        with open(os.path.join(d, name), "wb") as f:
            f.write(data)


def rewrite(src, dst, edit):
    """Copia um .osb deixando `edit(members)` mexer na lista (nome -> bytes)."""
    with tarfile.open(src) as t:
        mem = {ti.name: t.extractfile(ti).read() for ti in t.getmembers()}
    mem = edit(mem)
    with tarfile.open(dst, "w:gz") as t:
        for n, b in mem.items():
            ti = tarfile.TarInfo(n)
            ti.size = len(b)
            t.addfile(ti, io.BytesIO(b))


class T(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.out = os.path.join(self.d, "output")
        fake_output(self.out)
        self.osb = os.path.join(self.d, "a.osb")
        osb.pack(self.out, self.osb)
        self.cache = os.path.join(self.d, "cache")
        self.osb_file = self.osb

    def run_dry(self, *extra):
        cp = subprocess.run([sys.executable, osb.__file__, "run", self.osb, "--cache", self.cache, "--dry-run", *extra],
                            capture_output=True, text=True)
        return cp

    def test_pack_has_exactly_the_files(self):
        with tarfile.open(self.osb) as t:
            self.assertEqual(sorted(t.getnames()), ["Image", "os.json", "ramdisk.img", "rootfs.img"])
            for ti in t.getmembers():
                self.assertEqual((ti.uid, ti.gid, ti.mode), (0, 0, 0o644))

    def test_pack_is_deterministic(self):
        b = os.path.join(self.d, "b.osb")
        osb.pack(self.out, b)
        with tarfile.open(self.osb) as x, tarfile.open(b) as y:
            self.assertEqual(x.extractfile("os.json").read(), y.extractfile("os.json").read())

    def test_pack_missing_file(self):
        os.unlink(os.path.join(self.out, "Image"))
        with self.assertRaises(osb.OsbError):
            osb.pack(self.out, os.path.join(self.d, "c.osb"))

    def test_run_command_is_the_known_good_one(self):
        cp = self.run_dry("--smp", "2")
        self.assertEqual(cp.returncode, 0, cp.stderr)
        line = cp.stdout.strip().splitlines()[-1]
        for want in ("qemu-system-aarch64 -M virt", "-accel tcg,thread=multi,tb-size=512", "-cpu cortex-a57",
                     "-smp 2", "-m 2048", "-device virtio-blk-device,drive=hd0", "-device virtio-gpu-pci",
                     "-device virtio-keyboard-pci", "-device virtio-tablet-pci", "-nic none", "snapshot=on", "-nographic",
                     "'root=/dev/vda rw console=ttyAMA0 printk.devkmsg=on vt.global_cursor_default=0 kpti=off init=/init'"):
            self.assertIn(want, line)
        self.assertNotIn("qemu-img", cp.stdout)

    def test_default_is_one_cpu(self):
        self.assertIn("-smp 1 ", self.run_dry().stdout)

    def test_no_tune_drops_accel(self):
        line = self.run_dry("--no-tune").stdout
        self.assertNotIn("-accel", line)

    def test_shot_mode(self):
        line = self.run_dry("--shot").stdout
        self.assertIn("-display none", line)
        self.assertIn("-qmp unix:", line)
        self.assertNotIn("-nographic", line)

    def test_vnc_mode(self):
        line = self.run_dry("--vnc").stdout
        self.assertIn("-display none", line)
        self.assertIn("-serial mon:stdio", line)
        self.assertIn("-vnc unix:", line)
        self.assertIn("vnc.sock", line)
        self.assertNotIn("-nographic", line)
        self.assertNotIn("-qmp", line)
        both = self.run_dry("--vnc", "--shot").stdout
        self.assertIn("-qmp unix:", both)
        self.assertIn("-vnc unix:", both)
        self.assertEqual(both.count("-display none"), 1)

    def test_state_makes_overlay_and_is_not_snapshot(self):
        st = os.path.join(self.d, "st")
        out = self.run_dry("--state", st).stdout.strip().splitlines()
        self.assertEqual(len(out), 2)
        self.assertIn("qemu-img create", out[0])
        self.assertIn("-F raw", out[0])
        self.assertIn("format=qcow2", out[1])
        self.assertNotIn("snapshot=on", out[1])

    def dev_env(self):
        return {**os.environ, "OSB_HOME": os.path.join(self.d, "home")}

    def cli(self, *args, **kw):
        return subprocess.run([sys.executable, osb.__file__, *args], capture_output=True, text=True, env=self.dev_env(), **kw)

    def test_device_new_list_rm(self):
        self.assertEqual(self.cli("device", "new", "tab", "--size", "1920x1200", "--ram", "4096").returncode, 0)
        self.assertEqual(self.cli("device", "new", "tab").returncode, 1)  # ja existe
        self.assertEqual(self.cli("device", "new", "fone").returncode, 0)
        lst = self.cli("device", "list").stdout.splitlines()
        self.assertEqual([x.split()[0] for x in lst], ["fone", "tab"])
        self.assertIn('"size": [1920, 1200]', lst[1])
        d = os.path.join(self.d, "home", "devices", "tab")
        self.assertEqual(oct(os.stat(d).st_mode & 0o777), "0o700")
        self.assertEqual(self.cli("device", "rm", "tab").returncode, 1)  # sem --yes
        self.assertTrue(os.path.isdir(d))
        self.assertEqual(self.cli("device", "rm", "tab", "--yes").returncode, 0)
        self.assertFalse(os.path.exists(d))
        self.assertEqual(self.cli("device", "rm", "tab", "--yes").returncode, 1)

    def test_device_bad_names_and_values(self):
        for n in ("../x", "A", "a b", "", "x" * 33, ".", "-a"):
            self.assertIn(self.cli("device", "new", n).returncode, (1, 2), n)  # 2: o argparse recusa "-a" antes de nos
        for args in (["--size", "10x10"], ["--size", "9999x100"], ["--size", "axb"], ["--ram", "10"], ["--ram", "999999"]):
            self.assertEqual(self.cli("device", "new", "ok", *args).returncode, 1, args)
        self.assertFalse(os.path.exists(os.path.join(self.d, "home", "devices", "ok")))

    def test_device_rm_only_touches_valid_devices(self):
        root = os.path.join(self.d, "home", "devices")
        os.makedirs(os.path.join(root, "intruso"))
        with open(os.path.join(root, "intruso", "dados"), "w") as f:
            f.write("x")
        self.assertEqual(self.cli("device", "rm", "intruso", "--yes").returncode, 1)  # sem device.json
        self.assertTrue(os.path.exists(os.path.join(root, "intruso", "dados")))
        os.makedirs(os.path.join(self.d, "fora"))
        os.symlink(os.path.join(self.d, "fora"), os.path.join(root, "link"))
        self.assertEqual(self.cli("device", "rm", "link", "--yes").returncode, 1)
        self.assertTrue(os.path.isdir(os.path.join(self.d, "fora")))

    def test_run_device_uses_profile_and_state(self):
        self.cli("device", "new", "tab", "--size", "1920x1200", "--ram", "4096")
        cp = self.cli("run", self.osb_path(), "--cache", self.cache, "--device", "tab", "--dry-run")
        self.assertEqual(cp.returncode, 0, cp.stderr)
        lines = cp.stdout.strip().splitlines()
        self.assertIn("qemu-img create", lines[0])
        self.assertIn("/devices/tab/disk.qcow2", lines[0])
        self.assertIn("-m 4096", lines[1])
        self.assertIn("-device virtio-gpu-pci,xres=1920,yres=1200", lines[1])
        self.assertIn("-device virtio-keyboard-pci", lines[1])
        self.assertIn("tb-size=512", lines[1])
        self.assertNotIn("snapshot=on", lines[1])

    def test_run_device_default_profile_keeps_manifest(self):
        self.cli("device", "new", "fone")
        cp = self.cli("run", self.osb_path(), "--cache", self.cache, "--device", "fone", "--dry-run")
        line = cp.stdout.strip().splitlines()[-1]
        self.assertIn("-m 2048", line)
        self.assertIn("-device virtio-gpu-pci ", line + " ")

    def test_run_device_errors(self):
        self.assertEqual(self.cli("run", self.osb_path(), "--cache", self.cache, "--device", "nao", "--dry-run").returncode, 1)
        self.cli("device", "new", "tab")
        cp = self.cli("run", self.osb_path(), "--cache", self.cache, "--device", "tab", "--state", self.d, "--dry-run")
        self.assertEqual(cp.returncode, 1)
        self.assertIn("nao os dois", cp.stderr)

    def test_device_of_other_version_is_refused(self):
        self.cli("device", "new", "tab")
        d = os.path.join(self.d, "home", "devices", "tab")
        with open(os.path.join(d, "base"), "w") as f:
            f.write("0123456789abcdef\n")
        cp = self.cli("run", self.osb_path(), "--cache", self.cache, "--device", "tab", "--dry-run")
        self.assertEqual(cp.returncode, 1)
        self.assertIn("outra versao", cp.stderr)

    def test_corrupt_device_json_is_refused(self):
        self.cli("device", "new", "tab")
        p = os.path.join(self.d, "home", "devices", "tab", "device.json")
        for bad in ("nao e json", '{"format": 1, "name": "outro", "profile": {}}', '{"format": 1, "name": "tab", "profile": {"x": 1}}',
                    '{"format": 1, "name": "tab", "profile": {"ram_mb": 5}}', '{"format": 1, "name": "tab", "profile": {"size": [1, 1]}}'):
            with open(p, "w") as f:
                f.write(bad)
            self.assertEqual(self.cli("run", self.osb_path(), "--cache", self.cache, "--device", "tab", "--dry-run").returncode, 1, bad)

    def test_missing_qemu_programs_are_reported(self):
        empty = os.path.join(self.d, "vazio")
        os.makedirs(empty)
        env = {**self.dev_env(), "PATH": empty}
        self.cli("device", "new", "tab")
        cmd = [sys.executable, osb.__file__, "run", self.osb_file, "--cache", self.cache]
        cp = subprocess.run(cmd + ["--device", "tab"], env=env, capture_output=True, text=True)
        self.assertEqual(cp.returncode, 1)
        self.assertIn("qemu-img", cp.stderr)
        self.assertIn("qemu-utils", cp.stderr)
        self.assertNotIn("Traceback", cp.stderr)
        cp = subprocess.run(cmd, env=env, capture_output=True, text=True)  # disco descartavel: so o qemu-system
        self.assertEqual(cp.returncode, 1)
        self.assertIn("qemu-system-aarch64", cp.stderr)
        self.assertNotIn("Traceback", cp.stderr)

    def test_lock_is_exclusive_and_inheritable(self):
        lk = os.path.join(self.d, "lk")
        os.makedirs(lk)
        fd = osb.lock_dir(lk)
        self.assertTrue(os.get_inheritable(fd))
        with self.assertRaises(osb.OsbError):
            osb.lock_dir(lk)
        # a trava passa para quem recebe o fd por exec e dura enquanto ele viver
        child = subprocess.Popen(["sleep", "2"], pass_fds=[fd])
        os.close(fd)
        with self.assertRaises(osb.OsbError):
            osb.lock_dir(lk)
        child.kill()
        child.wait()
        osb.lock_dir(lk)  # solta quando o dono morre

    def fake_bin(self):
        b = os.path.join(self.d, "bin")
        os.makedirs(b, exist_ok=True)
        with open(os.path.join(b, "qemu-img"), "w") as f:
            f.write('#!/bin/sh\nfor last; do :; done\n: > "$last"\n')
        with open(os.path.join(b, "qemu-system-aarch64"), "w") as f:
            f.write('#!/bin/sh\necho "$@" > "$FAKE_QEMU_LOG"\nexec sleep 3\n')
        for n in ("qemu-img", "qemu-system-aarch64"):
            os.chmod(os.path.join(b, n), 0o755)
        return {**self.dev_env(), "PATH": b + os.pathsep + os.environ["PATH"], "FAKE_QEMU_LOG": os.path.join(self.d, "qemu.log")}

    def test_second_run_of_same_device_is_refused_while_first_lives(self):
        env = self.fake_bin()
        self.cli("device", "new", "tab")
        cmd = [sys.executable, osb.__file__, "run", self.osb_file, "--cache", self.cache, "--device", "tab"]
        first = subprocess.Popen(cmd, env=env, stderr=subprocess.DEVNULL)
        try:
            for _ in range(50):
                if os.path.exists(env["FAKE_QEMU_LOG"]) and os.path.getsize(env["FAKE_QEMU_LOG"]):
                    break
                time.sleep(0.1)
            with open(env["FAKE_QEMU_LOG"]) as lf:
                self.assertIn("-device virtio-blk-device", lf.read())
            second = subprocess.run(cmd, env=env, capture_output=True, text=True)
            self.assertEqual(second.returncode, 1)
            self.assertIn("ja esta rodando", second.stderr)
            # outro aparelho nao e afetado
            self.cli("device", "new", "fone")
            other = subprocess.Popen(cmd[:-1] + ["fone"], env=env, stderr=subprocess.DEVNULL)
            time.sleep(0.5)
            self.assertIsNone(other.poll())
            other.kill()
            other.wait()
        finally:
            first.kill()
            first.wait()
        again = subprocess.Popen(cmd, env=env, stderr=subprocess.DEVNULL)  # solta quando o primeiro morre
        time.sleep(0.5)
        self.assertIsNone(again.poll())
        again.kill()
        again.wait()

    def osb_path(self):
        return self.osb_file

    def test_state_of_other_version_is_refused(self):
        st = os.path.join(self.d, "st")
        os.makedirs(st)
        with open(os.path.join(st, "base"), "w") as f:
            f.write("0123456789abcdef\n")
        cp = self.run_dry("--state", st)
        self.assertEqual(cp.returncode, 1)
        self.assertIn("outra versao", cp.stderr)

    def test_extraction_checks_hash_and_caches(self):
        folder, m = osb.unpack(self.osb, self.cache)
        self.assertTrue(os.path.exists(os.path.join(folder, ".ok")))
        self.assertEqual(oct(os.stat(folder).st_mode & 0o777), "0o700")
        again, _ = osb.unpack(self.osb, self.cache)
        self.assertEqual(folder, again)

    def test_corrupt_file_is_refused_and_leaves_nothing(self):
        bad = os.path.join(self.d, "bad.osb")
        rewrite(self.osb, bad, lambda m: {**m, "rootfs.img": b"X" * 5000})
        with self.assertRaises(osb.OsbError):
            osb.unpack(bad, self.cache)
        self.assertEqual([x for x in os.listdir(self.cache)], [])

    def test_extra_or_path_members_are_refused(self):
        for extra in ("evil", "../evil", "/etc/evil", "sub/Image"):
            bad = os.path.join(self.d, "x.osb")
            rewrite(self.osb, bad, lambda m, e=extra: {**m, e: b"x"})
            with self.assertRaises(osb.OsbError, msg=extra):
                osb.unpack(bad, self.cache)

    def test_missing_member_is_refused(self):
        bad = os.path.join(self.d, "m.osb")
        rewrite(self.osb, bad, lambda m: {k: v for k, v in m.items() if k != "ramdisk.img"})
        with self.assertRaises(osb.OsbError):
            osb.unpack(bad, self.cache)

    def test_symlink_member_is_refused(self):
        bad = os.path.join(self.d, "s.osb")
        with tarfile.open(self.osb) as t:
            mem = {ti.name: t.extractfile(ti).read() for ti in t.getmembers()}
        with tarfile.open(bad, "w:gz") as t:
            for n, b in mem.items():
                if n == "Image":
                    ti = tarfile.TarInfo(n)
                    ti.type = tarfile.SYMTYPE
                    ti.linkname = "/etc/passwd"
                    t.addfile(ti)
                else:
                    ti = tarfile.TarInfo(n)
                    ti.size = len(b)
                    t.addfile(ti, io.BytesIO(b))
        with self.assertRaises(osb.OsbError):
            osb.unpack(bad, self.cache)

    def test_manifest_rejects_free_arguments(self):
        good = osb.default_manifest()
        good["files"] = {f: "0" * 64 for f in osb.FILES}
        osb.check_manifest(good)
        cases = [
            ("devices", ["virtio-gpu-pci,x=1"]), ("devices", ["usb-host"]), ("devices", []),
            ("devices", ["virtio-" + "a" * 40]), ("cpu", "max -S"), ("cpu", "../x"), ("machine", "virt;rm"),
            ("ram_mb", 10), ("ram_mb", 10 ** 6), ("ram_mb", True), ("ram_mb", "2048"),
            ("kernel", "../Image"), ("disk", "/dev/sda"), ("initrd", "other.img"),
            ("cmdline", "a\nb"), ("cmdline", ""), ("cmdline", "x" * 600),
            ("arch", "x86_64"), ("format", 2), ("name", "A B"),
            ("files", {"Image": "0" * 64}), ("files", {f: "zz" for f in osb.FILES}),
        ]
        for k, v in cases:
            m = dict(good)
            m[k] = v
            with self.assertRaises(osb.OsbError, msg=(k, v)):
                osb.check_manifest(m)
        with self.assertRaises(osb.OsbError):
            osb.check_manifest([])

    def test_qemu_disco_de_dados(self):
        m = osb.default_manifest()
        _, c = osb.qemu_cmd(m, "/x", None, 1, True, False, "/q", data="/d/data.qcow2")
        self.assertIn("virtio-blk-device,drive=hd1,serial=fsdata", c)
        self.assertIn("file=/d/data.qcow2,format=qcow2,if=none,id=hd1", c)
        _, c = osb.qemu_cmd(m, "/x", None, 1, True, False, "/q")
        self.assertNotIn("serial=fsdata", " ".join(c))

    def test_tb_size_follows_ram(self):
        m = osb.default_manifest()
        m["ram_mb"] = 1024
        _, c = osb.qemu_cmd(m, "/x", None, 1, True, False, "/q")
        self.assertIn("tcg,thread=multi,tb-size=256", c)

    def test_oversized_manifest_is_refused(self):
        bad = os.path.join(self.d, "big.osb")
        rewrite(self.osb, bad, lambda m: {**m, "os.json": b" " * (1 << 17)})
        with self.assertRaises(osb.OsbError):
            osb.unpack(bad, self.cache)

    def test_bad_smp(self):
        self.assertEqual(self.run_dry("--smp", "0").returncode, 1)
        self.assertEqual(self.run_dry("--smp", "99").returncode, 1)


if __name__ == "__main__":
    unittest.main(verbosity=1)
