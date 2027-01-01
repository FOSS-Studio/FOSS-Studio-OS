// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.net.LocalSocket;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;

import org.fossstudio.emulator.core.BadData;
import org.fossstudio.emulator.core.Fit;
import org.fossstudio.emulator.core.FrameStats;
import org.fossstudio.emulator.core.Keys;
import org.fossstudio.emulator.core.Rfb;

import java.io.File;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;

/** A tela do aparelho: le o VNC do QEMU numa thread e manda toque e teclado noutra. */
final class ScreenView extends View implements Rfb.Sink {
    private final Object lock = new Object();
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final RectF dst = new RectF();
    private final ExecutorService sender = Executors.newSingleThreadExecutor();
    private Bitmap frame;
    private volatile Thread reader;
    private volatile LocalSocket socket;
    private volatile Rfb rfb;
    private int frames, counted;
    final FrameStats stats = new FrameStats();
    private long arrived; // quando o quadro ainda nao desenhado ficou pronto; 0 se nao ha

    ScreenView(Context c) {
        super(c);
        setBackgroundColor(Ui.GUEST);
        setFocusableInTouchMode(true);
    }

    boolean hasFrame() {
        synchronized (lock) {
            return frames > 0;
        }
    }

    /** Quadros recebidos desde a ultima chamada. */
    int takeFrames() {
        synchronized (lock) {
            int n = frames - counted;
            counted = frames;
            return n;
        }
    }

    Bitmap snapshot() {
        synchronized (lock) {
            return frame == null ? null : frame.copy(Bitmap.Config.ARGB_8888, false);
        }
    }

    void open(File path) {
        if (reader != null || path == null) return;
        reader = new Thread(() -> {
            // cada thread sai sozinha quando deixa de ser a atual
            final Thread me = Thread.currentThread();
            while (reader == me) {
                try (LocalSocket s = Session.connect(path)) {
                    socket = s;
                    Rfb r = new Rfb(s.getInputStream(), s.getOutputStream(), ScreenView.this);
                    r.handshake();
                    rfb = r;
                    while (reader == me) r.readMessage();
                } catch (IOException | BadData e) {
                    rfb = null;
                    try {
                        Thread.sleep(300); // o QEMU ainda subindo, ou a sessao caiu: tenta de novo
                    } catch (InterruptedException x) {
                        return;
                    }
                }
            }
        }, "rfb");
        reader.start();
    }

    void close() {
        Thread old = reader;
        reader = null;
        rfb = null;
        LocalSocket s = socket;
        if (s != null) {
            try {
                s.shutdownInput(); // tira a thread da leitura
            } catch (IOException e) {
                // ja fechado
            }
        }
        if (old != null) old.interrupt();
    }

    void destroy() {
        close();
        sender.shutdown();
    }

    @Override
    public void size(int w, int h) {
        synchronized (lock) {
            if (frame == null || frame.getWidth() != w || frame.getHeight() != h) frame = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        }
    }

    @Override
    public void rect(int x, int y, int w, int h, int[] pixels) {
        synchronized (lock) {
            frame.setPixels(pixels, 0, w, x, y, w, h);
        }
    }

    @Override
    public void timing(long receiveNs, long convertNs, long copyNs, int pixels) {
        stats.add(FrameStats.RECEIVE, receiveNs);
        stats.add(FrameStats.CONVERT, convertNs);
        stats.add(FrameStats.COPY, copyNs);
        stats.pixels(pixels);
    }

    @Override
    public void frameDone() {
        synchronized (lock) {
            frames++;
            if (arrived == 0) arrived = System.nanoTime();
        }
        postInvalidate();
        send(r -> r.requestUpdate(true));
    }

    private interface Message {
        void to(Rfb r) throws IOException;
    }

    private void send(Message m) {
        final Rfb r = rfb;
        if (r == null || sender.isShutdown()) return;
        try {
            sender.execute(() -> {
                try {
                    m.to(r);
                } catch (IOException e) {
                    // a thread de leitura percebe e reconecta
                }
            });
        } catch (RejectedExecutionException e) {
            // a tela fechou entre o teste e o envio
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        synchronized (lock) {
            if (frame == null) return;
            Fit f = new Fit(getWidth(), getHeight(), frame.getWidth(), frame.getHeight());
            dst.set(f.left, f.top, f.left + frame.getWidth() * f.scale, f.top + frame.getHeight() * f.scale);
            long t0 = System.nanoTime();
            if (arrived != 0) stats.add(FrameStats.WAIT, t0 - arrived);
            arrived = 0;
            canvas.drawBitmap(frame, null, dst, paint);
            stats.add(FrameStats.DRAW, System.nanoTime() - t0);
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        final Fit f;
        synchronized (lock) {
            if (frame == null) return false;
            f = new Fit(getWidth(), getHeight(), frame.getWidth(), frame.getHeight());
        }
        // o tablet virtual do QEMU tem um ponteiro so: vale o primeiro dedo
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN && !f.inside(e.getX(), e.getY())) return false;
        boolean down = action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL;
        final int x = f.x(e.getX(0)), y = f.y(e.getY(0));
        send(r -> r.pointer(down ? 1 : 0, x, y));
        return true;
    }

    private void press(int keysym, boolean shift) {
        send(r -> {
            if (shift) r.key(Keys.SHIFT, true);
            r.key(keysym, true);
            r.key(keysym, false);
            if (shift) r.key(Keys.SHIFT, false);
        });
    }

    private void type(CharSequence text) {
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            int k = Keys.forChar(c);
            if (k != 0) press(k, Keys.needsShift(c));
        }
    }

    private static int special(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DEL: return Keys.BACKSPACE;
            case KeyEvent.KEYCODE_FORWARD_DEL: return Keys.DELETE;
            case KeyEvent.KEYCODE_ENTER: return Keys.ENTER;
            case KeyEvent.KEYCODE_TAB: return Keys.TAB;
            case KeyEvent.KEYCODE_ESCAPE: return Keys.ESCAPE;
            case KeyEvent.KEYCODE_DPAD_LEFT: return Keys.LEFT;
            case KeyEvent.KEYCODE_DPAD_UP: return Keys.UP;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return Keys.RIGHT;
            case KeyEvent.KEYCODE_DPAD_DOWN: return Keys.DOWN;
            default: return 0;
        }
    }

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        int k = special(code);
        if (k != 0) {
            press(k, false);
            return true;
        }
        int c = e.getUnicodeChar();
        if (Keys.forChar(c) != 0) {
            press(Keys.forChar(c), Keys.needsShift(c));
            return true;
        }
        return super.onKeyDown(code, e);
    }

    @Override
    public boolean onCheckIsTextEditor() { return true; }

    @Override
    public InputConnection onCreateInputConnection(EditorInfo info) {
        info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        info.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN;
        return new BaseInputConnection(this, false) {
            @Override
            public boolean commitText(CharSequence text, int cursor) {
                type(text);
                return true;
            }

            @Override
            public boolean deleteSurroundingText(int before, int after) {
                for (int i = 0; i < before && i < 64; i++) press(Keys.BACKSPACE, false);
                return true;
            }
        };
    }
}
