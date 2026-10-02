package framework;
import java.util.*;
public class ScrollView extends View {
    private List<View> children=new ArrayList<>(); private int scrollY=0;
    private int contentHeight=0;
    public ScrollView(){ super(); this.backgroundColor=Paint.argb(0,0,0,0); }
    public ScrollView(int x,int y,int w,int h){ super(x,y,w,h); }
    public void addChild(View v){ children.add(v); contentHeight=Math.max(contentHeight,v.getY()+v.getHeight()); }
    public void scrollTo(int y){ this.scrollY=Math.max(0,Math.min(contentHeight-height,y)); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        super.drawRelative(canvas,wx,wy);
        for(View v:children) v.drawRelative(canvas,wx,wy-scrollY);
        // scrollbar
        if(contentHeight>height){
            int sbh=(int)((float)height/contentHeight*height);
            int sby=(y-wy)+(int)((float)scrollY/contentHeight*height);
            Paint sb=new Paint(); sb.setColor(Paint.rgb(80,80,100)); canvas.drawRect(x-wx+width-4,sby,4,sbh,sb);
        }
    }
}
