package framework;
import java.util.*;
public class BottomNavigationBar extends View {
    public static class NavItem { String icon; String label; public NavItem(String i,String l){icon=i;label=l;} }
    private List<NavItem> items=new ArrayList<>(); private int selected=0;
    private int activeColor=Paint.rgb(80,140,255); private int inactiveColor=Paint.rgb(120,120,140);
    private float labelSize=11; private Runnable onChanged;
    public BottomNavigationBar(){ super(); this.backgroundColor=Paint.rgb(22,22,32); }
    public BottomNavigationBar(int x,int y,int w){ super(x,y,w,60); this.backgroundColor=Paint.rgb(22,22,32); }
    public void addItem(String icon,String label)  { items.add(new NavItem(icon,label)); }
    public int  getSelected()                      { return selected; }
    public void setSelected(int i)                 { if(i>=0&&i<items.size()) selected=i; }
    public void setActiveColor(int c)              { this.activeColor=c; }
    public void setOnChanged(Runnable r)            { this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "activeColor":   activeColor=Paint.parseColor(value); break;
            case "inactiveColor": inactiveColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        // fundo + linha superior
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        Paint line=new Paint(); line.setColor(Paint.rgb(45,45,60)); canvas.drawRect(rx,ry,width,1,line);
        if(items.isEmpty()) return;
        int iw=width/items.size();
        for(int i=0;i<items.size();i++){
            int ix=rx+i*iw; NavItem item=items.get(i);
            boolean active=i==selected;
            // indicador ativo
            if(active){ Paint ind=new Paint(); ind.setColor(activeColor); canvas.drawRect(ix+iw/2-16,ry,32,3,ind); }
            // ícone
            Paint ip=new Paint(); ip.setColor(active?activeColor:inactiveColor); ip.setTextSize(20);
            canvas.drawText(item.icon, ix+iw/2-10, ry+26, ip);
            // label
            Paint lp=new Paint(); lp.setColor(active?activeColor:inactiveColor); lp.setTextSize(labelSize);
            canvas.drawText(item.label, ix+iw/2-(int)(item.label.length()*labelSize*0.28f), ry+46, lp);
        }
    }
}
