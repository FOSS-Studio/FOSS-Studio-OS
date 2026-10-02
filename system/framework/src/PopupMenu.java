package framework;
import java.util.*;
public class PopupMenu extends View {
    private List<String> items=new ArrayList<>(); private int hovered=-1;
    private int itemHeight=40; private int textColor=Paint.rgb(220,220,220);
    private float textSize=14; private int dividerColor=Paint.rgb(50,50,65);
    private int hoverColor=Paint.rgb(40,80,140); private Runnable onItemClick;
    private int selectedIndex=-1;
    public PopupMenu(){ super(); this.backgroundColor=Paint.rgb(35,35,48); width=180; }
    public PopupMenu(int x,int y){ super(x,y,180,0); this.backgroundColor=Paint.rgb(35,35,48); }
    public void addItem(String item)       { items.add(item); height=items.size()*itemHeight+8; }
    public void clearItems()               { items.clear(); height=0; }
    public int  getSelectedIndex()         { return selectedIndex; }
    public String getSelectedItem()        { return selectedIndex>=0?items.get(selectedIndex):""; }
    public void setOnItemClick(Runnable r) { this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "textColor":    textColor=Paint.parseColor(value); break;
            case "textSize":     textSize=parseFloat(value,textSize); break;
            case "itemHeight":   itemHeight=parseInt(value,itemHeight); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        // sombra
        Paint shadow=new Paint(); shadow.setColor(Paint.argb(80,0,0,0)); canvas.drawRoundRect(rx+4,ry+4,width,height,8,8,shadow);
        // fundo
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        for(int i=0;i<items.size();i++){
            int iy=ry+4+i*itemHeight;
            if(i==hovered){ Paint hov=new Paint(); hov.setColor(hoverColor); canvas.drawRect(rx+2,iy,width-4,itemHeight,hov); }
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(items.get(i),rx+16,iy+(int)(itemHeight/2f+textSize/3f),tp);
            if(i<items.size()-1){ Paint div=new Paint(); div.setColor(dividerColor); canvas.drawRect(rx+8,iy+itemHeight-1,width-16,1,div); }
        }
    }
}
