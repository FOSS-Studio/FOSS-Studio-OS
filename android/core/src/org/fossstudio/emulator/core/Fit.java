// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

/** Encaixa a tela do sistema na area do app sem deformar e converte o toque de volta. */
public final class Fit {
    public final float scale, left, top;
    private final int guestW, guestH;

    public Fit(int viewW, int viewH, int guestW, int guestH) {
        this.guestW = guestW;
        this.guestH = guestH;
        scale = guestW > 0 && guestH > 0 ? Math.min((float) viewW / guestW, (float) viewH / guestH) : 0;
        left = (viewW - guestW * scale) / 2;
        top = (viewH - guestH * scale) / 2;
    }

    public int x(float viewX) { return clamp((viewX - left) / scale, guestW); }

    public int y(float viewY) { return clamp((viewY - top) / scale, guestH); }

    public boolean inside(float vx, float vy) {
        return vx >= left && vy >= top && vx < left + guestW * scale && vy < top + guestH * scale;
    }

    private static int clamp(float v, int size) {
        return v < 0 || Float.isNaN(v) ? 0 : v >= size ? Math.max(size - 1, 0) : (int) v;
    }
}
