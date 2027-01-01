// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.content.ComponentName;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.StatFs;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.text.InputFilter;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.Switch;
import android.widget.TextView;

import org.fossstudio.emulator.core.BadData;
import org.fossstudio.emulator.core.Devices;
import org.fossstudio.emulator.core.Files;
import org.fossstudio.emulator.core.Osb;

import java.io.File;
import java.io.FilterInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.TimeZone;

/** Telas 1 a 4, 6 e 9 do desenho: comecar, checagem, sistema, aparelho, aparelhos e ajustes. */
public final class MainActivity extends Activity {
    private static final int PICK = 1, PICK_UPDATE = 2;
    /** Aparelho que espera o .osb de "Atualizar sistema"; estatico porque a tela pode ser recriada. */
    private static String updating;
    static final String EXTRA_SETTINGS = "settings";
    /** activity-alias nao exportado: so o proprio app abre os ajustes de um aparelho. */
    static final String SETTINGS_ENTRY = "org.fossstudio.emulator.DeviceSettings";

    private enum Screen { WELCOME, CHECK, IMPORT, NEW, DEVICES, SETTINGS }

    private static Importing importing; // sobrevive a recriacao da tela

    private final Handler handler = new Handler(Looper.getMainLooper());
    private String shownState = "";

    /** Refaz a lista quando o estado do aparelho ligado muda. */
    private final Runnable watch = new Runnable() {
        @Override
        public void run() {
            if (screen == Screen.DEVICES && !shownState.equals(stateKey())) show(screen);
            handler.postDelayed(this, 500);
        }
    };

    private static String stateKey() {
        Session s = Session.get();
        return s.state() + " " + s.stopping() + " " + s.device();
    }

    private Ui ui;
    private Store store;
    private Screen screen;
    private String settingsDevice;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        ui = new Ui(this);
        store = new Store(this);
        ComponentName entry = getIntent().getComponent();
        boolean own = entry != null && SETTINGS_ENTRY.equals(entry.getClassName());
        settingsDevice = own ? getIntent().getStringExtra(EXTRA_SETTINGS) : null;
        if (settingsDevice != null) show(Screen.SETTINGS);
        else if (importing != null) show(Screen.IMPORT);
        else show(store.devices.list().isEmpty() ? Screen.WELCOME : Screen.DEVICES);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (importing != null) importing.owner = this;
        // so as telas que mostram estado de fora; refazer a do aparelho novo apagaria o que foi digitado
        if (screen == Screen.DEVICES || screen == Screen.CHECK || screen == Screen.SETTINGS) show(screen);
        handler.post(watch);
    }

    @Override
    protected void onPause() {
        handler.removeCallbacks(watch);
        super.onPause();
    }

    @Override
    public void onBackPressed() {
        if (screen == Screen.SETTINGS && settingsDevice != null) finish();
        else if (screen == Screen.SETTINGS) show(Screen.DEVICES);
        else if (screen == Screen.NEW || screen == Screen.IMPORT) show(store.devices.list().isEmpty() ? Screen.WELCOME : Screen.DEVICES);
        else if (screen == Screen.CHECK) show(Screen.WELCOME);
        else super.onBackPressed();
    }

    private void show(Screen s) {
        screen = s;
        View v;
        if (s == Screen.WELCOME) v = welcome();
        else if (s == Screen.CHECK) v = check();
        else if (s == Screen.IMPORT) v = importScreen();
        else if (s == Screen.NEW) v = newDevice();
        else if (s == Screen.SETTINGS) v = settings();
        else v = devices();
        setContentView(v);
    }

    private View welcome() {
        LinearLayout body = ui.column();
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.icon);
        LinearLayout holder = ui.line();
        holder.addView(logo, ui.dp(64), ui.dp(64));
        ui.add(body, holder, 0);
        ui.add(body, ui.title("FOSS Studio OS"), 20);
        ui.add(body, ui.muted("Um sistema livre dentro do seu celular. Sem root e sem mexer no Android."), 8);
        LinearLayout card = ui.card();
        ui.add(card, ui.row("Checar o celular", "Ver se ele dá conta", null, null), 0);
        ui.add(card, ui.row("Obter o sistema", "Um arquivo .osb", null, null), 0);
        ui.add(card, ui.row("Criar um aparelho", "Nome, tela e desempenho", null, null), 0);
        ui.add(body, card, 24);
        LinearLayout foot = ui.column();
        ui.add(foot, ui.primary("Começar", () -> show(Screen.CHECK)), 0);
        ui.add(foot, ui.secondary("Já tenho um arquivo .osb", () -> show(Screen.IMPORT)), 8);
        return ui.page(body, foot);
    }

    private ActivityManager.MemoryInfo memory() {
        ActivityManager.MemoryInfo m = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(m);
        return m;
    }

    private static String gb(long bytes) { return String.format(new Locale("pt", "BR"), "%.1f GB", bytes / 1e9); }

    private View mark(boolean ok, String bad) {
        return ok ? ui.chip("OK", Ui.OK, Ui.OK_BG) : ui.chip(bad, Ui.WARN, Ui.WARN_BG);
    }

    private View check() {
        boolean arm = false;
        for (String abi : Build.SUPPORTED_ABIS) arm |= abi.equals("arm64-v8a");
        long ram = memory().totalMem, free = new StatFs(getFilesDir().getPath()).getAvailableBytes();
        LinearLayout body = ui.column();
        ui.add(body, ui.steps(1), 0);
        ui.add(body, ui.title("Seu celular dá conta"), 20);
        if (!arm) ui.add(body, ui.text("Este aparelho não é arm64: o emulador não roda aqui.", 14, Ui.DANGER, true), 8);
        LinearLayout card = ui.card();
        ui.add(card, ui.row("Processador arm64", Build.SUPPORTED_ABIS[0], mark(arm, "Não"), null), 0);
        ui.add(card, ui.row("Android 10 ou mais novo", "Android " + Build.VERSION.RELEASE, mark(true, ""), null), 0);
        ui.add(card, ui.row("Memória", gb(ram), mark(ram >= 3_500_000_000L, "Pouca"), null), 0);
        ui.add(card, ui.row("Espaço livre", gb(free), mark(free >= 3_000_000_000L, "Pouco"), null), 0);
        ui.add(body, card, 16);
        LinearLayout bg = ui.card();
        ui.add(bg, ui.row("Liberar segundo plano", "O Android pode encerrar o aparelho para poupar bateria. Toque para ajustar.",
                ui.text("›", 22, Ui.MUTED, false), () -> startActivity(new Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS))), 0);
        ui.add(body, bg, 12);
        LinearLayout foot = ui.column();
        if (arm) ui.add(foot, ui.primary("Continuar", () -> show(store.current() == null ? Screen.IMPORT : Screen.NEW)), 0);
        return ui.page(body, foot);
    }

    private View importScreen() {
        LinearLayout body = ui.column();
        ui.add(body, ui.steps(2), 0);
        ui.add(body, ui.title("Obter o sistema"), 20);
        ui.add(body, ui.muted("Escolha o arquivo .osb. Ele é conferido antes de ser usado."), 8);
        LinearLayout card = ui.card();
        if (importing != null) {
            ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
            bar.setMax(100);
            TextView label = ui.text("Abrindo…", 15, Ui.TEXT, true);
            importing.bar = bar;
            importing.label = label;
            ui.add(card, label, 8);
            ui.add(card, bar, 8);
            ui.add(card, ui.secondary("Cancelar", () -> {
                if (importing != null) importing.cancel = true;
            }), 8);
        } else {
            ui.add(card, ui.row("Usar um arquivo .osb", "Abra só arquivos em que você confia.", ui.text("›", 22, Ui.MUTED, false), this::pick), 0);
        }
        ui.add(body, card, 16);
        return ui.page(body, null);
    }

    private void pick() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        startActivityForResult(i, PICK);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if ((request != PICK && request != PICK_UPDATE) || result != RESULT_OK || data == null || data.getData() == null || importing != null) return;
        if (request == PICK_UPDATE && updating == null) return;
        importing = new Importing(this, data.getData(), request == PICK_UPDATE ? updating : null);
        importing.start();
        show(Screen.IMPORT);
    }

    private static final class Importing extends Thread {
        volatile MainActivity owner;
        volatile boolean cancel;
        ProgressBar bar;
        TextView label;
        private final Uri uri;
        private final Store store;
        private final android.content.ContentResolver resolver;
        private long total, done;
        private int shown = -1;

        /** null = importar para os aparelhos novos. */
        private final String update;

        Importing(MainActivity a, Uri uri, String update) {
            this.update = update;
            owner = a;
            this.uri = uri;
            store = new Store(a.getApplicationContext());
            resolver = a.getApplicationContext().getContentResolver();
        }

        private void progress(int n) throws IOException {
            if (cancel) throw new IOException("cancelado");
            done += n;
            int pct = total > 0 ? (int) Math.min(100, done * 100 / total) : 0;
            if (pct == shown) return;
            shown = pct;
            MainActivity a = owner;
            a.runOnUiThread(() -> {
                if (bar == null) return;
                bar.setProgress(pct);
                label.setText("Conferindo e extraindo · " + pct + "%");
            });
        }

        @Override
        public void run() {
            String error = null;
            Osb.Package done = null;
            try {
                try (Cursor c = resolver.query(uri, new String[] {OpenableColumns.SIZE}, null, null, null)) {
                    if (c != null && c.moveToFirst() && !c.isNull(0)) total = c.getLong(0);
                }
                store.systems.mkdirs();
                long room = new StatFs(store.systems.getPath()).getAvailableBytes() - 300_000_000L;
                try (InputStream raw = resolver.openInputStream(uri)) {
                    if (raw == null) throw new IOException("não consegui abrir o arquivo");
                    InputStream counted = new FilterInputStream(raw) {
                        @Override
                        public int read() throws IOException {
                            int b = super.read();
                            if (b >= 0) progress(1);
                            return b;
                        }

                        @Override
                        public int read(byte[] b, int off, int len) throws IOException {
                            int n = super.read(b, off, len);
                            if (n > 0) progress(n);
                            return n;
                        }
                    };
                    Osb.Package p = Osb.unpack(counted, store.systems, room);
                    done = p;
                    if (update == null) {
                        store.setCurrent(p.key);
                        store.collect();
                    }
                }
            } catch (IOException | BadData | SecurityException e) {
                error = cancel ? "" : e.getMessage();
            }
            final String why = error;
            final Osb.Package got = done;
            owner.runOnUiThread(() -> {
                MainActivity a = owner;
                importing = null;
                if (a.isDestroyed()) return;
                if (why == null && update != null) a.applyUpdate(update, got);
                else if (why == null) a.show(Screen.NEW);
                else {
                    a.show(Screen.IMPORT);
                    if (!why.isEmpty()) a.message("Não usei este arquivo", why);
                }
            });
        }
    }

    /** "Atualizar sistema" e "Apagar dados" (UD-04, UD-05): so para aparelho com disco de dados e desligado. */
    private void dataButtons(LinearLayout into, Devices.Device d) {
        if (!d.hasData()) return;
        ui.add(into, ui.secondary("Atualizar sistema", () -> {
            if (isOn(d.name)) return;
            updating = d.name;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            startActivityForResult(i, PICK_UPDATE);
        }), 8);
        ui.add(into, ui.button("Apagar dados", Ui.DANGER, Ui.DANGER_BG, 0, () -> new AlertDialog.Builder(this)
                .setTitle("Apagar os dados de \"" + d.title + "\"?")
                .setMessage("Apps instalados e arquivos são perdidos. O sistema continua.")
                .setNegativeButton("Cancelar", null).setPositiveButton("Apagar", (x, w) -> {
                    if (isOn(d.name)) return;
                    try {
                        store.devices.eraseData(d.name);
                        show(screen);
                    } catch (IOException | BadData e) {
                        message("Não apaguei", e.getMessage());
                    }
                }).show()), 8);
    }

    private boolean isOn(String name) {
        Session s = Session.get();
        if (!s.active() || !name.equals(s.device())) return false;
        message("O aparelho está ligado", "Desligue antes.");
        return true;
    }

    private void applyUpdate(String name, Osb.Package system) {
        show(Screen.DEVICES);
        if (!system.manifest.data) {
            store.collect();
            message("Não atualizei", "Este sistema é antigo e não enxergaria os seus dados.");
            return;
        }
        long now = 0;
        try {
            now = Osb.open(new File(store.systems, store.devices.load(name).base())).manifest.build;
        } catch (IOException | BadData e) {
            // sem o sistema antigo nao ha o que comparar
        }
        Runnable apply = () -> {
            if (isOn(name)) return;
            try {
                store.devices.update(name, system.key, system.manifest);
                store.collect();
                show(Screen.DEVICES);
                message("Sistema atualizado", "Os dados foram mantidos.");
            } catch (IOException | BadData e) {
                message("Não atualizei", e.getMessage());
            }
        };
        if (system.manifest.build >= now) apply.run();
        else new AlertDialog.Builder(this).setTitle("Voltar para um sistema mais antigo?")
                .setMessage("Os seus dados podem não abrir nele.")
                .setNegativeButton("Cancelar", (d, w) -> store.collect())
                .setOnCancelListener(d -> store.collect())
                .setPositiveButton("Continuar", (d, w) -> apply.run()).show();
    }

    private void message(String title, String text) {
        new AlertDialog.Builder(this).setTitle(title).setMessage(text).setPositiveButton("OK", null).show();
    }

    /** Fila de opcoes em que uma fica marcada. */
    private View choices(String[] labels, int[] picked) {
        LinearLayout l = ui.column();
        TextView[] items = new TextView[labels.length];
        for (int k = 0; k < labels.length; k++) {
            final int i = k;
            items[k] = ui.button(labels[k], Ui.TEXT, Ui.SURFACE, Ui.LINE, () -> {});
            ui.add(l, items[k], 8);
            items[k].setOnClickListener(v -> {
                picked[0] = i;
                for (int j = 0; j < items.length; j++) mark(items[j], j == i);
            });
            mark(items[k], k == picked[0]);
        }
        return l;
    }

    private void mark(TextView t, boolean on) {
        t.setBackground(ui.shape(on ? Ui.ACCENT_SOFT : Ui.SURFACE, 16, on ? Ui.ACCENT : Ui.LINE));
        t.setTextColor(on ? Ui.ACCENT : Ui.TEXT);
        t.setSelected(on);
    }

    private View newDevice() {
        final Osb.Package sys = store.current();
        if (sys == null) return importScreen();
        LinearLayout body = ui.column();
        ui.add(body, ui.steps(3), 0);
        ui.add(body, ui.title("Seu aparelho"), 20);
        ui.add(body, ui.heading("Nome"), 16);
        EditText name = new EditText(this);
        name.setText("Meu aparelho");
        name.setSingleLine();
        name.setSelectAllOnFocus(true);
        name.setFilters(new InputFilter[] {new InputFilter.LengthFilter(40)});
        name.setBackground(ui.shape(Ui.SURFACE, 16, Ui.LINE));
        name.setPadding(ui.dp(16), ui.dp(14), ui.dp(16), ui.dp(14));
        ui.add(body, name, 8);
        ui.add(body, ui.heading("Tela"), 20);
        final int[] screenPick = {0}, speed = {0};
        ui.add(body, choices(new String[] {"Este celular", "480 × 800", "1280 × 800"}, screenPick), 0);
        ui.add(body, ui.heading("Desempenho"), 20);
        ui.add(body, choices(new String[] {"Automático", "Leve"}, speed), 0);
        LinearLayout foot = ui.column();
        ui.add(foot, ui.primary("Criar e ligar", () -> {
            DisplayMetrics dm = new DisplayMetrics();
            getWindowManager().getDefaultDisplay().getRealMetrics(dm);
            int w = 480, h = 800;
            if (screenPick[0] == 0) {
                // a proporcao deste celular com a largura reduzida: emular a resolucao cheia e lento demais
                int shortSide = Math.min(dm.widthPixels, dm.heightPixels), longSide = Math.max(dm.widthPixels, dm.heightPixels);
                h = Math.min(4096, (int) (480L * longSide / shortSide) & ~1);
            } else if (screenPick[0] == 2) {
                w = 1280;
            }
            // Automatico: o do pacote, mas 1 GB quando ele passaria de um terco da memoria do celular
            boolean light = speed[0] == 1 || memory().totalMem / 3 < sys.manifest.ramMb * 1_000_000L;
            int ram = light ? Math.min(1024, sys.manifest.ramMb) : 0;
            try {
                SimpleDateFormat iso = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.ROOT);
                iso.setTimeZone(TimeZone.getTimeZone("UTC"));
                start(store.devices.create(name.getText().toString(), sys.key, w, h, ram, iso.format(new Date())));
            } catch (IOException | BadData e) {
                message("Não criei o aparelho", e.getMessage());
            }
        }), 0);
        return ui.page(body, foot);
    }

    private void start(Devices.Device d) {
        Session s = Session.get();
        if (s.active() && !d.name.equals(s.device())) {
            message("Um aparelho por vez", "Desligue \"" + s.title() + "\" antes de ligar outro.");
            return;
        }
        s.start(this, d);
        startForegroundService(new Intent(this, EmulatorService.class));
        screen = Screen.DEVICES;
        startActivity(new Intent(this, RunActivity.class));
    }

    private View devices() {
        LinearLayout body = ui.column();
        LinearLayout head = ui.line();
        head.addView(ui.title("Aparelhos"), new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        head.addView(ui.button("Ajustes", Ui.TEXT, Ui.SURFACE, Ui.LINE, () -> show(Screen.SETTINGS)));
        ui.add(body, head, 0);
        List<Devices.Device> list = store.devices.list();
        Session s = Session.get();
        for (Devices.Device d : list) {
            boolean mine = s.active() && d.name.equals(s.device());
            boolean paused = mine && s.state() == Session.State.PAUSED;
            boolean closing = mine && s.stopping();
            LinearLayout card = ui.card();
            card.setPadding(ui.dp(16), ui.dp(16), ui.dp(16), ui.dp(16));
            View chip = !mine ? ui.chip("Desligado", Ui.MUTED, Ui.BG)
                    : closing ? ui.chip("Desligando", Ui.WARN, Ui.WARN_BG)
                    : paused ? ui.chip("Pausado", Ui.WARN, Ui.WARN_BG) : ui.chip("Rodando", Ui.OK, Ui.OK_BG);
            String screenSize = d.width != 0 ? d.width + " × " + d.height + " · " : "";
            ui.add(card, ui.row(d.title, screenSize + gb(Files.size(d.dir)) + " no disco", chip, null), 0);
            if (!closing) ui.add(card, ui.primary(mine ? "Continuar" : "Ligar", () -> {
                if (mine) startActivity(new Intent(this, RunActivity.class));
                else start(d);
            }), 8);
            if (!mine) dataButtons(card, d);
            // F-011: apagar sem precisar ligar o aparelho
            if (!mine) ui.add(card, ui.button("Apagar", Ui.DANGER, Ui.DANGER_BG, 0, () -> confirmDelete(d.name, d.title)), 8);
            ui.add(body, card, 16);
        }
        if (!list.isEmpty()) ui.add(body, ui.muted("Um liga por vez. Cada um guarda os próprios dados."), 16);
        shownState = stateKey();
        LinearLayout foot = ui.column();
        ui.add(foot, ui.secondary("Novo aparelho", () -> show(store.current() == null ? Screen.IMPORT : Screen.NEW)), 0);
        return ui.page(body, foot);
    }

    private Switch toggle(boolean on, java.util.function.Consumer<Boolean> change) {
        Switch w = new Switch(this);
        w.setChecked(on);
        w.setOnCheckedChangeListener((b, v) -> change.accept(v));
        return w;
    }

    private void chooseCores(TextView shown) {
        final int[] options = {1, 2, 4};
        new AlertDialog.Builder(this).setTitle("Núcleos do emulador")
                .setItems(new String[] {"1", "2", "4"}, (d, i) -> {
                    store.setCores(options[i]);
                    shown.setText(String.valueOf(options[i]));
                }).show();
    }

    private View settings() {
        LinearLayout body = ui.column();
        ui.add(body, ui.title("Ajustes"), 0);
        LinearLayout a = ui.card();
        Switch net = toggle(false, v -> {});
        net.setEnabled(false);
        ui.add(a, ui.row("Internet no sistema", "Ainda não disponível. O sistema roda sem rede.", net, null), 0);
        ui.add(a, ui.row("Continuar em segundo plano", "Sem isto o aparelho pausa quando você sai.", toggle(store.background(), store::setBackground), null), 0);
        ui.add(a, ui.row("Mostrar desempenho", "Quadros por segundo e tempo ligado.", toggle(store.performance(), store::setPerformance), null), 0);
        final TextView cores = ui.text(String.valueOf(store.cores()), 17, Ui.ACCENT, true);
        ui.add(a, ui.row("Núcleos do emulador", "Vale ao ligar o aparelho. Mais núcleos deixam a inicialização mais lenta.", cores,
                () -> chooseCores(cores)), 0);
        ui.add(body, a, 16);
        LinearLayout b = ui.card();
        ui.add(b, ui.row("Importar outro sistema", "Vale para os aparelhos novos. Os atuais ficam como estão.", null, () -> show(Screen.IMPORT)), 0);
        ui.add(b, ui.row("Compartilhar registros", "O fim do console do último aparelho ligado.", null, () -> share(this)), 0);
        ui.add(b, ui.row("Sobre e licenças", null, null, () -> message("FOSS Studio OS",
                "Emulador do FOSS Studio OS.\n\nO QEMU é software livre sob a GPL versão 2; quem distribui este app com o QEMU "
                + "deve oferecer o código-fonte dele.")), 0);
        ui.add(body, b, 12);
        LinearLayout foot = ui.column();
        if (settingsDevice != null) {
            try {
                dataButtons(foot, store.devices.load(settingsDevice));
            } catch (IOException | BadData e) {
                // aparelho ja apagado
            }
        }
        if (settingsDevice != null) ui.add(foot, ui.button("Apagar este aparelho", Ui.DANGER, Ui.DANGER_BG, 0, () -> confirmDelete(settingsDevice, null)), 0);
        return ui.page(body, foot);
    }

    static void share(Activity a) {
        String log = Session.get().log().tail(60_000);
        if (log.isEmpty()) log = Session.get().error();
        Intent i = new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, log);
        a.startActivity(Intent.createChooser(i, "Compartilhar registro"));
    }

    /** title null = o aparelho dos ajustes abertos agora. */
    private void confirmDelete(String name, String title) {
        new AlertDialog.Builder(this).setTitle(title == null ? "Apagar este aparelho?" : "Apagar \"" + title + "\"?")
                .setMessage("Tudo o que ele guardou é perdido.")
                .setNegativeButton("Cancelar", null).setPositiveButton("Apagar", (d, w) -> {
                    Session s = Session.get();
                    if (s.active() && name.equals(s.device())) {
                        message("O aparelho está ligado", "Desligue antes de apagar.");
                        return;
                    }
                    try {
                        store.devices.remove(name);
                        store.collect();
                    } catch (IOException | BadData e) {
                        message("Não apaguei", e.getMessage());
                        return;
                    }
                    if (title != null) {
                        show(store.devices.list().isEmpty() ? Screen.WELCOME : Screen.DEVICES);
                        return;
                    }
                    startActivity(new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_NEW_TASK));
                    finish();
                }).show();
    }
}
