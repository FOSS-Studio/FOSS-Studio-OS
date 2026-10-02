package framework;
import java.util.*;
public class ViewPager extends View {
    private List<String> pageTitles=new ArrayList<>(); private int currentPage=0;
    private int indicatorColor=Paint.rgb(80,140,255); private int inactiveColor=Paint.rgb(60,60,80);
    private int titleColor=Paint.rgb(220,220,220); private Runnable onPageChanged;
    public ViewPager(){ super(); this.backgroundColor=Paint.rgb(25,25,35); }
    public ViewPager(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(25,25,35); }
    public void addPage(String title)       { pageTitles.add(title); }
    public int  getCurrentPage()            { return currentPage; }
    public void setPage(int p)              { if(p>=0&&p<pageTitles.size()) currentPage=p; }
    public void nextPage()                  { if(currentPage<pageTitles.size()-1){ currentPage++; if(onPageChanged!=null)onPageChanged.run(); } }
    public void prevPage()                  { if(currentPage>0){ currentPage--; if(onPageChanged!=null)onPageChanged.run(); } }
    public void setOnPageChanged(Runnable r){ this.onPageChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "indicatorColor": indicatorColor=Paint.parseColor(value); break;
            case "currentPage":    currentPage=parseInt(value,currentPage); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRect(rx,ry,width,height,bg);
        // área de conteúdo (placeholder)
        Paint area=new Paint(); area.setColor(Paint.rgb(35,35,48)); canvas.drawRect(rx,ry,width,height-30,area);
        if(!pageTitles.isEmpty()){
            Paint tp=new Paint(); tp.setColor(titleColor); tp.setTextSize(16);
            String title=pageTitles.get(currentPage);
            canvas.drawText("Página: "+title, rx+20, ry+height/2, tp);
        }
        // indicadores
        if(!pageTitles.isEmpty()){
            int total=pageTitles.size(), dotR=5, spacing=16;
            int startX=rx+width/2-(total*spacing)/2;
            for(int i=0;i<total;i++){
                Paint dp=new Paint(); dp.setColor(i==currentPage?indicatorColor:inactiveColor);
                canvas.drawCircle(startX+i*spacing,ry+height-12,i==currentPage?dotR:dotR-2,dp);
            }
        }
    }
}
