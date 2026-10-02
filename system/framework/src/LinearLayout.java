package framework;
import java.util.*;
public class LinearLayout extends View {
    private List<View> children=new ArrayList<>();
    private boolean horizontal=false; private int gap=0; private int padding=0;
    public LinearLayout(){ super(); backgroundColor=Paint.argb(0,0,0,0); }
    public LinearLayout(int x,int y,int w,int h){ super(x,y,w,h); backgroundColor=Paint.argb(0,0,0,0); }
    public void addChild(View v)         { children.add(v); layoutChildren(); }
    public void setHorizontal(boolean h) { this.horizontal=h; layoutChildren(); }
    public void setGap(int g)            { this.gap=g; layoutChildren(); }
    public void setPadding(int p)        { this.padding=p; layoutChildren(); }
    private void layoutChildren(){
        int cur=padding;
        for(View v:children){
            if(horizontal){ v.setPosition(x+cur,y+padding); cur+=v.getWidth()+gap; }
            else           { v.setPosition(x+padding,y+cur); cur+=v.getHeight()+gap; }
        }
    }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "horizontal": horizontal=parseBool(value); break;
            case "gap":        gap=parseInt(value,gap); break;
            case "padding":    padding=parseInt(value,padding); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx,wy);
    }
}
