package framework;
public class ProgressBar extends View {
    private int progress=0; private int max=100; private boolean indeterminate=false;
    private int fillColor=Paint.rgb(80,140,255); private int trackColor=Paint.rgb(50,50,60);
    private int _anim=0;
    public ProgressBar(){ super(); }
    public ProgressBar(int x,int y,int w,int h){ super(x,y,w,h); }
    public void setProgress(int p)         { this.progress=Math.max(0,Math.min(max,p)); }
    public int  getProgress()              { return progress; }
    public void setMax(int m)              { this.max=m; }
    public void setIndeterminate(boolean i){ this.indeterminate=i; }
    public void setFillColor(int c)        { this.fillColor=c; }
    public void setTrackColor(int c)       { this.trackColor=c; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "progress":      progress=parseInt(value,progress); break;
            case "max":           max=parseInt(value,max); break;
            case "indeterminate": indeterminate=parseBool(value); break;
            case "fillColor":     fillColor=Paint.parseColor(value); break;
            case "trackColor":    trackColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint track=new Paint(); track.setColor(trackColor); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,track);
        if(indeterminate){
            // barra animada (posição fixa no render estático)
            int bw=width/3;
            Paint fill=new Paint(); fill.setColor(fillColor);
            canvas.drawRoundRect(rx+width/4,ry,bw,height,height/2,height/2,fill);
        } else {
            float pct=(float)progress/max;
            int fw=Math.max(height,(int)(width*pct));
            Paint fill=new Paint(); fill.setColor(fillColor);
            canvas.drawRoundRect(rx,ry,fw,height,height/2,height/2,fill);
            // texto %
            Paint tp=new Paint(); tp.setColor(Paint.rgb(255,255,255)); tp.setTextSize(height*0.65f);
            canvas.drawText(progress+"%", rx+fw/2-8, ry+(int)(height/2f+height*0.25f), tp);
        }
    }
}
