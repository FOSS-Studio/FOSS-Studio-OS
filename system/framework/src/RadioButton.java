package framework;
public class RadioButton extends View {
    private boolean checked=false; private String text=""; private int textColor=Paint.rgb(220,220,220);
    private float textSize=15; private int checkColor=Paint.rgb(80,140,255);
    private String groupId=""; private Runnable onChanged;
    public RadioButton(){ super(); }
    public RadioButton(int x,int y,String text){ super(x,y,200,28); this.text=text; }
    public void setChecked(boolean c)    { this.checked=c; }
    public boolean isChecked()           { return checked; }
    public void setText(String t)        { this.text=t; }
    public void setTextColor(int c)      { this.textColor=c; }
    public void setCheckColor(int c)     { this.checkColor=c; }
    public void setGroupId(String g)     { this.groupId=g; }
    public String getGroupId()           { return groupId; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    public void select()                 { checked=true; if(onChanged!=null) onChanged.run(); }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":       text=value; break;
            case "checked":    checked=parseBool(value); break;
            case "textColor":  textColor=Paint.parseColor(value); break;
            case "checkColor": checkColor=Paint.parseColor(value); break;
            case "textSize":   textSize=parseFloat(value,textSize); break;
            case "groupId":    groupId=value; break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy; int r=10;
        int cx2=rx+r, cy2=ry+height/2;
        // círculo externo
        Paint border=new Paint(); border.setColor(Paint.rgb(120,120,120)); border.setStyle(Paint.Style.STROKE);
        canvas.drawCircle(cx2,cy2,r,border);
        // círculo interno
        if(checked){ Paint fill=new Paint(); fill.setColor(checkColor); canvas.drawCircle(cx2,cy2,r-4,fill); }
        // texto
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(text, rx+r*2+8, ry+(int)(height/2f+textSize/3f), tp);
    }
}
