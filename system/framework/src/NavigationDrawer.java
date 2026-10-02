package framework;
import java.util.*;
public class NavigationDrawer extends View {
    private String header=""; private String subtitle=""; private List<String> menuItems=new ArrayList<>();
    private int selected=-1; private int headerBg=Paint.rgb(30,60,120);
    private int itemTextColor=Paint.rgb(220,220,220); private int selectedItemColor=Paint.rgb(40,80,160);
    private int itemHeight=48; private Runnable onItemClick;
    public NavigationDrawer(){ super(); this.backgroundColor=Paint.rgb(22,22,32); width=280; }
    public NavigationDrawer(int y,int h){ super(0,y,280,h); this.backgroundColor=Paint.rgb(22,22,32); }
    public void setHeader(String h)        { this.header=h; }
    public void setSubtitle(String s)      { this.subtitle=s; }
    public void addMenuItem(String item)   { menuItems.add(item); }
    public int  getSelected()              { return selected; }
    public void setSelected(int i)         { selected=i; }
    public void setOnItemClick(Runnable r) { this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "header":    header=value; break;
            case "subtitle":  subtitle=value; break;
            case "headerBg":  headerBg=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // header
        int hh=100;
        Paint hbg=new Paint(); hbg.setColor(headerBg); canvas.drawRect(rx,ry,width,hh,hbg);
        Paint ht=new Paint(); ht.setColor(Paint.rgb(255,255,255)); ht.setTextSize(18);
        canvas.drawText(header,rx+16,ry+60,ht);
        if(!subtitle.isEmpty()){ Paint st=new Paint(); st.setColor(Paint.rgb(180,200,230)); st.setTextSize(13); canvas.drawText(subtitle,rx+16,ry+82,st); }
        // itens
        for(int i=0;i<menuItems.size();i++){
            int iy=ry+hh+i*itemHeight;
            if(i==selected){ Paint sel=new Paint(); sel.setColor(selectedItemColor); canvas.drawRect(rx,iy,width,itemHeight,sel); }
            Paint tp=new Paint(); tp.setColor(itemTextColor); tp.setTextSize(15);
            canvas.drawText(menuItems.get(i),rx+20,iy+(int)(itemHeight/2f+5f),tp);
            Paint div=new Paint(); div.setColor(Paint.rgb(40,40,55)); canvas.drawRect(rx,iy+itemHeight-1,width,1,div);
        }
    }
}
