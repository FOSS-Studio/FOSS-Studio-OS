package framework;
import java.util.*;
public class AlertDialog extends View {
    private String title=""; private String message=""; private String positiveText="OK";
    private String negativeText=""; private String neutralText="";
    private Runnable onPositive, onNegative, onNeutral;
    private int titleColor=Paint.rgb(255,255,255); private int messageColor=Paint.rgb(180,180,200);
    private int buttonColor=Paint.rgb(80,140,255);
    private boolean visible=false;

    public AlertDialog(){ super(); this.backgroundColor=Paint.rgb(38,38,52); width=320; height=200; }
    public AlertDialog(int x,int y){ super(x,y,320,200); this.backgroundColor=Paint.rgb(38,38,52); }

    public void setTitle(String t)           { this.title=t; }
    public void setMessage(String m)         { this.message=m; }
    public void setPositiveButton(String t,Runnable r){ positiveText=t; onPositive=r; }
    public void setNegativeButton(String t,Runnable r){ negativeText=t; onNegative=r; }
    public void setNeutralButton(String t,Runnable r) { neutralText=t;  onNeutral=r; }
    public void show()                       { visible=true; }
    public void dismiss()                    { visible=false; }
    public boolean isVisible()               { return visible; }

    @Override public void applyAttr(String name,String value){
        switch(name){
            case "title":        title=value; break;
            case "message":      message=value; break;
            case "positiveText": positiveText=value; break;
            case "negativeText": negativeText=value; break;
            case "buttonColor":  buttonColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        if(!visible) return;
        int rx=x-wx, ry=y-wy;
        // overlay escuro
        Paint overlay=new Paint(); overlay.setColor(Paint.argb(160,0,0,0));
        canvas.drawRect(0,0,480,800,overlay);
        // card
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,16,16,bg);
        // título
        Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(18);
        canvas.drawText(title, rx+20, ry+32, tp);
        // separador
        Paint div=new Paint(); div.setColor(Paint.rgb(55,55,70)); canvas.drawRect(rx,ry+44,width,1,div);
        // mensagem
        Paint mp=new Paint(); mp.setColor(messageColor); mp.setTextSize(14);
        canvas.drawText(message, rx+20, ry+70, mp);
        // botões
        int bx=rx+width-20, btnW=90, btnH=34;
        if(!positiveText.isEmpty()){
            Paint bp=new Paint(); bp.setColor(buttonColor); canvas.drawRoundRect(bx-btnW,ry+height-50,btnW,btnH,8,8,bp);
            Paint btp=new Paint(); btp.setColor(Paint.rgb(255,255,255)); btp.setTextSize(13);
            canvas.drawText(positiveText,bx-btnW+10,ry+height-28,btp);
            bx-=btnW+8;
        }
        if(!negativeText.isEmpty()){
            Paint bp=new Paint(); bp.setColor(Paint.rgb(80,80,100)); canvas.drawRoundRect(bx-btnW,ry+height-50,btnW,btnH,8,8,bp);
            Paint btp=new Paint(); btp.setColor(Paint.rgb(220,220,220)); btp.setTextSize(13);
            canvas.drawText(negativeText,bx-btnW+10,ry+height-28,btp);
        }
    }
}
