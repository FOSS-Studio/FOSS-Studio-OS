package framework;
import java.util.*;
public class ListView extends View {
    private List<String> items=new ArrayList<>(); private int selected=-1;
    private int textColor=Paint.rgb(220,220,220); private float textSize=15;
    private int itemHeight=44; private int dividerColor=Paint.rgb(50,50,60);
    private int selectedColor=Paint.rgb(40,80,140); private Runnable onItemClick;
    private int scrollOffset=0;
    public ListView(){ super(); this.backgroundColor=Paint.rgb(28,28,35); }
    public ListView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(28,28,35); }
    public void addItem(String item)        { items.add(item); }
    public void setItems(List<String> list) { items=new ArrayList<>(list); }
    public void clearItems()                { items.clear(); }
    public int  getSelected()               { return selected; }
    public String getSelectedItem()         { return (selected>=0&&selected<items.size())?items.get(selected):""; }
    public void setOnItemClick(Runnable r)  { this.onItemClick=r; }
    public void setTextColor(int c)         { this.textColor=c; }
    public void setTextSize(float s)        { this.textSize=s; }
    public void setItemHeight(int h)        { this.itemHeight=h; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "textColor":    textColor=Paint.parseColor(value); break;
            case "textSize":     textSize=parseFloat(value,textSize); break;
            case "itemHeight":   itemHeight=parseInt(value,itemHeight); break;
            case "dividerColor": dividerColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        int visibleItems=height/itemHeight;
        for(int i=0;i<Math.min(items.size(),visibleItems+1);i++){
            int iy=ry+i*itemHeight;
            if(iy>ry+height) break;
            if(i==selected){ Paint sel=new Paint(); sel.setColor(selectedColor); canvas.drawRect(rx,iy,width,itemHeight,sel); }
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(items.get(i),rx+12,iy+(int)(itemHeight/2f+textSize/3f),tp);
            if(i<items.size()-1){ Paint div=new Paint(); div.setColor(dividerColor); canvas.drawRect(rx,iy+itemHeight-1,width,1,div); }
        }
        // scrollbar
        if(items.size()>visibleItems){
            int sbh=(int)((float)visibleItems/items.size()*height);
            int sby=ry+(int)((float)scrollOffset/items.size()*height);
            Paint sb=new Paint(); sb.setColor(Paint.rgb(80,80,100)); canvas.drawRect(rx+width-4,sby,4,sbh,sb);
        }
    }
}
