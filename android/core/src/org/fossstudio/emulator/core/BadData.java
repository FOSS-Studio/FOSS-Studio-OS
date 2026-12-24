// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

/** Dado de fora (pacote, arquivo do aparelho, servidor) que nao passou na conferencia. */
public final class BadData extends Exception {
    private static final long serialVersionUID = 1L;

    public BadData(String why) { super(why); }
}
