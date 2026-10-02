package framework;
public class Snackbar {
    private String message; private String action; private Runnable onAction; private Window window;
    public static final int SHORT=3000, LONG=6000;
    private Snackbar(Window w,String msg){ this.window=w; this.message=msg; }
    public static Snackbar make(Window w,String msg){ return new Snackbar(w,msg); }
    public Snackbar setAction(String label,Runnable r){ this.action=label; this.onAction=r; return this; }
    public void show(){
        SnackView sv=new SnackView(message,action);
        sv.setPosition(16,window.getHeight()-70);
        sv.setSize(window.getWidth()-32,54);
        window.add(sv);
        window.render();
        try{ Thread.sleep(SHORT); }catch(Exception ignored){}
    }
    private static class SnackView extends View {
        private String text,action;
        public SnackView(String t,String a){ super(); this.text=t; this.action=a; this.backgroundColor=Paint.rgb(50,50,60); }
        @Override public void drawRelative(Canvas canvas,int wx,int wy){
            int rx=x-wx, ry=y-wy;
            Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
            Paint tp=new Paint(); tp.setColor(Paint.rgb(255,255,255)); tp.setTextSize(14);
            canvas.drawText(text,rx+16,ry+(int)(height/2f+5f),tp);
            if(action!=null){ Paint ap=new Paint(); ap.setColor(Paint.rgb(100,180,255)); ap.setTextSize(14); canvas.drawText(action,rx+width-action.length()*9-16,ry+(int)(height/2f+5f),ap); }
        }
    }
}
