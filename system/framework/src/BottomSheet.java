package framework;
import java.util.*;
public class BottomSheet extends View {
    private String title=""; private List<String> items=new ArrayList<>();
    private int titleColor=Paint.rgb(255,255,255); private int itemTextColor=Paint.rgb(220,220,220);
    private int itemHeight=52; private int handleColor=Paint.rgb(80,80,100);
    private boolean visible=false; private Runnable onItemClick; private int clickedIndex=-1;
    public BottomSheet(){ super(); this.backgroundColor=Paint.rgb(28,28,40); }
    public BottomSheet(int screenW,int screenH){ super(0,screenH/2,screenW,screenH/2); this.backgroundColor=Paint.rgb(28,28,40); }
    public void setTitle(String t)        { this.title=t; }
    public void addItem(String item)      { items.add(item); height=80+items.size()*itemHeight; }
    public void show()                    { visible=true; }
    public void dismiss()                 { visible=false; }
    public boolean isVisible()            { return visible; }
    public int getClickedIndex()          { return clickedIndex; }
    public void setOnItemClick(Runnable r){ this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "title":      title=value; break;
            case "titleColor": titleColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        if(!visible) return;
        int rx=x-wx, ry=y-wy;
        Paint overlay=new Paint(); overlay.setColor(Paint.argb(140,0,0,0)); canvas.drawRect(0,0,480,ry,overlay);
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,20,20,bg);
        // handle
        Paint handle=new Paint(); handle.setColor(handleColor); canvas.drawRoundRect(rx+width/2-20,ry+10,40,4,2,2,handle);
        // título
        if(!title.isEmpty()){ Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(16); canvas.drawText(title,rx+20,ry+46,tp); }
        // itens
        for(int i=0;i<items.size();i++){
            int iy=ry+64+i*itemHeight;
            Paint div=new Paint(); div.setColor(Paint.rgb(40,40,55)); canvas.drawRect(rx,iy-1,width,1,div);
            Paint ip=new Paint(); ip.setColor(itemTextColor); ip.setTextSize(15);
            canvas.drawText(items.get(i),rx+20,iy+(int)(itemHeight/2f+5f),ip);
        }
    }
}
