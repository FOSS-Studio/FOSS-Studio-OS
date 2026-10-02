package framework;
import java.util.*;
public class StatusBar extends View {
    private String time="12:00"; private int battery=80; private boolean wifi=true;
    private boolean signal=true; private int textColor=Paint.rgb(255,255,255);
    public StatusBar(){ super(); this.backgroundColor=Paint.rgb(15,15,22); height=28; }
    public StatusBar(int screenW){ super(0,0,screenW,28); this.backgroundColor=Paint.rgb(15,15,22); }
    public void setTime(String t)    { this.time=t; }
    public void setBattery(int b)    { this.battery=Math.max(0,Math.min(100,b)); }
    public void setWifi(boolean w)   { this.wifi=w; }
    public void setSignal(boolean s) { this.signal=s; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "time":      time=value; break;
            case "battery":   battery=parseInt(value,battery); break;
            case "wifi":      wifi=parseBool(value); break;
            case "signal":    signal=parseBool(value); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // hora no centro
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(12);
        canvas.drawText(time, rx+width/2-(int)(time.length()*6.5f), ry+19, tp);
        // ícones direita
        int ix=rx+width-8;
        // bateria
        String bat=battery+"%";
        canvas.drawText(bat, ix-(int)(bat.length()*7f), ry+19, tp); ix-=(int)(bat.length()*7f)+4;
        if(wifi)   { canvas.drawText("▲", ix-16, ry+19, tp); ix-=20; }
        if(signal) { canvas.drawText("▐", ix-14, ry+19, tp); ix-=18; }
    }
}
