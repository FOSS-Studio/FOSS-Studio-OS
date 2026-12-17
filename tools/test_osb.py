#!/usr/bin/env python3
"""Testes do osb.py: python3 tools/test_osb.py"""
import io
import json
import os
import subprocess
import sys
import tarfile
import tempfile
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
                     "-device virtio-keyboard-pci", "-device virtio-tablet-pci", "snapshot=on", "-nographic",
                     "'root=/dev/vda rw console=ttyAMA0 init=/init'"):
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
