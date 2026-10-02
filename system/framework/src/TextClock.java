package framework;
import java.util.*;
public class TextClock extends View {
    private String format="HH:mm:ss"; private int textColor=Paint.rgb(220,220,220);
    private float textSize=24; private boolean showDate=false;
    public TextClock(){ super(); }
    public TextClock(int x,int y,int w,int h){ super(x,y,w,h); }
    public void setFormat(String f)    { this.format=f; }
    public void setTextColor(int c)    { this.textColor=c; }
    public void setTextSize(float s)   { this.textSize=s; }
    public void setShowDate(boolean s) { this.showDate=s; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "format":    format=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            case "showDate":  showDate=parseBool(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        Calendar cal=Calendar.getInstance();
        String time=String.format("%02d:%02d:%02d",cal.get(Calendar.HOUR_OF_DAY),cal.get(Calendar.MINUTE),cal.get(Calendar.SECOND));
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(time,x-wx,y-wy+(int)textSize,tp);
        if(showDate){
            String date=String.format("%02d/%02d/%04d",cal.get(Calendar.DAY_OF_MONTH),cal.get(Calendar.MONTH)+1,cal.get(Calendar.YEAR));
            Paint dp=new Paint(); dp.setColor(Paint.rgb(160,160,180)); dp.setTextSize(textSize*0.6f);
            canvas.drawText(date,x-wx,y-wy+(int)(textSize*1.8f),dp);
        }
    }
}
