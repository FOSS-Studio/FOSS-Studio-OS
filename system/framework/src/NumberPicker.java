package framework;
public class NumberPicker extends View {
    private int value=0; private int min=0; private int max=100; private int step=1;
    private int textColor=Paint.rgb(220,220,220); private float textSize=18;
    private int btnColor=Paint.rgb(55,55,70); private Runnable onChanged;
    public NumberPicker(){ super(); this.backgroundColor=Paint.rgb(35,35,45); }
    public NumberPicker(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,45); }
    public void setValue(int v)         { this.value=Math.max(min,Math.min(max,v)); }
    public int  getValue()              { return value; }
    public void setMin(int m)           { this.min=m; }
    public void setMax(int m)           { this.max=m; }
    public void setStep(int s)          { this.step=s; }
    public void increment()             { setValue(value+step); if(onChanged!=null)onChanged.run(); }
    public void decrement()             { setValue(value-step); if(onChanged!=null)onChanged.run(); }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "value":     this.value=parseInt(value,this.value); break;
            case "min":       min=parseInt(value,min); break;
            case "max":       max=parseInt(value,max); break;
            case "step":      step=parseInt(value,step); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy; int bw=40;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        // botão -
        Paint btn=new Paint(); btn.setColor(btnColor); canvas.drawRoundRect(rx+2,ry+2,bw,height-4,6,6,btn);
        Paint tp=new Paint(); tp.setColor(Paint.rgb(200,200,200)); tp.setTextSize(22);
        canvas.drawText("-",rx+12,ry+(int)(height/2f+8f),tp);
        // valor
        Paint vp=new Paint(); vp.setColor(textColor); vp.setTextSize(textSize);
        String sv=String.valueOf(value); canvas.drawText(sv,rx+width/2-(int)(sv.length()*textSize*0.28f),ry+(int)(height/2f+textSize/3f),vp);
        // botão +
        canvas.drawRoundRect(rx+width-bw-2,ry+2,bw,height-4,6,6,btn);
        canvas.drawText("+",rx+width-bw+6,ry+(int)(height/2f+8f),tp);
    }
}
