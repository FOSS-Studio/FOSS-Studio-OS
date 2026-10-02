package framework;
public class TimePicker extends View {
    private int hour=12; private int minute=0; private boolean is24h=true;
    private int textColor=Paint.rgb(220,220,220); private float textSize=28;
    private int accentColor=Paint.rgb(80,140,255); private Runnable onChanged;
    public TimePicker(){ super(); this.backgroundColor=Paint.rgb(35,35,45); }
    public TimePicker(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,45); }
    public void setHour(int h)          { this.hour=Math.max(0,Math.min(is24h?23:12,h)); }
    public void setMinute(int m)        { this.minute=Math.max(0,Math.min(59,m)); }
    public int  getHour()               { return hour; }
    public int  getMinute()             { return minute; }
    public void set24h(boolean b)       { this.is24h=b; }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "hour":    hour=parseInt(value,hour); break;
            case "minute":  minute=parseInt(value,minute); break;
            case "is24h":   is24h=parseBool(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,12,12,bg);
        String time=String.format("%02d:%02d",hour,minute)+(is24h?"":(hour<12?" AM":" PM"));
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        int tw=(int)(time.length()*textSize*0.55f);
        canvas.drawText(time,rx+width/2-tw/2,ry+(int)(height/2f+textSize/3f),tp);
        // setas
        Paint ap=new Paint(); ap.setColor(accentColor); ap.setTextSize(14);
        canvas.drawText("▲",rx+width/2-tw/2-2,ry+20,ap);
        canvas.drawText("▼",rx+width/2-tw/2-2,ry+height-6,ap);
    }
}
