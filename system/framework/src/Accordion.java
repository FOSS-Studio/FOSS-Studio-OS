package framework;
import java.util.*;
public class Accordion extends View {
    public static class AccordionItem { String title; String content; boolean expanded=false; }
    private List<AccordionItem> items=new ArrayList<>();
    private int headerColor=Paint.rgb(38,38,55); private int contentColor=Paint.rgb(28,28,42);
    private int textColor=Paint.rgb(220,220,220); private int headerH=44; private int contentH=80;
    public Accordion(){ super(); this.backgroundColor=Paint.rgb(28,28,40); }
    public Accordion(int x,int y,int w){ super(x,y,w,0); this.backgroundColor=Paint.rgb(28,28,40); }
    public void addItem(String title,String content){
        AccordionItem it=new AccordionItem(); it.title=title; it.content=content;
        items.add(it); recalcHeight();
    }
    public void toggle(int i){ if(i>=0&&i<items.size()){ items.get(i).expanded=!items.get(i).expanded; recalcHeight(); } }
    private void recalcHeight(){ int h=0; for(AccordionItem it:items){ h+=headerH; if(it.expanded) h+=contentH; } height=h; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "headerColor":  headerColor=Paint.parseColor(value); break;
            case "contentColor": contentColor=Paint.parseColor(value); break;
            case "textColor":    textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy, cy=ry;
        for(AccordionItem it:items){
            Paint hbg=new Paint(); hbg.setColor(headerColor); canvas.drawRect(rx,cy,width,headerH,hbg);
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(14);
            canvas.drawText((it.expanded?"▼ ":"▶ ")+it.title, rx+14, cy+(int)(headerH/2f+5f), tp);
            Paint div=new Paint(); div.setColor(Paint.rgb(50,50,68)); canvas.drawRect(rx,cy+headerH-1,width,1,div);
            cy+=headerH;
            if(it.expanded){
                Paint cbg=new Paint(); cbg.setColor(contentColor); canvas.drawRect(rx,cy,width,contentH,cbg);
                Paint ct=new Paint(); ct.setColor(Paint.rgb(180,180,200)); ct.setTextSize(13);
                canvas.drawText(it.content,rx+20,cy+(int)(contentH/2f+5f),ct);
                cy+=contentH;
            }
        }
    }
}
