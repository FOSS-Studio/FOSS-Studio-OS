// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator;

import org.fossstudio.emulator.core.FrameStats;
import android.view.FrameMetrics;
import android.util.Log;
import android.os.SystemClock;
import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.app.Dialog;
import android.content.ContentValues;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.MediaStore;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import android.widget.Toast;

import org.fossstudio.emulator.core.BadData;

import java.io.IOException;
import java.io.OutputStream;

/** Telas 5, 7, 8 e 10 do desenho: ligando, rodando, controles e erro. */
public final class RunActivity extends Activity {
    private final Handler handler = new Handler(Looper.getMainLooper());
    private Ui ui;
    private Store store;
    private ScreenView screen;
    private TextView status, stage, perf;
    private LinearLayout header, bar, booting;
    private boolean failedShown, full;

    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            update();
            handler.postDelayed(this, 1000);
        }
    };

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        ui = new Ui(this);
        store = new Store(this);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 1);
        build();
    }

    private void build() {
        failedShown = false;
        Session s = Session.get();
        LinearLayout root = ui.column();
        root.setBackgroundColor(Ui.BG);

        header = ui.line();
        header.setPadding(ui.dp(12), ui.dp(8), ui.dp(12), ui.dp(8));
        header.addView(ui.button("‹", Ui.TEXT, Ui.SURFACE, Ui.LINE, this::finish), ui.dp(48), ViewGroup.LayoutParams.WRAP_CONTENT);
        LinearLayout names = ui.column();
        names.setPadding(ui.dp(12), 0, ui.dp(12), 0);
        names.addView(ui.text(s.title() == null ? "Aparelho" : s.title(), 17, Ui.TEXT, true));
        status = ui.text("", 13, Ui.MUTED, false);
        names.addView(status);
        header.addView(names, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        header.addView(ui.button("Ajustes", Ui.TEXT, Ui.SURFACE, Ui.LINE, () -> {
            if (s.device() != null)
                startActivity(new Intent().setClassName(this, MainActivity.SETTINGS_ENTRY)
                        .putExtra(MainActivity.EXTRA_SETTINGS, s.device()));
        }));
        root.addView(header);

        FrameLayout stageArea = new FrameLayout(this);
        screen = new ScreenView(this);
        stageArea.addView(screen);
        booting = ui.column();
        booting.setGravity(Gravity.CENTER);
        booting.setPadding(ui.dp(32), ui.dp(32), ui.dp(32), ui.dp(32));
        ProgressBar spin = new ProgressBar(this);
        booting.addView(spin);
        stage = ui.text("", 15, 0xffffffff, true);
        stage.setGravity(Gravity.CENTER);
        ui.add(booting, stage, 16);
        ui.add(booting, ui.secondary("Ver console", this::console), 24);
        ui.add(booting, ui.secondary("Cancelar", () -> {
            s.stop();
            finish();
        }), 8);
        stageArea.addView(booting);
        perf = ui.text("", 12, 0xffffffff, false);
        perf.setBackground(ui.shape(0x99000000, 8, 0));
        perf.setPadding(ui.dp(8), ui.dp(4), ui.dp(8), ui.dp(4));
        perf.setOnClickListener(v -> console());  // diagnostico: o console sem sair do sistema (R-009)
        stageArea.addView(perf, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.END));
        root.addView(stageArea, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        bar = ui.line();
        bar.setPadding(ui.dp(8), ui.dp(8), ui.dp(8), ui.dp(8));
        String[] labels = {"Início", "Voltar", "Energia", "Mais"};
        for (String label : labels) {
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
            p.setMargins(ui.dp(4), 0, ui.dp(4), 0);
            Runnable action = label.equals("Mais") ? this::controls
                    : () -> Toast.makeText(this, "O sistema ainda não trata o botão " + label + ".", Toast.LENGTH_SHORT).show();
            bar.addView(ui.button(label, label.equals("Mais") ? Ui.ACCENT : Ui.TEXT, Ui.SURFACE, Ui.LINE, action), p);
        }
        root.addView(bar);
        setContentView(root);
    }

    @Override
    protected void onStart() {
        super.onStart();
        getWindow().addOnFrameMetricsAvailableListener(metrics, handler);
        screen.stats.line(0); // descarta o que sobrou de antes
        reported = SystemClock.elapsedRealtime();
        Session.get().enterForeground();
        handler.post(tick);
    }

    @Override
    protected void onStop() {
        getWindow().removeOnFrameMetricsAvailableListener(metrics);
        handler.removeCallbacks(tick);
        screen.close();
        // a tela de ajustes tambem para esta: la o aparelho fica pausado do mesmo jeito
        if (!store.background() && !isChangingConfigurations()) Session.get().leaveForeground();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        screen.destroy();
        super.onDestroy();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        update();
    }

    @Override
    public void onBackPressed() {
        if (full) setFull(false);
        else super.onBackPressed();
    }

    private long reported;

    /** Parte do quadro que o Android gasta depois do onDraw: subir o bitmap a GPU, desenhar e trocar o buffer. */
    private final Window.OnFrameMetricsAvailableListener metrics = (window, m, dropped) -> screen.stats.add(FrameStats.SCREEN,
            m.getMetric(FrameMetrics.SYNC_DURATION) + m.getMetric(FrameMetrics.COMMAND_ISSUE_DURATION)
                    + m.getMetric(FrameMetrics.SWAP_BUFFERS_DURATION));

    private void update() {
        Session s = Session.get();
        Session.State state = s.state();
        if (state == Session.State.FAILED) {
            if (!failedShown) showError();
            return;
        }
        if (failedShown) {
            screen.destroy();
            build();
        }
        if (state == Session.State.OFF) {
            finish();
            return;
        }
        if (state == Session.State.RUNNING || state == Session.State.PAUSED) screen.open(s.vncSocket());
        boolean ready = screen.hasFrame() && s.log().initStarted();
        booting.setVisibility(ready ? View.GONE : View.VISIBLE);
        stage.setText(state == Session.State.STARTING ? "Ligando o emulador\nEtapa 1 de 3"
                : !s.log().initStarted() ? "Iniciando o núcleo\nEtapa 2 de 3 · a primeira vez demora mais"
                : "Iniciando os serviços\nEtapa 3 de 3");
        status.setText(state == Session.State.PAUSED ? "Pausado" : ready ? "● Rodando" : "Ligando");
        status.setTextColor(state == Session.State.PAUSED ? Ui.WARN : ready ? Ui.OK : Ui.MUTED);
        long now = SystemClock.elapsedRealtime();
        if (now - reported >= 5000) {
            String line = screen.stats.line(now - reported);
            if (line != null) {
                s.log().add("\n" + line + "\n");
                Log.i("fsos", line);
            }
            reported = now;
        }
        int fps = screen.takeFrames();
        perf.setVisibility(store.performance() ? View.VISIBLE : View.GONE);
        long t = s.uptimeMillis() / 1000;
        perf.setText(fps + " quadros/s · " + t / 60 + ":" + (t % 60 < 10 ? "0" : "") + t % 60);
    }

    private TextView mono(String text) {
        TextView t = ui.text(text, 11, 0xffd7dae0, false);
        t.setTypeface(Typeface.MONOSPACE);
        t.setTextIsSelectable(true);
        t.setPadding(ui.dp(12), ui.dp(12), ui.dp(12), ui.dp(12));
        t.setBackground(ui.shape(Ui.GUEST, 16, 0));
        return t;
    }

    private void console() {
        android.widget.ScrollView scroll = new android.widget.ScrollView(this);
        scroll.addView(mono(Session.get().log().tail(8000)));
        new AlertDialog.Builder(this).setTitle("Console").setView(scroll).setPositiveButton("Fechar", null).show();
        scroll.post(() -> scroll.fullScroll(View.FOCUS_DOWN));
    }

    private void showError() {
        failedShown = true;
        screen.close();
        Session s = Session.get();
        LinearLayout body = ui.column();
        ui.add(body, ui.chip("Erro", Ui.DANGER, Ui.DANGER_BG), 0);
        ui.add(body, ui.title("O sistema parou sozinho"), 16);
        ui.add(body, ui.muted(s.error() + " Seus dados não foram apagados."), 8);
        String tail = s.log().tail(1500);
        if (!tail.isEmpty()) ui.add(body, mono(tail), 16);
        LinearLayout foot = ui.column();
        ui.add(foot, ui.primary("Ligar de novo", () -> {
            try {
                s.start(this, store.devices.load(s.device()));
                startForegroundService(new Intent(this, EmulatorService.class));
                update();
            } catch (IOException | BadData e) {
                Toast.makeText(this, e.getMessage(), Toast.LENGTH_LONG).show();
            }
        }), 0);
        ui.add(foot, ui.secondary("Compartilhar registro", () -> MainActivity.share(this)), 8);
        ui.add(foot, ui.secondary("Voltar aos aparelhos", () -> {
            s.stop();
            finish();
        }), 8);
        setContentView(ui.page(body, foot));
    }

    private void controls() {
        Session s = Session.get();
        Dialog d = new Dialog(this);
        d.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout body = ui.column();
        body.setPadding(ui.dp(20), ui.dp(20), ui.dp(20), ui.dp(20));
        ui.add(body, ui.heading("Controles"), 0);
        LinearLayout card = ui.card();
        ui.add(card, ui.row("Teclado", null, null, () -> {
            d.dismiss();
            screen.requestFocus();
            screen.postDelayed(() -> getSystemService(InputMethodManager.class).showSoftInput(screen, 0), 200);
        }), 0);
        ui.add(card, ui.row("Tela cheia", "O botão voltar do celular sai.", null, () -> {
            d.dismiss();
            setFull(true);
        }), 0);
        ui.add(card, ui.row("Capturar", "Salva a tela nas suas fotos.", null, () -> {
            d.dismiss();
            capture();
        }), 0);
        boolean paused = s.state() == Session.State.PAUSED;
        ui.add(card, ui.row(paused ? "Continuar aparelho" : "Pausar aparelho", null, null, () -> {
            d.dismiss();
            if (paused) s.resume();
            else s.pause();
        }), 0);
        ui.add(body, card, 12);
        ui.add(body, ui.button("Desligar", Ui.DANGER, Ui.DANGER_BG, 0, () -> {
            d.dismiss();
            new AlertDialog.Builder(this).setTitle("Desligar?")
                    .setMessage("É como tirar a energia: o que ainda não foi gravado no disco se perde.")
                    .setNegativeButton("Cancelar", null).setPositiveButton("Desligar", (x, w) -> {
                        s.stop();
                        finish();
                    }).show();
        }), 12);
        d.setContentView(body);
        d.show();
        Window w = d.getWindow();
        w.setBackgroundDrawable(ui.shape(Ui.BG, 24, 0));
        w.setGravity(Gravity.BOTTOM);
        w.setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    private void setFull(boolean on) {
        full = on;
        header.setVisibility(on ? View.GONE : View.VISIBLE);
        bar.setVisibility(on ? View.GONE : View.VISIBLE);
        int light = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
        getWindow().getDecorView().setSystemUiVisibility(on
                ? View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY : light);
    }

    private void capture() {
        Bitmap b = screen.snapshot();
        if (b == null) return;
        ContentValues v = new ContentValues();
        v.put(MediaStore.Images.Media.DISPLAY_NAME, "fossstudio-" + System.currentTimeMillis() + ".png");
        v.put(MediaStore.Images.Media.MIME_TYPE, "image/png");
        v.put(MediaStore.Images.Media.RELATIVE_PATH, "Pictures/FOSSStudio");
        Uri uri = null;
        boolean ok = false;
        try {
            uri = getContentResolver().insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, v);
            if (uri != null) {
                try (OutputStream out = getContentResolver().openOutputStream(uri)) {
                    ok = out != null && b.compress(Bitmap.CompressFormat.PNG, 100, out);
                }
            }
        } catch (IOException | RuntimeException e) {
            ok = false;
        }
        if (!ok && uri != null) getContentResolver().delete(uri, null, null);
        Toast.makeText(this, ok ? "Salvo em Pictures/FOSSStudio" : "Não consegui salvar", Toast.LENGTH_SHORT).show();
    }
}
