package framework;
public class DatePicker extends View {
    private int day=1; private int month=1; private int year=2025;
    private int textColor=Paint.rgb(220,220,220); private float textSize=16;
    private int headerColor=Paint.rgb(40,80,140); private int accentColor=Paint.rgb(80,140,255);
    private Runnable onChanged;
    private static final String[] MONTHS={"Jan","Fev","Mar","Abr","Mai","Jun","Jul","Ago","Set","Out","Nov","Dez"};
    public DatePicker(){ super(); this.backgroundColor=Paint.rgb(35,35,45); }
    public DatePicker(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,45); }
    public void setDay(int d)           { this.day=Math.max(1,Math.min(31,d)); }
    public void setMonth(int m)         { this.month=Math.max(1,Math.min(12,m)); }
    public void setYear(int y)          { this.year=y; }
    public int  getDay()                { return day; }
    public int  getMonth()              { return month; }
    public int  getYear()               { return year; }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "day":   day=parseInt(value,day); break;
            case "month": month=parseInt(value,month); break;
            case "year":  year=parseInt(value,year); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,12,12,bg);
        // header
        Paint hdr=new Paint(); hdr.setColor(headerColor); canvas.drawRoundRect(rx,ry,width,40,12,12,hdr);
        Paint hp=new Paint(); hp.setColor(Paint.rgb(255,255,255)); hp.setTextSize(15);
        String header=MONTHS[month-1]+" "+year;
        canvas.drawText(header,rx+width/2-(int)(header.length()*8f),ry+26,hp);
        // setas header
        canvas.drawText("◀",rx+8,ry+26,hp); canvas.drawText("▶",rx+width-22,ry+26,hp);
        // dias da semana
        String[] days={"D","S","T","Q","Q","S","S"};
        int cw=width/7;
        Paint dp=new Paint(); dp.setColor(Paint.rgb(150,150,170)); dp.setTextSize(12);
        for(int i=0;i<7;i++) canvas.drawText(days[i],rx+i*cw+cw/2-5,ry+58,dp);
        // grid dias
        Paint tp2=new Paint(); tp2.setColor(textColor); tp2.setTextSize(13);
        Paint sel=new Paint(); sel.setColor(accentColor);
        for(int d=1;d<=28;d++){
            int col=(d-1)%7, row=(d-1)/7;
            int dx=rx+col*cw+cw/2-7, dy=ry+70+row*24;
            if(d==day){ canvas.drawCircle(dx+7,dy-5,12,sel); Paint wp=new Paint(); wp.setColor(0xFFFFFFFF); wp.setTextSize(13); canvas.drawText(String.valueOf(d),dx,dy,wp); }
            else canvas.drawText(String.valueOf(d),dx,dy,tp2);
        }
    }
}
