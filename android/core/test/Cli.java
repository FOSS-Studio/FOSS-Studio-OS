// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
import java.io.*;
import org.fossstudio.emulator.core.*;

/** So para o test_cross.py comparar o Java com o tools/osb.py. */
public final class Cli {
    public static void main(String[] a) throws Exception {
        try {
            if (a[0].equals("unpack")) {
                try (InputStream in = new FileInputStream(a[1])) {
                    System.out.println(Osb.unpack(in, new File(a[2]), Long.parseLong(a[3])).dir);
                }
            } else if (a[0].equals("cmd")) {
                Osb.Package p = Osb.open(new File(a[1]));
                Devices.Device d = new Devices(new File(a[2])).load(a[3]);
                for (String s : QemuCommand.overlay("qemu-img", p.dir, d.dir)) System.out.println(s);
                for (String s : QemuCommand.run("qemu-system-aarch64", p.manifest, p.dir, d.dir, 1,
                        d.ramMb, d.width, d.height, a[4], a[5], null)) System.out.println(s);
            } else {
                new Devices(new File(a[1])).create(a[2], a[3], Integer.parseInt(a[4]), Integer.parseInt(a[5]),
                        Integer.parseInt(a[6]), "2026-12-24T00:00:00Z");
            }
        } catch (BadData e) {
            System.err.println("recusado: " + e.getMessage());
            System.exit(3);
        }
    }
}
