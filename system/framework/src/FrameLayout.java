package framework;
import java.util.*;
public class FrameLayout extends View {
    private List<View> children=new ArrayList<>();
    public FrameLayout(){ super(); backgroundColor=Paint.argb(0,0,0,0); }
    public FrameLayout(int x,int y,int w,int h){ super(x,y,w,h); backgroundColor=Paint.argb(0,0,0,0); }
    public void addChild(View v)  { children.add(v); }
    public void removeChild(View v){ children.remove(v); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx,wy);
    }
}
