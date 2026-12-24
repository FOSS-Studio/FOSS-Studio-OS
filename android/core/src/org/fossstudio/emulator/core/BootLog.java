// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

/** Guarda o fim do console do sistema e diz em que etapa do boot ele esta. */
public final class BootLog {
    private static final int KEEP = 1 << 18;
    private final StringBuilder tail = new StringBuilder();
    private boolean init, panic;

    public synchronized void add(String chunk) {
        // a marca pode chegar partida entre dois pedacos
        int from = Math.max(0, tail.length() - 32);
        tail.append(chunk);
        if (!init) init = tail.indexOf("as init process", from) >= 0;
        if (!panic) panic = tail.indexOf("Kernel panic", from) >= 0;
        if (tail.length() > KEEP) tail.delete(0, tail.length() - KEEP);
    }

    public synchronized boolean initStarted() { return init; }

    public synchronized boolean panicked() { return panic; }

    public synchronized String tail(int max) {
        return tail.substring(Math.max(0, tail.length() - max));
    }
}
