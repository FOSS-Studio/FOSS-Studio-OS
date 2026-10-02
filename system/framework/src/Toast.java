package framework;
public class Toast {
    private String message; private int duration; private Window window;
    public static final int SHORT=2000, LONG=4000;
    private Toast(Window w,String msg,int dur){ this.window=w; this.message=msg; this.duration=dur; }
    public static Toast makeText(Window w,String msg,int dur){ return new Toast(w,msg,dur); }
    public void show(){
        // cria uma View de toast e adiciona à janela temporariamente
        ToastView tv=new ToastView(message);
        tv.setPosition(40,window.getHeight()-100);
        tv.setSize(window.getWidth()-80,50);
        window.add(tv);
        window.render();
        try{ Thread.sleep(duration); }catch(Exception ignored){}
        // remove — requer suporte futuro de removeView na Window
    }
    private static class ToastView extends View {
        private String text;
        public ToastView(String text){ super(); this.text=text; this.backgroundColor=Paint.argb(200,30,30,30); }
        @Override public void drawRelative(Canvas canvas,int wx,int wy){
            int rx=x-wx, ry=y-wy;
            Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,25,25,bg);
            Paint tp=new Paint(); tp.setColor(Paint.rgb(255,255,255)); tp.setTextSize(15);
            canvas.drawText(text,rx+16,ry+(int)(height/2f+6f),tp);
        }
    }
}
