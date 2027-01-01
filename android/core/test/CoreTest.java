// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import org.fossstudio.emulator.core.*;

public final class CoreTest {
    static int ok, bad;

    static void check(boolean c, String what) {
        if (c) ok++;
        else { bad++; System.out.println("FALHOU: " + what); }
    }

    interface Body { void run() throws Exception; }

    static void rejects(Body b, String what) {
        try {
            b.run();
            check(false, what + " (aceitou)");
        } catch (BadData | IOException e) {
            check(true, what);
        } catch (Exception e) {
            check(false, what + ": " + e);
        }
    }

    static String manifest() {
        String h = "0".repeat(64);
        return "{\"format\":1,\"name\":\"foss-studio-os\",\"arch\":\"aarch64\",\"machine\":\"virt\",\"cpu\":\"cortex-a57\","
            + "\"ram_mb\":2048,\"kernel\":\"Image\",\"initrd\":\"ramdisk.img\",\"disk\":\"rootfs.img\",\"cmdline\":\"root=/dev/vda\","
            + "\"devices\":[\"virtio-gpu-pci\"],\"files\":{\"Image\":\"" + h + "\",\"ramdisk.img\":\"" + h + "\",\"rootfs.img\":\"" + h + "\"}}";
    }

    static void json() throws Exception {
        Map<?, ?> m = (Map<?, ?>) Json.parse("{\"a\":[1,2.5,true,null,\"x\\n\\u00e9\"],\"b\":{}}");
        List<?> a = (List<?>) m.get("a");
        check(a.get(0).equals(1L) && a.get(1).equals(2.5) && a.get(3) == null && a.get(4).equals("x\né"), "json valores");
        for (String s : new String[] {"", "{", "{\"a\":1,}", "{\"a\":1,\"a\":2}", "01", "NaN", "[1] x", "\"\u0001\"", "\"\\q\"",
                "99999999999999999999", "[".repeat(40)})
            rejects(() -> Json.parse(s), "json " + s);
        check(Json.parse(Json.quote("a\"b\\c\néç")).equals("a\"b\\c\néç"), "json ida e volta");
    }

    static void manifestRules() throws Exception {
        check(Manifest.parse(manifest()).ramMb == 2048, "manifesto bom");
        String[][] edits = {
            {"\"format\":1", "\"format\":2"}, {"aarch64", "x86_64"}, {"\"virt\"", "\"virt,x=1\""}, {"2048", "2048.0"},
            {"2048", "128"}, {"\"kernel\":\"Image\"", "\"kernel\":\"/bin/sh\""}, {"root=/dev/vda", "a\\nb"},
            {"virtio-gpu-pci", "virtio-net-pci,hostfwd=1"}, {"virtio-gpu-pci", "usb-host"}, {"\"files\":{", "\"files\":{\"x\":\"y\","},
            {"\"" + "0".repeat(64) + "\"", "\"abc\""}};
        for (String[] e : edits)
            rejects(() -> Manifest.parse(manifest().replaceFirst(java.util.regex.Pattern.quote(e[0]),
                    java.util.regex.Matcher.quoteReplacement(e[1]))), "manifesto " + e[1]);
    }

    static void devices(File tmp) throws Exception {
        Devices d = new Devices(new File(tmp, "devices"));
        check(Devices.slug("Meu Aparelho Ótimo!").equals("meu-aparelho-otimo"), "slug");
        check(Devices.slug("../..").equals("aparelho"), "slug sem letra");
        Devices.Device a = d.create("Teste", "0123456789abcdef", 480, 800, 1024, "2026-12-24T00:00:00Z");
        Devices.Device b = d.create("Teste", "0123456789abcdef", 0, 0, 0, "2026-12-24T00:00:00Z");
        check(a.name.equals("teste") && b.name.equals("teste-2"), "nomes repetidos");
        check(a.width == 480 && a.height == 800 && a.ramMb == 1024 && a.base().equals("0123456789abcdef"), "perfil");
        check(d.list().size() == 2, "lista");
        rejects(() -> d.create(" ", "k", 0, 0, 0, ""), "nome vazio");
        rejects(() -> d.create("x", "k", 10, 10, 0, ""), "tela pequena");
        rejects(() -> d.load("../x"), "nome com caminho");
        File outside = new File(tmp, "fora");
        outside.mkdir();
        new File(outside, "fica").createNewFile();
        java.nio.file.Files.createSymbolicLink(new File(a.dir, "link").toPath(), outside.toPath());
        d.remove("teste");
        check(!a.dir.exists() && new File(outside, "fica").exists(), "apagar nao segue link");
    }

    static void small() throws Exception {
        Fit f = new Fit(1000, 2000, 500, 500);
        check(f.scale == 2 && f.top == 500 && f.x(10) == 5 && f.y(0) == 0 && f.y(1999) == 499 && !f.inside(5, 5), "fit");
        check(new Fit(100, 100, 0, 0).x(5) == 0, "fit sem tela");
        check(Keys.forChar('a') == 'a' && Keys.forChar('\n') == Keys.ENTER && Keys.forChar('é') == 0, "keys");
        check(Keys.needsShift('A') && Keys.needsShift('?') && !Keys.needsShift('1'), "shift");
        BootLog log = new BootLog();
        log.add("Run /init as ini");
        check(!log.initStarted(), "boot partido antes");
        log.add("t process\n");
        check(log.initStarted() && !log.panicked(), "boot init");
        log.add("x".repeat(1 << 19) + "Kernel panic - not syncing");
        check(log.panicked() && log.tail(5).equals("yncing".substring(1)), "panico");
    }

    static void qmp() throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        String server = "{\"QMP\": {}}\n{\"return\": {}}\n{\"event\": \"STOP\"}\n{\"return\": {}}\n{\"error\": {}}\n";
        Qmp q = new Qmp(new ByteArrayInputStream(server.getBytes()), out);
        q.execute("stop");
        check(out.toString().contains("\"stop\""), "qmp stop");
        rejects(() -> q.execute("x"), "qmp erro");
        rejects(() -> q.execute("x"), "qmp fechado");
    }

    static byte[] server(int rectW, int encoding) throws IOException {
        ByteArrayOutputStream b = new ByteArrayOutputStream();
        DataOutputStream d = new DataOutputStream(b);
        d.writeBytes("RFB 003.008\n");
        d.write(new byte[] {1, 1});
        d.writeInt(0);
        d.writeShort(2);
        d.writeShort(2);
        d.write(new byte[16]);
        d.writeInt(1);
        d.writeByte('q');
        d.write(new byte[] {0, 0});
        d.writeShort(1);
        d.writeShort(0);
        d.writeShort(0);
        d.writeShort(rectW);
        d.writeShort(1);
        d.writeInt(encoding);
        d.write(new byte[] {10, 20, 30, 0, 40, 50, 60, 0});
        return b.toByteArray();
    }

    static void rfb() throws Exception {
        final int[] got = new int[4];
        Rfb.Sink sink = new Rfb.Sink() {
            public void size(int w, int h) { got[0] = w * 100 + h; }
            public void rect(int x, int y, int w, int h, int[] p) { got[1] = p[0]; got[2] = p[1]; }
            public void frameDone() { got[3]++; }
        };
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        Rfb r = new Rfb(new ByteArrayInputStream(server(2, 0)), out, sink);
        r.handshake();
        r.readMessage();
        check(got[0] == 202 && got[1] == 0xff1e140a && got[2] == 0xff3c3228 && got[3] == 1, "rfb quadro");
        int before = out.size();
        r.pointer(1, 99, -5);
        byte[] sent = out.toByteArray();
        check(sent.length - before == 6 && sent[before] == 5 && sent[before + 3] == 1 && sent[before + 5] == 0, "rfb ponteiro preso na tela");
        for (int[] c : new int[][] {{3, 0}, {2, 16}}) {
            Rfb x = new Rfb(new ByteArrayInputStream(server(c[0], c[1])), new ByteArrayOutputStream(), sink);
            x.handshake();
            rejects(x::readMessage, "rfb retangulo/codificacao ruim");
        }
        rejects(() -> new Rfb(new ByteArrayInputStream("HTTP/1.1 200\n".getBytes()), out, sink).handshake(), "rfb nao e rfb");
    }

    static void frameStats() {
        FrameStats f = new FrameStats();
        check(f.line(5000) == null, "tempos sem quadro");
        f.add(FrameStats.RECEIVE, 2000000);
        f.add(FrameStats.RECEIVE, 4000000);
        f.pixels(100);
        f.pixels(300);
        String s = f.line(5000);
        check(s.contains("2 quadros em 5000 ms, 200 px/quadro") && s.contains("receber 3.0/4.0") && !s.contains("converter"), "tempos media e maximo: " + s);
        check(f.line(5000) == null, "tempos zerados depois do resumo");
    }

    static void qemuLine() throws Exception {
        Manifest m = Manifest.parse("{\"format\": 1, \"arch\": \"aarch64\", \"name\": \"a\", \"machine\": \"virt\", \"cpu\": \"c\","
                + " \"ram_mb\": 512, \"kernel\": \"Image\", \"initrd\": \"ramdisk.img\", \"disk\": \"rootfs.img\", \"cmdline\": \"x\","
                + " \"devices\": [\"virtio-gpu-pci\"], \"files\": {\"Image\": \"" + "0".repeat(64) + "\", \"ramdisk.img\": \""
                + "0".repeat(64) + "\", \"rootfs.img\": \"" + "0".repeat(64) + "\"}}");
        File d = new File("d");
        java.util.List<String> with = QemuCommand.run("q", m, d, d, 1, 0, 0, 0, "a", "b", new File("/dados"));
        java.util.List<String> without = QemuCommand.run("q", m, d, d, 1, 0, 0, 0, "a", "b", null);
        int at = with.indexOf("-L");
        check(at > 0 && with.get(at + 1).equals("/dados") && !without.contains("-L"), "qemu -L so com pasta de dados");
    }

    static void dataDisk(File tmp) throws Exception {
        String z = "0".repeat(64);
        String base = "{\"format\": 1, \"arch\": \"aarch64\", \"name\": \"a\", \"machine\": \"virt\", \"cpu\": \"c\","
                + " \"ram_mb\": 512, \"kernel\": \"Image\", \"initrd\": \"ramdisk.img\", \"disk\": \"rootfs.img\", \"cmdline\": \"x\","
                + " \"devices\": [\"virtio-gpu-pci\"], \"files\": {\"Image\": \"" + z + "\", \"ramdisk.img\": \"" + z
                + "\", \"rootfs.img\": \"" + z + "\"}";
        Manifest old = Manifest.parse(base + "}"), now = Manifest.parse(base + ", \"data\": 1, \"build\": 7}");
        check(!old.data && old.build == 0 && now.data && now.build == 7, "data e build opcionais");
        rejects(() -> Manifest.parse(base + ", \"data\": 2}"), "data so 0 ou 1");
        Devices devices = new Devices(new File(tmp, "dados"));
        Devices.Device d = devices.create("x", "0123456789abcdef", 0, 0, 0, "2027-01-01T00:00:00Z");
        File disk = new File(d.dir, "disk.qcow2");
        check(d.needsData(now) && !d.needsData(old) && !d.hasData(), "aparelho novo ganha disco de dados");
        org.fossstudio.emulator.core.Files.write(disk, new byte[1]);
        check(!d.needsData(now), "aparelho que ja ligou sem dados continua sem");
        rejects(() -> devices.eraseData(d.name), "sem disco de dados nao ha o que apagar");
        org.fossstudio.emulator.core.Files.write(d.dataDisk(), new byte[1]);
        d.markData();
        devices.update(d.name, "fedcba9876543210", now);
        check(!disk.exists() && d.dataDisk().isFile() && d.base().equals("fedcba9876543210"), "atualizar mantem os dados");
        rejects(() -> devices.update(d.name, "0123456789abcdef", old), "recusa sistema sem disco de dados");
        check(d.base().equals("fedcba9876543210"), "recusa nao troca a base");
        devices.eraseData(d.name);
        check(!d.dataDisk().exists() && d.hasData() && d.needsData(now), "apagar dados refaz o disco ao ligar");
    }

    public static void main(String[] args) throws Exception {
        File tmp = java.nio.file.Files.createTempDirectory("core").toFile().getCanonicalFile();
        try {
            json();
            manifestRules();
            devices(tmp);
            small();
            qmp();
            rfb();
            frameStats();
            qemuLine();
            dataDisk(tmp);
        } finally {
            org.fossstudio.emulator.core.Files.delete(tmp);
        }
        System.out.println("core: " + ok + " passaram, " + bad + " falharam");
        System.exit(bad == 0 ? 0 : 1);
    }
}
