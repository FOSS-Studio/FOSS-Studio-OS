package framework;
import java.util.ArrayList;
import java.util.List;
public class Spinner extends View {
    private List<String> items=new ArrayList<>(); private int selected=0;
    private int textColor=Paint.rgb(220,220,220); private float textSize=15;
    private int borderColor=Paint.rgb(80,80,100); private Runnable onSelected;
    public Spinner(){ super(); this.backgroundColor=Paint.rgb(40,40,50); }
    public Spinner(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(40,40,50); }
    public void addItem(String item)       { items.add(item); }
    public void setSelected(int i)         { if(i>=0&&i<items.size()) selected=i; }
    public int  getSelected()              { return selected; }
    public String getSelectedItem()        { return items.isEmpty()?"":items.get(selected); }
    public void setOnSelected(Runnable r)  { this.onSelected=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "textColor":   textColor=Paint.parseColor(value); break;
            case "textSize":    textSize=parseFloat(value,textSize); break;
            case "borderColor": borderColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        Paint border=new Paint(); border.setColor(borderColor); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,8,8,border);
        String label=items.isEmpty()?"(vazio)":items.get(selected);
        Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
        canvas.drawText(label, rx+10, ry+(int)(height/2f+textSize/3f), tp);
        // seta
        Paint arrow=new Paint(); arrow.setColor(Paint.rgb(160,160,160)); arrow.setTextSize(14);
        canvas.drawText("▼", rx+width-22, ry+(int)(height/2f+5f), arrow);
    }
}
