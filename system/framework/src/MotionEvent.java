package framework;
public class MotionEvent {
    public static final int ACTION_DOWN  = 0;
    public static final int ACTION_UP    = 1;
    public static final int ACTION_MOVE  = 2;
    public static final int ACTION_CANCEL= 3;

    private int action, x, y, rawX, rawY;
    private long downTime, eventTime;

    public MotionEvent(int action, int x, int y){
        this.action=action; this.x=x; this.y=y;
        this.rawX=x; this.rawY=y;
        this.eventTime=System.currentTimeMillis();
        if(action==ACTION_DOWN) this.downTime=this.eventTime;
    }

    public int   getAction()    { return action; }
    public int   getX()         { return x; }
    public int   getY()         { return y; }
    public int   getRawX()      { return rawX; }
    public int   getRawY()      { return rawY; }
    public long  getDownTime()  { return downTime; }
    public long  getEventTime() { return eventTime; }

    public boolean isDown()   { return action==ACTION_DOWN; }
    public boolean isUp()     { return action==ACTION_UP; }
    public boolean isMove()   { return action==ACTION_MOVE; }

    @Override public String toString(){
        String[] names={"DOWN","UP","MOVE","CANCEL"};
        return "MotionEvent("+names[Math.min(action,3)]+" x="+x+" y="+y+")";
    }
}
