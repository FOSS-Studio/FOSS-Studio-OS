// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.HashMap;
import java.util.Map;
import java.util.zip.GZIPInputStream;

/**
 * Abre um pacote .osb (tar.gz) vindo de fora: so os quatro arquivos, so arquivos comuns, tamanho limitado
 * e hash conferido. Fica em raiz/&lt;16 hex do manifesto&gt;, como o cache do tools/osb.py.
 */
public final class Osb {
    public static final String MANIFEST = "os.json";
    private static final int MAX_MANIFEST = 1 << 16;

    public static final class Package {
        public final File dir;
        public final String key;
        public final Manifest manifest;

        Package(File dir, String key, Manifest manifest) {
            this.dir = dir;
            this.key = key;
            this.manifest = manifest;
        }
    }

    public static String hex(byte[] b) {
        StringBuilder s = new StringBuilder();
        for (byte x : b) s.append(String.format("%02x", x & 0xff));
        return s.toString();
    }

    private static MessageDigest sha() {
        try {
            return MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException e) {
            throw new AssertionError(e);
        }
    }

    /** Le um pacote ja extraido (raiz/chave com o .ok). */
    public static Package open(File dir) throws IOException, BadData {
        if (!new File(dir, ".ok").isFile()) throw new BadData("sistema incompleto");
        byte[] raw = Files.read(new File(dir, MANIFEST), MAX_MANIFEST);
        return new Package(dir, dir.getName(), Manifest.parse(new String(raw, StandardCharsets.UTF_8)));
    }

    /** maxBytes limita o total extraido (o espaco que se aceita gastar). */
    public static Package unpack(InputStream osb, File root, long maxBytes) throws IOException, BadData {
        if (!root.isDirectory() && !root.mkdirs()) throw new IOException("nao criei " + root);
        File tmp = new File(root, ".tmp");
        Files.delete(tmp);
        if (!tmp.mkdir()) throw new IOException("nao criei " + tmp);
        try {
            Map<String, String> hashes = new HashMap<>();
            byte[] raw = null;
            InputStream in = new GZIPInputStream(osb, 1 << 16);
            byte[] head = new byte[512], buf = new byte[1 << 16];
            long total = 0;
            for (;;) {
                if (!fill(in, head, 512)) throw new BadData("pacote cortado");
                if (empty(head)) break;
                checkSum(head);
                String name = field(head, 0, 100);
                if (head[156] != '0' && head[156] != 0) throw new BadData("so arquivos comuns: " + name);
                if (!field(head, 345, 155).isEmpty()) throw new BadData("caminho nao permitido");
                long size = octal(head, 124, 12);
                boolean isManifest = name.equals(MANIFEST);
                boolean known = isManifest;
                for (String f : Manifest.FILES) known |= f.equals(name);
                if (!known) throw new BadData("arquivo fora do manifesto: " + name);
                if (hashes.containsKey(name)) throw new BadData("arquivo repetido: " + name);
                if (isManifest && size > MAX_MANIFEST) throw new BadData("manifesto grande demais");
                total += size;
                if (total > maxBytes) throw new BadData("o sistema nao cabe no espaco livre");
                MessageDigest md = sha();
                ByteArrayOutputStream mem = isManifest ? new ByteArrayOutputStream() : null;
                try (OutputStream out = isManifest ? mem : new FileOutputStream(new File(tmp, name))) {
                    for (long left = size; left > 0;) {
                        int n = in.read(buf, 0, (int) Math.min(buf.length, left));
                        if (n < 0) throw new BadData("pacote cortado");
                        md.update(buf, 0, n);
                        out.write(buf, 0, n);
                        left -= n;
                    }
                }
                if (isManifest) raw = mem.toByteArray();
                hashes.put(name, hex(md.digest()));
                int pad = (int) ((512 - size % 512) % 512);
                if (!fill(in, head, pad)) throw new BadData("pacote cortado");
            }
            if (hashes.size() != Manifest.FILES.length + 1) throw new BadData("faltam arquivos no pacote");
            // o resto e enchimento do tar; ler ate o fim confere o CRC do gzip
            for (long extra = 0; in.read(buf) >= 0;) if ((extra += buf.length) > 1L << 30) throw new BadData("sobra demais no pacote");
            Manifest m = Manifest.parse(new String(raw, StandardCharsets.UTF_8));
            for (String f : Manifest.FILES)
                if (!hashes.get(f).equals(m.hashes.get(f))) throw new BadData("hash nao confere: " + f);
            String key = hashes.get(MANIFEST).substring(0, 16);
            Files.write(new File(tmp, MANIFEST), raw);
            Files.write(new File(tmp, ".ok"), (key + "\n").getBytes(StandardCharsets.US_ASCII));
            File dest = new File(root, key);
            // um sistema ja extraido e completo fica como esta: pode haver aparelho rodando em cima dele
            if (!new File(dest, ".ok").isFile()) {
                Files.delete(dest);
                if (!tmp.renameTo(dest)) throw new IOException("nao movi o sistema para " + dest);
            }
            return new Package(dest, key, m);
        } finally {
            Files.delete(tmp);
        }
    }

    private static boolean fill(InputStream in, byte[] b, int len) throws IOException {
        for (int off = 0; off < len;) {
            int n = in.read(b, off, len - off);
            if (n < 0) return false;
            off += n;
        }
        return true;
    }

    private static boolean empty(byte[] b) {
        for (byte x : b) if (x != 0) return false;
        return true;
    }

    private static String field(byte[] h, int off, int len) {
        int n = 0;
        while (n < len && h[off + n] != 0) n++;
        return new String(h, off, n, StandardCharsets.UTF_8);
    }

    private static long octal(byte[] h, int off, int len) throws BadData {
        String t = field(h, off, len).trim();
        if (!t.matches("[0-7]{1,12}")) throw new BadData("cabecalho tar invalido");
        return Long.parseLong(t, 8);
    }

    private static void checkSum(byte[] h) throws BadData {
        long sum = 0;
        for (int k = 0; k < 512; k++) sum += (k >= 148 && k < 156) ? ' ' : h[k] & 0xff;
        if (sum != octal(h, 148, 8)) throw new BadData("cabecalho tar corrompido");
    }
}
