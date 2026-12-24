// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

/** Keysyms do X, que e o que o RFB leva. O QEMU espera o Shift junto, como num teclado US. */
public final class Keys {
    public static final int BACKSPACE = 0xff08, TAB = 0xff09, ENTER = 0xff0d, ESCAPE = 0xff1b,
            LEFT = 0xff51, UP = 0xff52, RIGHT = 0xff53, DOWN = 0xff54, DELETE = 0xffff, SHIFT = 0xffe1;

    /** 0 = sem tecla para este caractere (o teclado virtual e US: so ASCII). */
    public static int forChar(int c) {
        if (c == '\n') return ENTER;
        if (c == '\t') return TAB;
        return c >= 0x20 && c <= 0x7e ? c : 0;
    }

    public static boolean needsShift(int c) {
        return (c >= 'A' && c <= 'Z') || "~!@#$%^&*()_+{}|:\"<>?".indexOf(c) >= 0;
    }
}
