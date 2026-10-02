package framework;
import java.util.*;
public class Window {
    private int x=0,y=0,width=480,height=800,zOrder=0;
    private int backgroundColor=Paint.rgb(30,30,30);
    private List<View> views=new ArrayList<>();
    private DDSClient dds=new DDSClient();
    private boolean running=false;
    private View focusedView=null;
    private View pressedView=null;

    // ── construtores ───────────────────────────────────────
    public Window(int x,int y,int w,int h){ this.x=x;this.y=y;this.width=w;this.height=h; }
    public Window(){}

    // ── configuração ───────────────────────────────────────
    public void setZOrder(int z)          { this.zOrder=z; }
    public void setBackgroundColor(int c) { this.backgroundColor=c; }
    public void setSize(int w,int h)      { this.width=w; this.height=h; }
    public int  getWidth()                { return width; }
    public int  getHeight()               { return height; }

    // ── views ──────────────────────────────────────────────
    public void add(View v)        { views.add(v); }
    public void removeView(View v) { views.remove(v); }
    public void clearViews()       { views.clear(); }

    public View findViewById(String id){
        for(View v:views) if(id.equals(v.getId())) return v;
        return null;
    }

    public void setContentView(String xmlPath){
        views.clear();
        try{ LayoutInflater.inflate(xmlPath,this); }
        catch(Exception e){ System.err.println("setContentView: "+e.getMessage()); }
    }

    // ── lifecycle ──────────────────────────────────────────
    public void onCreate() {}
    public void onResume() {}
    public void onPause()  {}
    public void onDestroy(){ running=false; }

    // ── event loop principal ───────────────────────────────
    public void show(){
        if(!dds.connect()){ System.err.println("Window: falhou conexão DDS"); return; }
        running=true;
        onCreate();
        onResume();
        render();
        // loop: recebe eventos via DDS e redesenha
        while(running){
            int[] event=dds.pollEvent(); // retorna [type, x, y] ou null
            if(event!=null){
                MotionEvent me=new MotionEvent(event[0], event[1]+x, event[2]+y);
                dispatchTouchEvent(me);
                render();
            }
            try{ Thread.sleep(16); }catch(Exception ignored){} // ~60fps
        }
        onPause();
        onDestroy();
        dds.disconnect();
    }

    // ── despacho de toque ──────────────────────────────────
    public void dispatchTouchEvent(MotionEvent event){
        int ex=event.getX(), ey=event.getY();

        if(event.isDown()){
            // encontra a view mais ao topo que contém o ponto
            pressedView=null;
            for(int i=views.size()-1;i>=0;i--){
                View v=views.get(i);
                if(v.isVisible() && v.isEnabled() && v.contains(ex,ey)){
                    pressedView=v;
                    break;
                }
            }
            if(pressedView!=null){
                setFocus(pressedView);
                pressedView.dispatchTouchEvent(event);
            }
        } else if(event.isMove()){
            if(pressedView!=null) pressedView.dispatchTouchEvent(event);
        } else if(event.isUp()){
            if(pressedView!=null){
                pressedView.dispatchTouchEvent(event);
                pressedView=null;
            }
        }
    }

    // ── foco ───────────────────────────────────────────────
    public void setFocus(View v){
        if(focusedView!=null && focusedView!=v){
            focusedView.focused=false;
        }
        focusedView=v;
        if(v!=null) v.focused=true;
    }

    // ── render ─────────────────────────────────────────────
    public void render(){
        Canvas canvas=new Canvas(width,height);
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(0,0,width,height,bg);
        for(View v:views) v.drawRelative(canvas,x,y);
        dds.sendFrame(x,y,zOrder,width,height,canvas.getPixels());
        canvas.dispose();
    }

    public void stop(){ running=false; }
}
