// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public final class Files {
    public static byte[] read(File f, int max) throws IOException, BadData {
        if (f.length() > max) throw new BadData("arquivo grande demais: " + f.getName());
        try (InputStream in = new FileInputStream(f)) {
            byte[] b = new byte[(int) f.length()];
            for (int off = 0; off < b.length;) {
                int n = in.read(b, off, b.length - off);
                if (n < 0) throw new BadData("arquivo cortado: " + f.getName());
                off += n;
            }
            return b;
        }
    }

    public static void write(File f, byte[] data) throws IOException {
        try (OutputStream out = new FileOutputStream(f)) {
            out.write(data);
        }
    }

    private static boolean isLink(File f) throws IOException {
        File parent = f.getAbsoluteFile().getParentFile();
        File here = parent == null ? f : new File(parent.getCanonicalFile(), f.getName());
        return !here.getCanonicalFile().equals(here.getAbsoluteFile());
    }

    /** Apaga a arvore sem seguir link simbolico (apaga o link, nao o destino). */
    public static void delete(File f) throws IOException {
        if (!isLink(f)) {
            File[] kids = f.listFiles();
            if (kids != null) for (File k : kids) delete(k);
        }
        if (!f.delete() && f.exists()) throw new IOException("nao apaguei " + f);
    }

    /** Bytes ocupados de fato nao sao portaveis em Java; soma os tamanhos dos arquivos. */
    public static long size(File f) {
        File[] kids = f.listFiles();
        if (kids == null) return f.length();
        long s = 0;
        for (File k : kids) s += size(k);
        return s;
    }
}
