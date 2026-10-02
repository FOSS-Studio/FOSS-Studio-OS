package framework;
public class SearchView extends View {
    private String query=""; private String hint="Pesquisar...";
    private int textColor=Paint.rgb(220,220,220); private int hintColor=Paint.rgb(120,120,120);
    private int iconColor=Paint.rgb(150,150,150); private float textSize=15;
    private Runnable onSearch;
    public SearchView(){ super(); this.backgroundColor=Paint.rgb(40,40,50); }
    public SearchView(int x,int y,int w,int h){ super(x,y,w,h); this.backgroundColor=Paint.rgb(40,40,50); }
    public void setQuery(String q)     { this.query=q; }
    public String getQuery()           { return query; }
    public void setHint(String h)      { this.hint=h; }
    public void setOnSearch(Runnable r){ this.onSearch=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "hint":      hint=value; break;
            case "query":     query=value; break;
            case "textColor": textColor=Paint.parseColor(value); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        Paint bg=new Paint(); bg.setColor(backgroundColor); canvas.drawRoundRect(rx,ry,width,height,height/2,height/2,bg);
        // ícone lupa
        Paint icon=new Paint(); icon.setColor(iconColor); icon.setTextSize(height*0.55f);
        canvas.drawText("⌕", rx+10, ry+(int)(height/2f+height*0.2f), icon);
        // texto
        Paint tp=new Paint(); tp.setTextSize(textSize);
        tp.setColor(query.isEmpty()?hintColor:textColor);
        canvas.drawText(query.isEmpty()?hint:query, rx+height+4, ry+(int)(height/2f+textSize/3f), tp);
    }
}
