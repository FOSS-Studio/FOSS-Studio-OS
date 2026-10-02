package framework;
import java.util.*;
public class GridView extends View {
    private List<String> items=new ArrayList<>(); private int columns=3;
    private int textColor=Paint.rgb(220,220,220); private float textSize=13;
    private int cellColor=Paint.rgb(38,38,48); private int selectedColor=Paint.rgb(40,80,140);
    private int gap=4; private int selected=-1; private Runnable onItemClick;
    public GridView(){ super(); this.backgroundColor=Paint.rgb(28,28,35); }
    public GridView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(28,28,35); }
    public void addItem(String item)       { items.add(item); }
    public void setColumns(int c)          { this.columns=c; }
    public int  getSelected()              { return selected; }
    public void setOnItemClick(Runnable r) { this.onItemClick=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "columns":   columns=parseInt(value,columns); break;
            case "textColor": textColor=Paint.parseColor(value); break;
            case "textSize":  textSize=parseFloat(value,textSize); break;
            case "cellColor": cellColor=Paint.parseColor(value); break;
            case "gap":       gap=parseInt(value,gap); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        int cellW=(width-(columns+1)*gap)/columns;
        int cellH=cellW;
        for(int i=0;i<items.size();i++){
            int col=i%columns, row=i/columns;
            int cx=rx+gap+col*(cellW+gap), cy=ry+gap+row*(cellH+gap);
            if(cy>ry+height) break;
            Paint cell=new Paint(); cell.setColor(i==selected?selectedColor:cellColor);
            canvas.drawRoundRect(cx,cy,cellW,cellH,8,8,cell);
            Paint tp=new Paint(); tp.setColor(textColor); tp.setTextSize(textSize);
            canvas.drawText(items.get(i),cx+6,cy+cellH/2+(int)(textSize/3f),tp);
        }
    }
}
