// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Map;

/** O os.json de um pacote .osb. As mesmas regras de check_manifest em tools/osb.py. */
public final class Manifest {
    public static final String[] FILES = {"Image", "ramdisk.img", "rootfs.img"};
    public final String name, machine, cpu, cmdline;
    public final int ramMb;
    public final List<String> devices;
    /** O sistema sabe usar o disco de dados (FSOS-008). Pacotes antigos: false. */
    public final boolean data;
    /** Numero de commits do sistema; 0 quando o pacote nao diz. */
    public final long build;
    final Map<?, ?> hashes;

    private Manifest(String name, String machine, String cpu, int ramMb, String cmdline, List<String> devices, Map<?, ?> hashes,
            boolean data, long build) {
        this.data = data;
        this.build = build;
        this.name = name;
        this.machine = machine;
        this.cpu = cpu;
        this.ramMb = ramMb;
        this.cmdline = cmdline;
        this.devices = devices;
        this.hashes = hashes;
    }

    private static String match(Map<?, ?> m, String key, String re) throws BadData {
        Object v = m.get(key);
        if (!(v instanceof String) || !((String) v).matches(re)) throw new BadData("campo invalido: " + key);
        return (String) v;
    }

    private static long optional(Map<?, ?> m, String key, long top) throws BadData {
        if (!m.containsKey(key)) return 0;
        Object v = m.get(key);
        if (!(v instanceof Long) || (Long) v < 0 || (Long) v > top) throw new BadData("campo invalido: " + key);
        return (Long) v;
    }

    public static Manifest parse(String text) throws BadData {
        Object o = Json.parse(text);
        if (!(o instanceof Map)) throw new BadData("manifesto nao e um objeto");
        Map<?, ?> m = (Map<?, ?>) o;
        if (!Long.valueOf(1).equals(m.get("format"))) throw new BadData("formato de pacote desconhecido");
        if (!"aarch64".equals(m.get("arch"))) throw new BadData("so aarch64");
        String id = "[a-z0-9][a-z0-9._-]{0,31}";
        String name = match(m, "name", id), machine = match(m, "machine", id), cpu = match(m, "cpu", id);
        Object ram = m.get("ram_mb");
        if (!(ram instanceof Long) || (Long) ram < 256 || (Long) ram > 16384) throw new BadData("ram_mb fora de 256 a 16384");
        if (!"Image".equals(m.get("kernel")) || !"ramdisk.img".equals(m.get("initrd")) || !"rootfs.img".equals(m.get("disk")))
            throw new BadData("nome de arquivo do sistema errado");
        String cmdline = match(m, "cmdline", "[ -~]{1,512}");
        Object dev = m.get("devices");
        if (!(dev instanceof List) || ((List<?>) dev).isEmpty() || ((List<?>) dev).size() > 16) throw new BadData("devices deve ter de 1 a 16 itens");
        List<String> devices = new ArrayList<>();
        for (Object d : (List<?>) dev) {
            if (!(d instanceof String) || !((String) d).matches("virtio-[a-z0-9-]{1,32}")) throw new BadData("dispositivo nao permitido");
            devices.add((String) d);
        }
        long data = optional(m, "data", 1), build = optional(m, "build", 1_000_000_000L);
        Object files = m.get("files");
        if (!(files instanceof Map) || !((Map<?, ?>) files).keySet().equals(new HashSet<>(Arrays.asList(FILES))))
            throw new BadData("lista de arquivos errada");
        for (Object h : ((Map<?, ?>) files).values())
            if (!(h instanceof String) || !((String) h).matches("[0-9a-f]{64}")) throw new BadData("hash invalido");
        return new Manifest(name, machine, cpu, (int) (long) (Long) ram, cmdline, devices, (Map<?, ?>) files,
                data == 1, build);
    }
}
