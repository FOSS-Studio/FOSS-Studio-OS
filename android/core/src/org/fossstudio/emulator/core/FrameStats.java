// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.util.Locale;

/** Onde vai o tempo de cada quadro no app (R-009). Somado por varias threads; line() resume e zera. */
public final class FrameStats {
    public static final int RECEIVE = 0, CONVERT = 1, COPY = 2, WAIT = 3, DRAW = 4, SCREEN = 5;
    private static final String[] NAMES = {"receber", "converter", "copiar", "esperar", "desenhar", "tela"};
    private final long[] sum = new long[NAMES.length], max = new long[NAMES.length];
    private final int[] count = new int[NAMES.length];
    private long pixels;

    public synchronized void add(int stage, long nanos) {
        sum[stage] += nanos;
        max[stage] = Math.max(max[stage], nanos);
        count[stage]++;
    }

    public synchronized void pixels(int n) { pixels += n; }

    /** "media/max" em ms por etapa; null se nenhum quadro chegou. */
    public synchronized String line(long periodMs) {
        int frames = count[RECEIVE];
        String out = null;
        if (frames > 0) {
            StringBuilder b = new StringBuilder("app: tela: " + frames + " quadros em " + periodMs + " ms, "
                    + pixels / frames + " px/quadro, ms media/max:");
            for (int k = 0; k < NAMES.length; k++)
                if (count[k] > 0)
                    b.append(String.format(Locale.ROOT, " %s %.1f/%.1f", NAMES[k], sum[k] / 1e6 / count[k], max[k] / 1e6));
            out = b.toString();
        }
        for (int k = 0; k < NAMES.length; k++) {
            sum[k] = max[k] = 0;
            count[k] = 0;
        }
        pixels = 0;
        return out;
    }
}
