package framework;
import java.util.*;
public class HorizontalScrollView extends View {
    private List<View> children=new ArrayList<>(); private int scrollX=0; private int contentWidth=0;
    public HorizontalScrollView(){ super(); }
    public HorizontalScrollView(int x,int y,int w,int h){ super(x,y,w,h); }
    public void addChild(View v){ children.add(v); contentWidth=Math.max(contentWidth,v.getX()+v.getWidth()); }
    public void scrollTo(int x){ this.scrollX=Math.max(0,Math.min(contentWidth-width,x)); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx-scrollX,wy);
    }
}
