// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;

/**
 * Aparelhos virtuais, no mesmo formato do tools/osb.py: raiz/nome/device.json, "base" (chave do sistema) e
 * disk.qcow2. "title" e o nome que a pessoa escreveu; o osb.py ignora esse campo.
 */
public final class Devices {
    private static final String NAME = "[a-z0-9][a-z0-9_-]{0,31}";

    public static final class Device {
        public final String name, title;
        public final File dir;
        /** 0 quando o perfil nao diz. */
        public final int ramMb, width, height;

        Device(String name, String title, File dir, int ramMb, int width, int height) {
            this.name = name;
            this.title = title;
            this.dir = dir;
            this.ramMb = ramMb;
            this.width = width;
            this.height = height;
        }

        public File dataDisk() { return new File(dir, "data.qcow2"); }

        /** Os dados ficam num disco separado (a marca continua depois de "Apagar dados"). */
        public boolean hasData() { return new File(dir, "data.on").isFile() || dataDisk().isFile(); }

        /** Criar o disco de dados antes de ligar? Aparelho que ja ligou sem ele continua sem (UD-09). */
        public boolean needsData(Manifest m) {
            return m.data && !dataDisk().exists() && (hasData() || !new File(dir, "disk.qcow2").exists());
        }

        public void markData() throws IOException { Files.write(new File(dir, "data.on"), new byte[0]); }

        public String base() throws IOException, BadData {
            return new String(Files.read(new File(dir, "base"), 128), StandardCharsets.US_ASCII).trim();
        }
    }

    private final File root;

    public Devices(File root) { this.root = root; }

    public static String slug(String title) {
        String s = Normalizer.normalize(title, Normalizer.Form.NFD).replaceAll("\\p{M}+", "")
                .toLowerCase(java.util.Locale.ROOT).replaceAll("[^a-z0-9_]+", "-").replaceAll("^[-_]+|-+$", "");
        if (s.length() > 28) s = s.substring(0, 28).replaceAll("-+$", "");
        return s.isEmpty() ? "aparelho" : s;
    }

    private String freeName(String title) {
        String base = slug(title), name = base;
        for (int k = 2; new File(root, name).exists(); k++) name = base + "-" + k;
        return name;
    }

    private static void checkSize(int w, int h) throws BadData {
        if (w < 64 || w > 4096 || h < 64 || h > 4096) throw new BadData("tamanho de tela fora de 64 a 4096");
    }

    private static void checkRam(long ram) throws BadData {
        if (ram < 256 || ram > 16384) throw new BadData("ram do aparelho fora de 256 a 16384");
    }

    /** width/height 0 = tela padrao do QEMU; ramMb 0 = a do pacote. */
    public Device create(String title, String baseKey, int width, int height, int ramMb, String created) throws IOException, BadData {
        title = title.trim();
        if (title.isEmpty() || title.length() > 40) throw new BadData("o nome deve ter de 1 a 40 letras");
        List<String> profile = new ArrayList<>();
        if (ramMb != 0) {
            checkRam(ramMb);
            profile.add("\"ram_mb\": " + ramMb);
        }
        if (width != 0 || height != 0) {
            checkSize(width, height);
            profile.add("\"size\": [" + width + ", " + height + "]");
        }
        if (!root.isDirectory() && !root.mkdirs()) throw new IOException("nao criei " + root);
        String name = freeName(title);
        File dir = new File(root, name);
        if (!dir.mkdir()) throw new IOException("nao criei " + dir);
        String json = "{\"created\": " + Json.quote(created) + ", \"format\": 1, \"name\": " + Json.quote(name)
                + ", \"profile\": {" + String.join(", ", profile) + "}, \"title\": " + Json.quote(title) + "}\n";
        Files.write(new File(dir, "base"), (baseKey + "\n").getBytes(StandardCharsets.US_ASCII));
        Files.write(new File(dir, "device.json"), json.getBytes(StandardCharsets.UTF_8));
        return load(name);
    }

    public Device load(String name) throws IOException, BadData {
        if (!name.matches(NAME)) throw new BadData("nome de aparelho invalido");
        File dir = new File(root, name);
        Object o = Json.parse(new String(Files.read(new File(dir, "device.json"), 1 << 16), StandardCharsets.UTF_8));
        if (!(o instanceof Map)) throw new BadData("device.json errado");
        Map<?, ?> j = (Map<?, ?>) o;
        if (!Long.valueOf(1).equals(j.get("format")) || !name.equals(j.get("name")) || !(j.get("profile") instanceof Map))
            throw new BadData("device.json errado");
        Map<?, ?> p = (Map<?, ?>) j.get("profile");
        for (Object k : p.keySet()) if (!"ram_mb".equals(k) && !"size".equals(k)) throw new BadData("perfil do aparelho invalido");
        int ram = 0, w = 0, h = 0;
        if (p.containsKey("ram_mb")) {
            if (!(p.get("ram_mb") instanceof Long)) throw new BadData("ram do aparelho invalida");
            checkRam((Long) p.get("ram_mb"));
            ram = (int) (long) (Long) p.get("ram_mb");
        }
        if (p.containsKey("size")) {
            Object z = p.get("size");
            if (!(z instanceof List) || ((List<?>) z).size() != 2 || !(((List<?>) z).get(0) instanceof Long) || !(((List<?>) z).get(1) instanceof Long))
                throw new BadData("tela do aparelho invalida");
            long lw = (Long) ((List<?>) z).get(0), lh = (Long) ((List<?>) z).get(1);
            if (lw > 4096 || lh > 4096) throw new BadData("tamanho de tela fora de 64 a 4096");
            w = (int) lw;
            h = (int) lh;
            checkSize(w, h);
        }
        String title = j.get("title") instanceof String ? (String) j.get("title") : name;
        return new Device(name, title, dir, ram, w, h);
    }

    /** Em ordem de nome; pasta sem device.json valido nao aparece. */
    public List<Device> list() {
        String[] names = root.list();
        List<Device> out = new ArrayList<>();
        if (names == null) return out;
        Arrays.sort(names);
        for (String n : names) {
            try {
                out.add(load(n));
            } catch (IOException | BadData e) {
                // nao e um aparelho
            }
        }
        return out;
    }

    /** Troca o sistema sem tocar nos dados. O aparelho tem de estar desligado. */
    public void update(String name, String key, Manifest system) throws IOException, BadData {
        Device d = load(name);
        if (!d.hasData()) throw new BadData("este aparelho nao tem disco de dados separado");
        if (!system.data) throw new BadData("este sistema nao sabe usar o disco de dados");
        d.markData();
        // o disco do sistema sai primeiro: se faltar energia no meio, ele e refeito sobre a base antiga
        Files.delete(new File(d.dir, "disk.qcow2"));
        File part = new File(d.dir, "base.part");
        Files.write(part, (key + "\n").getBytes(StandardCharsets.US_ASCII));
        if (!part.renameTo(new File(d.dir, "base"))) throw new IOException("nao troquei o sistema do aparelho");
    }

    /** O disco novo, em branco, e criado ao ligar. */
    public void eraseData(String name) throws IOException, BadData {
        Device d = load(name);
        if (!d.hasData()) throw new BadData("este aparelho nao tem disco de dados separado");
        d.markData();
        Files.delete(d.dataDisk());
    }

    public void remove(String name) throws IOException, BadData {
        Files.delete(load(name).dir);
    }
}
