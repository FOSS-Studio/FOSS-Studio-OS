package framework;
public class DDSClient {
    static { System.loadLibrary("ddsjni"); }
    private long nativeHandle=0;
    /** Conecta ao servidor DDS. Retorna true se OK. */
    public native boolean connect();
    /** Envia frame RGBA para o compositor. */
    public native void sendFrame(int x,int y,int z,int w,int h,byte[] pixels);
    /** Bloqueia até receber um evento de toque. Retorna [action, x, y] ou null se timeout. */
    public native int[] pollEvent();
    /** Desconecta. */
    public native void disconnect();
}
