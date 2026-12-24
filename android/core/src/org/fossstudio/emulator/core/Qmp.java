// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Map;

/** QMP do QEMU: so comandos sem argumento (stop, cont, quit). */
public final class Qmp {
    private final InputStream in;
    private final OutputStream out;

    public Qmp(InputStream in, OutputStream out) throws IOException, BadData {
        this.in = in;
        this.out = out;
        Map<?, ?> hello = line();
        if (!hello.containsKey("QMP")) throw new BadData("nao e um QMP");
        execute("qmp_capabilities");
    }

    private Map<?, ?> line() throws IOException, BadData {
        java.io.ByteArrayOutputStream b = new java.io.ByteArrayOutputStream();
        for (int c; (c = in.read()) != '\n';) {
            if (c < 0) throw new IOException("o QEMU fechou o canal");
            if (b.size() > 1 << 16) throw new BadData("resposta grande demais");
            b.write(c);
        }
        Object o = Json.parse(new String(b.toByteArray(), StandardCharsets.UTF_8).trim());
        if (!(o instanceof Map)) throw new BadData("resposta invalida");
        return (Map<?, ?>) o;
    }

    public synchronized void execute(String command) throws IOException, BadData {
        out.write(("{\"execute\": " + Json.quote(command) + "}\n").getBytes(StandardCharsets.US_ASCII));
        out.flush();
        for (int k = 0; k < 64; k++) {
            Map<?, ?> r = line();
            if (r.containsKey("return")) return;
            if (r.containsKey("error")) throw new BadData("o QEMU recusou " + command);
        }
        throw new BadData("sem resposta para " + command);
    }
}
