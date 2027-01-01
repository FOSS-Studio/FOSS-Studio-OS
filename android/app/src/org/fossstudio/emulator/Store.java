// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator;

import android.content.Context;
import android.content.SharedPreferences;

import org.fossstudio.emulator.core.BadData;
import org.fossstudio.emulator.core.Devices;
import org.fossstudio.emulator.core.Files;
import org.fossstudio.emulator.core.Osb;

import java.io.File;
import java.io.IOException;
import java.util.HashSet;
import java.util.Set;

/** Onde as coisas ficam (tudo na area privada do app) e as preferencias. */
final class Store {
    final File systems;
    final Devices devices;
    private final SharedPreferences prefs;

    Store(Context c) {
        systems = new File(c.getFilesDir(), "systems");
        devices = new Devices(new File(c.getFilesDir(), "devices"));
        prefs = c.getSharedPreferences("app", Context.MODE_PRIVATE);
    }

    /** Sistema usado pelos aparelhos novos; null se nenhum foi importado. */
    Osb.Package current() {
        String key = prefs.getString("system", null);
        if (key == null) return null;
        try {
            return Osb.open(new File(systems, key));
        } catch (IOException | BadData e) {
            return null;
        }
    }

    void setCurrent(String key) { prefs.edit().putString("system", key).apply(); }

    boolean background() { return prefs.getBoolean("background", false); }

    void setBackground(boolean v) { prefs.edit().putBoolean("background", v).apply(); }

    boolean performance() { return prefs.getBoolean("performance", false); }

    void setPerformance(boolean v) { prefs.edit().putBoolean("performance", v).apply(); }

    /** Nucleos virtuais do emulador (R-009): 1, 2 ou 4. */
    int cores() { return prefs.getInt("cores", 1); }

    void setCores(int v) { prefs.edit().putInt("cores", v).apply(); }

    /** Apaga sistemas que nenhum aparelho usa, menos o atual. */
    void collect() {
        Set<String> used = new HashSet<>();
        used.add(prefs.getString("system", ""));
        for (Devices.Device d : devices.list()) {
            try {
                used.add(d.base());
            } catch (IOException | BadData e) {
                return; // na duvida nao apaga nada
            }
        }
        File[] all = systems.listFiles();
        if (all == null) return;
        for (File f : all) {
            if (used.contains(f.getName()) || f.getName().startsWith(".")) continue;
            try {
                Files.delete(f);
            } catch (IOException e) {
                // fica para a proxima
            }
        }
    }
}
