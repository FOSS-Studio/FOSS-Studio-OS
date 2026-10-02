package framework;
import java.util.*;
public class AutoCompleteTextView extends View {
    private String text=""; private String hint=""; private List<String> suggestions=new ArrayList<>();
    private int textColor=Paint.rgb(220,220,220); private int hintColor=Paint.rgb(120,120,120);
    private float textSize=15; private boolean dropdownVisible=false;
    public AutoCompleteTextView(){ super(); this.backgroundColor=Paint.rgb(35,35,40); }
    public AutoCompleteTextView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(35,35,40); }
    public void setText(String t)            { this.text=t; }
    public void setHint(String h)            { this.hint=h; }
    public void setSuggestions(List<String> s){ this.suggestions=s; }
    public String getText()                  { return text; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "text":      text=value; break;
            case "hint":      hint=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,8,8,bg);
        Paint border=new Paint(); border.setColor(Paint.rgb(80,80,100)); border.setStyle(Paint.Style.STROKE); canvas.drawRoundRect(rx,ry,width,height,8,8,border);
        Paint tp=new Paint(); tp.setTextSize(textSize); tp.setColor(text.isEmpty()?hintColor:textColor);
        canvas.drawText(text.isEmpty()?hint:text,rx+10,ry+(int)(height/2f+textSize/3f),tp);
        // ícone dropdown
        Paint ap=new Paint(); ap.setColor(Paint.rgb(150,150,150)); ap.setTextSize(14);
        canvas.drawText("▼",rx+width-20,ry+(int)(height/2f+5f),ap);
    }
}
