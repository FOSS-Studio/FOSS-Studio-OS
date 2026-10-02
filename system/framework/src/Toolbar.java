package framework;
import java.util.*;
public class Toolbar extends View {
    private String title=""; private String subtitle=""; private boolean showBack=false;
    private List<String> actionIcons=new ArrayList<>();
    private int titleColor=Paint.rgb(255,255,255); private int subtitleColor=Paint.rgb(180,200,220);
    private int iconColor=Paint.rgb(255,255,255); private Runnable onBackClick;
    public Toolbar(){ super(); this.backgroundColor=Paint.rgb(28,45,100); height=56; }
    public Toolbar(int x,int y,int w){ super(x,y,w,56); this.backgroundColor=Paint.rgb(28,45,100); }
    public void setTitle(String t)         { this.title=t; }
    public void setSubtitle(String s)      { this.subtitle=s; }
    public void setShowBack(boolean b)     { this.showBack=b; }
    public void addAction(String icon)     { actionIcons.add(icon); }
    public void setOnBackClick(Runnable r) { this.onBackClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "title":       title=value; break;
            case "subtitle":    subtitle=value; break;
            case "showBack":    showBack=parseBool(value); break;
            case "titleColor":  titleColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // sombra inferior
        Paint shadow=new Paint(); shadow.setColor(Paint.argb(60,0,0,0)); canvas.drawRect(rx,ry+height,width,3,shadow);
        int tx=rx+16;
        if(showBack){
            Paint bp=new Paint(); bp.setColor(iconColor); bp.setTextSize(22);
            canvas.drawText("←",rx+8,ry+36,bp); tx=rx+48;
        }
        Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(18);
        canvas.drawText(title,tx,ry+(subtitle.isEmpty()?36:26),tp);
        if(!subtitle.isEmpty()){
            Paint sp=new Paint(); sp.setColor(subtitleColor); sp.setTextSize(12);
            canvas.drawText(subtitle,tx,ry+44,sp);
        }
        // ações
        int ax=rx+width-8;
        for(int i=actionIcons.size()-1;i>=0;i--){
            ax-=40;
            Paint ap=new Paint(); ap.setColor(iconColor); ap.setTextSize(20);
            canvas.drawText(actionIcons.get(i),ax,ry+36,ap);
        }
    }
}
