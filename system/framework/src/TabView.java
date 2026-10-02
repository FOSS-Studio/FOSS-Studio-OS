package framework;
import java.util.*;
public class TabView extends View {
    private List<String> tabs=new ArrayList<>(); private int selected=0;
    private int activeColor=Paint.rgb(80,140,255); private int inactiveColor=Paint.rgb(60,60,75);
    private int textColor=Paint.rgb(220,220,220); private float textSize=14;
    private int indicatorColor=Paint.rgb(80,140,255); private Runnable onTabChanged;
    public TabView(){ super(); this.backgroundColor=Paint.rgb(28,28,38); }
    public TabView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(28,28,38); }
    public void addTab(String label)       { tabs.add(label); }
    public int  getSelected()              { return selected; }
    public String getSelectedTab()         { return tabs.isEmpty()?"":tabs.get(selected); }
    public void setSelected(int i)         { if(i>=0&&i<tabs.size()) selected=i; }
    public void setOnTabChanged(Runnable r){ this.onTabChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "activeColor":    activeColor=Paint.parseColor(value); break;
            case "inactiveColor":  inactiveColor=Paint.parseColor(value); break;
            case "textColor":      textColor=Paint.parseColor(value); break;
            case "indicatorColor": indicatorColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        if(tabs.isEmpty()) return;
        int tw=width/tabs.size();
        for(int i=0;i<tabs.size();i++){
            int tx=rx+i*tw;
            if(i==selected){ Paint act=new Paint(); act.setColor(activeColor); canvas.drawRect(tx,ry,tw,height,act); }
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(tabs.get(i),tx+tw/2-(int)(tabs.get(i).length()*textSize*0.28f),ry+(int)(height/2f+textSize/3f),tp);
            if(i==selected){ Paint ind=new Paint(); ind.setColor(indicatorColor); canvas.drawRect(tx,ry+height-3,tw,3,ind); }
        }
    }
}
