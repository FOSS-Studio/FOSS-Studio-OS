// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.io.DataInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/**
 * Cliente RFB minimo (o mesmo recorte de tools/osbview/rfb.cpp): 3.7/3.8 sem senha, 32 bits, Raw e mudanca de
 * tamanho. Uma thread chama handshake() e depois readMessage() em laco; os envios podem vir de outra.
 */
public final class Rfb {
    static final int MAX_DIM = 8192, MAX_PIXELS = 1 << 23;

    public interface Sink {
        void size(int width, int height);
        /** pixels ARGB, linha a linha, w*h a partir do inicio do vetor. */
        void rect(int x, int y, int w, int h, int[] pixels);
        void frameDone();
        /** Tempos do quadro que acabou de chegar, chamado antes de frameDone(). */
        default void timing(long receiveNs, long convertNs, long copyNs, int pixels) {}
    }

    private final DataInputStream in;
    private final OutputStream out;
    private final Sink sink;
    private int width, height;
    private byte[] raw = new byte[0];
    private int[] argb = new int[0];
    private volatile boolean running;
    private long receiveNs, convertNs, copyNs;
    private int pixels;

    public Rfb(java.io.InputStream in, OutputStream out, Sink sink) {
        this.in = new DataInputStream(new java.io.BufferedInputStream(in, 1 << 16));
        this.out = out;
        this.sink = sink;
    }

    public int width() { return width; }

    public int height() { return height; }

    public void handshake() throws IOException, BadData {
        byte[] v = new byte[12];
        in.readFully(v);
        String version = new String(v, StandardCharsets.US_ASCII);
        if (!version.matches("RFB 003\\.[0-9]{3}\n")) throw new BadData("o servidor nao fala RFB");
        int minor = Integer.parseInt(version.substring(8, 11));
        if (minor < 7) throw new BadData("versao do RFB antiga demais");
        boolean v38 = minor >= 8;
        send((v38 ? "RFB 003.008\n" : "RFB 003.007\n").getBytes(StandardCharsets.US_ASCII));
        int n = in.readUnsignedByte();
        boolean none = false;
        for (int k = 0; k < n; k++) none |= in.readUnsignedByte() == 1;
        if (!none) throw new BadData("o servidor recusou ou exige senha");
        send(new byte[] {1});
        if (v38 && in.readInt() != 0) throw new BadData("autenticacao recusada");
        send(new byte[] {1});
        int w = in.readUnsignedShort(), h = in.readUnsignedShort();
        skip(16);
        int name = in.readInt();
        if (name < 0 || name > 256) throw new BadData("nome da tela comprido demais");
        skip(name);
        resize(w, h);
        send(new byte[] {
            0, 0, 0, 0, 32, 24, 0, 1, 0, -1, 0, -1, 0, -1, 16, 8, 0, 0, 0, 0,
            2, 0, 0, 2, 0, 0, 0, 0, -1, -1, -1, 0x21});
        running = true;
        requestUpdate(false);
    }

    private void resize(int w, int h) throws BadData {
        if (w == 0 || h == 0 || w > MAX_DIM || h > MAX_DIM || (long) w * h > MAX_PIXELS) throw new BadData("tamanho de tela invalido");
        width = w;
        height = h;
        sink.size(w, h);
    }

    private void skip(long n) throws IOException {
        byte[] b = new byte[4096];
        while (n > 0) {
            int k = (int) Math.min(n, b.length);
            in.readFully(b, 0, k);
            n -= k;
        }
    }

    public void readMessage() throws IOException, BadData {
        int type = in.readUnsignedByte();
        switch (type) {
            case 0: {
                skip(1);
                int rects = in.readUnsignedShort();
                receiveNs = convertNs = copyNs = 0;
                pixels = 0;
                for (int k = 0; k < rects; k++) rect();
                if (pixels > 0) sink.timing(receiveNs, convertNs, copyNs, pixels);
                sink.frameDone();
                return;
            }
            case 1: {
                skip(3);
                skip(in.readUnsignedShort() * 6L);
                return;
            }
            case 2:
                return;
            case 3: {
                skip(3);
                int len = in.readInt();
                if (len < 0 || len > 1 << 20) throw new BadData("texto grande demais");
                skip(len);
                return;
            }
            default:
                throw new BadData("mensagem do servidor desconhecida");
        }
    }

    private void rect() throws IOException, BadData {
        int x = in.readUnsignedShort(), y = in.readUnsignedShort(), w = in.readUnsignedShort(), h = in.readUnsignedShort();
        int enc = in.readInt();
        if (enc == -223) {
            resize(w, h);
            return;
        }
        if (enc != 0) throw new BadData("codificacao que nao foi pedida");
        if (w == 0 || h == 0 || x + w > width || y + h > height) throw new BadData("retangulo fora da tela");
        int n = w * h;
        if (argb.length < n) {
            argb = new int[n];
            raw = new byte[n * 4];
        }
        long t0 = System.nanoTime();
        in.readFully(raw, 0, n * 4);
        long t1 = System.nanoTime();
        for (int i = 0, p = 0; i < n; i++, p += 4)
            argb[i] = 0xff000000 | (raw[p + 2] & 0xff) << 16 | (raw[p + 1] & 0xff) << 8 | (raw[p] & 0xff);
        long t2 = System.nanoTime();
        sink.rect(x, y, w, h, argb);
        receiveNs += t1 - t0;
        convertNs += t2 - t1;
        copyNs += System.nanoTime() - t2;
        pixels += n;
    }

    private synchronized void send(byte[] b) throws IOException {
        out.write(b);
        out.flush();
    }

    public void requestUpdate(boolean incremental) throws IOException {
        if (!running) return;
        send(new byte[] {3, (byte) (incremental ? 1 : 0), 0, 0, 0, 0,
            (byte) (width >> 8), (byte) width, (byte) (height >> 8), (byte) height});
    }

    public void key(int keysym, boolean down) throws IOException {
        if (!running) return;
        send(new byte[] {4, (byte) (down ? 1 : 0), 0, 0,
            (byte) (keysym >> 24), (byte) (keysym >> 16), (byte) (keysym >> 8), (byte) keysym});
    }

    public void pointer(int mask, int x, int y) throws IOException {
        if (!running) return;
        x = Math.max(0, Math.min(x, width - 1));
        y = Math.max(0, Math.min(y, height - 1));
        send(new byte[] {5, (byte) (mask & 0x1f), (byte) (x >> 8), (byte) x, (byte) (y >> 8), (byte) y});
    }
}
