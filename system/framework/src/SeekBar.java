package framework;
public class SeekBar extends View {
    private int value=50; private int min=0; private int max=100;
    private int trackColor=Paint.rgb(60,60,70); private int fillColor=Paint.rgb(80,140,255);
    private int thumbColor=Paint.rgb(255,255,255); private boolean showValue=true;
    private Runnable onChanged;
    public SeekBar(){ super(); }
    public SeekBar(int x,int y,int w){ super(x,y,w,36); }
    public void setValue(int v)          { this.value=Math.max(min,Math.min(max,v)); }
    public int  getValue()               { return value; }
    public void setMin(int m)            { this.min=m; }
    public void setMax(int m)            { this.max=m; }
    public void setFillColor(int c)      { this.fillColor=c; }
    public void setThumbColor(int c)     { this.thumbColor=c; }
    public void setShowValue(boolean s)  { this.showValue=s; }
    public void setOnChanged(Runnable r) { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "value":      this.value=parseInt(value,this.value); break;
            case "min":        min=parseInt(value,min); break;
            case "max":        max=parseInt(value,max); break;
            case "fillColor":  fillColor=Paint.parseColor(value); break;
            case "thumbColor": thumbColor=Paint.parseColor(value); break;
            case "showValue":  showValue=parseBool(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy; int th=6; int ty=ry+(height-th)/2;
        // trilha
        Paint track=new Paint(); track.setColor(trackColor); canvas.drawRoundRect(rx,ty,width,th,3,3,track);
        // preenchimento
        float pct=(float)(value-min)/(max-min);
        int fw=(int)(width*pct);
        if(fw>0){ Paint fill=new Paint(); fill.setColor(fillColor); canvas.drawRoundRect(rx,ty,fw,th,3,3,fill); }
        // polegar
        int tx2=rx+fw; int tr=10;
        Paint thumb=new Paint(); thumb.setColor(thumbColor); canvas.drawCircle(tx2,ry+height/2,tr,thumb);
        // valor
        if(showValue){ Paint vp=new Paint(); vp.setColor(Paint.rgb(180,180,180)); vp.setTextSize(12);
            canvas.drawText(String.valueOf(value),rx+width+6,ry+height/2+5,vp); }
    }
}
