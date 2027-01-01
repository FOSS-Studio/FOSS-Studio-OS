// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator;

import android.content.Context;
import android.net.LocalSocket;
import android.net.LocalSocketAddress;
import android.os.SystemClock;

import org.fossstudio.emulator.core.BadData;
import org.fossstudio.emulator.core.BootLog;
import org.fossstudio.emulator.core.Devices;
import org.fossstudio.emulator.core.Files;
import org.fossstudio.emulator.core.Osb;
import org.fossstudio.emulator.core.QemuCommand;
import org.fossstudio.emulator.core.Qmp;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** O unico QEMU do app (um aparelho por vez). Vive no processo; o EmulatorService o mantem em primeiro plano. */
final class Session {
    enum State { OFF, STARTING, RUNNING, PAUSED, FAILED }

    private static final Session ONE = new Session();

    static Session get() { return ONE; }

    /** Os comandos do QMP saem na ordem em que foram pedidos. */
    private final ExecutorService commands = Executors.newSingleThreadExecutor();

    private State state = State.OFF;
    private String device, title, error = "";
    private BootLog log = new BootLog();
    private Process process;
    private Qmp qmp;
    private File vnc;
    private long startedAt;
    private boolean stopping, autoPaused, away;
    private LocalSocket qmpSocket;

    synchronized State state() { return state; }
    /** Desligar foi pedido e o QEMU ainda nao saiu. */
    synchronized boolean stopping() { return stopping && active(); }
    synchronized String device() { return device; }
    synchronized String title() { return title; }
    synchronized String error() { return error; }
    synchronized BootLog log() { return log; }
    synchronized File vncSocket() { return vnc; }
    synchronized long uptimeMillis() { return SystemClock.elapsedRealtime() - startedAt; }

    synchronized boolean active() { return state == State.STARTING || state == State.RUNNING || state == State.PAUSED; }

    static File qemu(Context c) { return new File(c.getApplicationInfo().nativeLibraryDir, "libqemu_system_aarch64.so"); }

    /** O APK traz o QEMU com GL (tools/qemu-libs.sh com QEMU_GL=1)? */
    static boolean hasGl(Context c) {
        String[] names = new File(c.getApplicationInfo().nativeLibraryDir).list();
        if (names != null) for (String n : names) if (n.startsWith("libvirglrenderer")) return true;  // com ou sem versao
        return false;
    }

    /** Atalhos com os nomes que o libepoxy procura, apontando para o GL do Android. */
    private static String glLinks(Context c) throws IOException {
        File dir = new File(c.getFilesDir(), "gl");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("nao criei " + dir);
        String lib = "/system/lib64/";
        String[][] links = {{"libEGL.so", "libEGL.so"}, {"libEGL.so.1", "libEGL.so"},
                {"libGLESv2.so", "libGLESv2.so"}, {"libGLESv2.so.2", "libGLESv2.so"}};
        for (String[] l : links) {
            File f = new File(dir, l[0]);
            if (f.exists()) continue;
            try {
                android.system.Os.symlink(lib + l[1], f.getPath());
            } catch (android.system.ErrnoException e) {
                throw new IOException("atalho do GL " + f + ": " + e.getMessage());
            }
        }
        return dir.getPath();
    }

    static File qemuImg(Context c) { return new File(c.getApplicationInfo().nativeLibraryDir, "libqemu_img.so"); }

    /** Volta na hora; o trabalho e o erro aparecem pelo estado. */
    synchronized void start(Context context, Devices.Device d) {
        if (active()) return;
        final Context c = context.getApplicationContext();
        state = State.STARTING;
        stopping = false;
        autoPaused = false;
        away = false;
        device = d.name;
        title = d.title;
        error = "";
        log = new BootLog();
        qmp = null;
        process = null;
        startedAt = SystemClock.elapsedRealtime();
        new Thread(() -> launch(c, d), "qemu-launch").start();
    }

    private void launch(Context c, Devices.Device d) {
        try {
            if (!qemu(c).canExecute() || !qemuImg(c).canExecute()) throw new IOException("Este APK ainda não traz o QEMU.");
            Osb.Package sys = Osb.open(new File(new Store(c).systems, d.base()));
            File run = new File(c.getCacheDir(), "s");
            if (!run.isDirectory() && !run.mkdirs()) throw new IOException("não criei " + run);
            File qmpSock = new File(run, "qmp"), vncSock = new File(run, "vnc");
            quitLeftover(qmpSock);
            Files.delete(qmpSock);
            Files.delete(vncSock);
            File disk = new File(d.dir, "disk.qcow2");
            if (d.needsData(sys.manifest)) {  // antes do disco do sistema: sem os dois, o proximo boot repete
                File part = new File(d.dir, "data.qcow2.part");
                Process img = spawn(c, QemuCommand.blankData(qemuImg(c).getPath(), part));
                drain(img.getInputStream(), log);
                if (img.waitFor() != 0 || !part.renameTo(d.dataDisk())) {
                    Files.delete(part);
                    throw new IOException("não criei a memória interna do aparelho");
                }
            }
            if (d.dataDisk().isFile()) d.markData();
            if (!disk.exists()) {
                // cria ao lado e renomeia: um disco pela metade nunca fica com o nome final
                File part = new File(d.dir, "disk.qcow2.part");
                List<String> make = QemuCommand.overlay(qemuImg(c).getPath(), sys.dir, d.dir);
                make.set(make.size() - 1, part.getPath());
                Process img = spawn(c, make);
                drain(img.getInputStream(), log);
                if (img.waitFor() != 0) {
                    Files.delete(part);
                    throw new IOException("não criei o disco do aparelho");
                }
                if (!part.renameTo(disk)) throw new IOException("não criei o disco do aparelho");
            }
            int cores = new Store(c).cores();
            log.add("app: núcleos virtuais: " + cores + "\n");
            List<String> cmd = QemuCommand.run(qemu(c).getPath(), sys.manifest, sys.dir, d.dir, cores,
                    d.ramMb, d.width, d.height, qmpSock.getPath(), vncSock.getPath(), qemuData(c), hasGl(c));
            Process p = spawn(c, cmd);
            synchronized (this) {
                if (stopping) {
                    p.destroy();
                    state = State.OFF;
                    return;
                }
                process = p;
                vnc = vncSock;
            }
            new Thread(() -> connectQmp(p, qmpSock), "qmp").start();
            drain(p.getInputStream(), log);
            int code = p.waitFor();
            synchronized (this) {
                if (process != p) return;
                closeQmp();
                if (stopping) state = State.OFF;
                else fail(log.panicked() ? "O núcleo do sistema parou." : "O emulador saiu (código " + code + ").");
            }
        } catch (IOException | BadData e) {
            synchronized (this) { abort(e.getMessage()); }
        } catch (InterruptedException e) {
            synchronized (this) { abort("interrompido"); }
        }
    }

    /** O QEMU le os dados dele de arquivos comuns: copia o teclado dos assets do APK. */
    private static File qemuData(Context c) throws IOException {
        File root = new File(c.getFilesDir(), "qemu"), dir = new File(root, "keymaps");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("não criei " + dir);
        try (InputStream in = c.getAssets().open("qemu/keymaps/en-us");
                OutputStream out = new FileOutputStream(new File(dir, "en-us"))) {
            byte[] buf = new byte[4096];
            for (int n; (n = in.read(buf)) >= 0;) out.write(buf, 0, n);
        }
        return root;
    }

    private void closeQmp() {
        qmp = null;
        if (qmpSocket == null) return;
        try {
            qmpSocket.close();
        } catch (IOException e) {
            // ja fechado
        }
        qmpSocket = null;
    }

    /** Erro no meio do caminho: nao deixa QEMU nem canal sobrando. */
    private void abort(String why) {
        if (process != null) process.destroy();
        closeQmp();
        fail(why);
    }

    private void fail(String why) {
        state = stopping ? State.OFF : State.FAILED;
        error = why;
    }

    private static Process spawn(Context c, List<String> cmd) throws IOException {
        ProcessBuilder b = new ProcessBuilder(cmd);
        b.redirectErrorStream(true);
        b.directory(c.getFilesDir());
        b.environment().put("TMPDIR", c.getCacheDir().getPath());
        String libs = c.getApplicationInfo().nativeLibraryDir;
        b.environment().put("LD_LIBRARY_PATH", hasGl(c) ? glLinks(c) + ":" + libs : libs);
        return b.start();
    }

    private static void drain(InputStream in, BootLog log) throws IOException {
        byte[] buf = new byte[4096];
        for (int n; (n = in.read(buf)) >= 0;) log.add(new String(buf, 0, n, StandardCharsets.UTF_8));
    }

    static LocalSocket connect(File path) throws IOException {
        LocalSocket s = new LocalSocket();
        try {
            s.connect(new LocalSocketAddress(path.getPath(), LocalSocketAddress.Namespace.FILESYSTEM));
        } catch (IOException e) {
            s.close();
            throw e;
        }
        return s;
    }

    /** Um QEMU que sobrou de um app morto ainda segura o disco: pede para sair. */
    private static void quitLeftover(File sock) {
        if (!sock.exists()) return;
        try (LocalSocket s = connect(sock)) {
            s.setSoTimeout(2000);
            new Qmp(s.getInputStream(), s.getOutputStream()).execute("quit");
            Thread.sleep(500);
        } catch (IOException | BadData e) {
            // ninguem escutando
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }

    private void connectQmp(Process p, File sock) {
        for (int k = 0; k < 300 && p.isAlive(); k++) {
            try {
                LocalSocket s = connect(sock);
                Qmp q = new Qmp(s.getInputStream(), s.getOutputStream());
                synchronized (this) {
                    if (process != p) return;
                    qmp = q;
                    qmpSocket = s;
                    if (state == State.STARTING) {
                        state = State.RUNNING;
                        if (away) leaveForeground(); // a pessoa saiu durante o boot
                    }
                }
                return;
            } catch (IOException | BadData e) {
                try {
                    Thread.sleep(100);
                } catch (InterruptedException x) {
                    return;
                }
            }
        }
        p.destroy(); // sem QMP nao ha como controlar: vira erro na tela
    }

    private void command(String what, State from, State to) {
        final Qmp q;
        synchronized (this) {
            if (state != from || qmp == null) return;
            q = qmp;
            state = to;
        }
        commands.execute(() -> {
            try {
                q.execute(what);
            } catch (IOException | BadData e) {
                synchronized (Session.this) {
                    if (qmp == q && state == to) state = from;
                }
            }
        });
    }

    synchronized void pause() {
        autoPaused = false;
        command("stop", State.RUNNING, State.PAUSED);
    }

    synchronized void resume() {
        autoPaused = false;
        command("cont", State.PAUSED, State.RUNNING);
    }

    /** Pausa porque a tela saiu da frente; enterForeground() desfaz so esta. */
    synchronized void leaveForeground() {
        away = true;
        if (state != State.RUNNING || qmp == null) return;
        command("stop", State.RUNNING, State.PAUSED);
        autoPaused = true;
    }

    synchronized void enterForeground() {
        away = false;
        if (autoPaused) resume();
    }

    /** Desliga como faltar energia: o sistema ainda nao tem desligamento pedido de fora. */
    synchronized void stop() {
        if (state == State.FAILED) state = State.OFF;
        if (!active()) return;
        stopping = true;
        final Process p = process;
        final Qmp q = qmp;
        if (p == null) return; // launch() ve o stopping
        new Thread(() -> {
            try {
                if (q != null) q.execute("quit");
                else p.destroy();
            } catch (IOException | BadData e) {
                p.destroy();
            }
            try {
                if (!p.waitFor(5, java.util.concurrent.TimeUnit.SECONDS)) p.destroyForcibly();
            } catch (InterruptedException e) {
                p.destroyForcibly();
            }
        }, "qemu-stop").start();
    }
}
