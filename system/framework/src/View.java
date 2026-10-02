package framework;
public class View {
    // ── geometria ──────────────────────────────────────────
    protected int x,y,width,height;
    protected int backgroundColor;
    protected String id="";

    // ── estado ─────────────────────────────────────────────
    protected boolean enabled=true;
    protected boolean visible=true;
    protected boolean pressed=false;
    protected boolean focused=false;
    protected float alpha=1.0f;

    // ── listeners ──────────────────────────────────────────
    private OnClickListener     onClickListener;
    private OnLongClickListener onLongClickListener;
    private OnTouchListener     onTouchListener;

    // ── touch state interno ────────────────────────────────
    private long    pressStartTime=0;
    private boolean longClickFired=false;
    private static final long LONG_CLICK_MS = 500;

    // ── construtores ───────────────────────────────────────
    public View(int x,int y,int w,int h){
        this.x=x; this.y=y; this.width=w; this.height=h;
        this.backgroundColor=Paint.argb(0,0,0,0);
    }
    public View(){ this(0,0,0,0); }

    // ── getters/setters ────────────────────────────────────
    public void setId(String id)              { this.id=id; }
    public String getId()                     { return id; }
    public void setPosition(int x,int y)      { this.x=x; this.y=y; }
    public void setSize(int w,int h)          { this.width=w; this.height=h; }
    public void setBackgroundColor(int c)     { this.backgroundColor=c; }
    public void setEnabled(boolean e)         { this.enabled=e; }
    public void setVisible(boolean v)         { this.visible=v; }
    public void setAlpha(float a)             { this.alpha=Math.max(0,Math.min(1,a)); }
    public int   getX()                       { return x; }
    public int   getY()                       { return y; }
    public int   getWidth()                   { return width; }
    public int   getHeight()                  { return height; }
    public boolean isEnabled()                { return enabled; }
    public boolean isVisible()                { return visible; }
    public boolean isPressed()                { return pressed; }
    public boolean isFocused()                { return focused; }

    // ── listeners ──────────────────────────────────────────
    public void setOnClickListener(OnClickListener l)         { this.onClickListener=l; }
    public void setOnLongClickListener(OnLongClickListener l) { this.onLongClickListener=l; }
    public void setOnTouchListener(OnTouchListener l)         { this.onTouchListener=l; }

    // ── hit test ───────────────────────────────────────────
    public boolean contains(int px, int py){
        return px>=x && px<=x+width && py>=y && py<=y+height;
    }

    // ── despacho de eventos ────────────────────────────────
    public boolean dispatchTouchEvent(MotionEvent event){
        if(!enabled || !visible) return false;
        // listener externo tem prioridade
        if(onTouchListener!=null && onTouchListener.onTouch(this,event)) return true;
        return onTouchEvent(event);
    }

    public boolean onTouchEvent(MotionEvent event){
        switch(event.getAction()){
            case MotionEvent.ACTION_DOWN:
                pressed=true;
                pressStartTime=event.getEventTime();
                longClickFired=false;
                return true;

            case MotionEvent.ACTION_MOVE:
                // cancela press se saiu do bounds
                if(!contains(event.getX(), event.getY())) pressed=false;
                // long click por tempo
                if(pressed && !longClickFired){
                    long held=System.currentTimeMillis()-pressStartTime;
                    if(held>=LONG_CLICK_MS){
                        longClickFired=true;
                        if(onLongClickListener!=null) onLongClickListener.onLongClick(this);
                    }
                }
                return true;

            case MotionEvent.ACTION_UP:
                if(pressed && contains(event.getX(), event.getY())){
                    if(!longClickFired && onClickListener!=null) onClickListener.onClick(this);
                }
                pressed=false;
                longClickFired=false;
                return true;

            case MotionEvent.ACTION_CANCEL:
                pressed=false;
                longClickFired=false;
                return true;
        }
        return false;
    }

    public void performClick(){
        if(onClickListener!=null) onClickListener.onClick(this);
    }

    // ── draw ───────────────────────────────────────────────
    public void draw(Canvas canvas){
        if(!visible) return;
        if((backgroundColor>>24&0xFF)>0){
            Paint p=new Paint(); p.setColor(backgroundColor); canvas.drawRect(x,y,width,height,p);
        }
    }

    public void drawRelative(Canvas canvas, int wx, int wy){
        if(!visible) return;
        int rx=x-wx, ry=y-wy;
        if((backgroundColor>>24&0xFF)>0){
            Paint p=new Paint(); p.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,p);
        }
    }

    // ── XML attrs ──────────────────────────────────────────
    public void applyAttr(String name, String value){
        switch(name){
            case "x":               x=parseInt(value,x); break;
            case "y":               y=parseInt(value,y); break;
            case "width":           width=parseInt(value,width); break;
            case "height":          height=parseInt(value,height); break;
            case "id":              id=value; break;
            case "backgroundColor": backgroundColor=Paint.parseColor(value); break;
            case "enabled":         enabled=parseBool(value); break;
            case "visible":         visible=parseBool(value); break;
            case "alpha":           alpha=parseFloat(value,alpha); break;
        }
    }

    // ── helpers ────────────────────────────────────────────
    protected int     parseInt(String v,int def)  { try{return Integer.parseInt(v.trim());}catch(Exception e){return def;} }
    protected float   parseFloat(String v,float d){ try{return Float.parseFloat(v.trim());}catch(Exception e){return d;} }
    protected boolean parseBool(String v)          { return "true".equalsIgnoreCase(v.trim()); }
}
