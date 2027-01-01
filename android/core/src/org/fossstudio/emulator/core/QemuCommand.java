// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/** A linha do QEMU, igual a de qemu_cmd em tools/osb.py no modo --shot --vnc (o teste compara as duas). */
public final class QemuCommand {
    public static List<String> overlay(String qemuImg, File systemDir, File stateDir) {
        List<String> c = new ArrayList<>();
        java.util.Collections.addAll(c, qemuImg, "create", "-q", "-f", "qcow2", "-b",
                new File(systemDir, "rootfs.img").getPath(), "-F", "raw", new File(stateDir, "disk.qcow2").getPath());
        return c;
    }

    /** Igual ao DATA_SIZE do tools/osb.py (UD-03). */
    public static List<String> blankData(String qemuImg, File out) {
        List<String> c = new ArrayList<>();
        java.util.Collections.addAll(c, qemuImg, "create", "-q", "-f", "qcow2", out.getPath(), "2G");
        return c;
    }

    /** ramMb, width e height: 0 mantem o do pacote. dataDir: pasta com keymaps/ (-L); null usa a do QEMU. */
    public static List<String> run(String qemu, Manifest m, File systemDir, File stateDir, int smp,
            int ramMb, int width, int height, String qmpSocket, String vncSocket, File dataDir) {
        return run(qemu, m, systemDir, stateDir, smp, ramMb, width, height, qmpSocket, vncSocket, dataDir, false);
    }

    /** gl: a GPU do celular (ADR-0002). Muda so o hardware virtual; o sistema e o mesmo. */
    public static List<String> run(String qemu, Manifest m, File systemDir, File stateDir, int smp,
            int ramMb, int width, int height, String qmpSocket, String vncSocket, File dataDir, boolean gl) {
        int ram = ramMb != 0 ? ramMb : m.ramMb;
        List<String> c = new ArrayList<>();
        java.util.Collections.addAll(c, qemu, "-M", m.machine,
                "-accel", "tcg,thread=multi,tb-size=" + (ram >= 2048 ? 512 : 256),
                "-cpu", m.cpu, "-smp", Integer.toString(smp), "-m", Integer.toString(ram),
                "-kernel", new File(systemDir, "Image").getPath(),
                "-initrd", new File(systemDir, "ramdisk.img").getPath(),
                "-drive", "file=" + new File(stateDir, "disk.qcow2").getPath() + ",format=qcow2,if=none,id=hd0",
                "-device", "virtio-blk-device,drive=hd0");
        File data = new File(stateDir, "data.qcow2");
        if (m.data && data.isFile())  // o init reconhece o disco de dados pelo serial
            java.util.Collections.addAll(c, "-drive", "file=" + data.getPath() + ",format=qcow2,if=none,id=hd1",
                    "-device", "virtio-blk-device,drive=hd1,serial=fsdata");
        for (String d : m.devices) {
            if (width != 0 && d.equals("virtio-gpu-pci")) d += ",xres=" + width + ",yres=" + height;
            if (gl) d = d.replace("virtio-gpu-pci", "virtio-gpu-gl-pci");
            java.util.Collections.addAll(c, "-device", d);
        }
        java.util.Collections.addAll(c, "-nic", "none"); // sem isto o QEMU cria uma placa de rede
        java.util.Collections.addAll(c, "-display", gl ? "egl-headless,gl=es" : "none", "-serial", "mon:stdio",
                "-qmp", "unix:" + qmpSocket + ",server,nowait", "-vnc", "unix:" + vncSocket, "-append", m.cmdline);
        if (dataDir != null) java.util.Collections.addAll(c, "-L", dataDir.getPath());
        return c;
    }
}
