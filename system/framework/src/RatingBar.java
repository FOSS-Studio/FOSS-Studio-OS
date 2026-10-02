package framework;
public class RatingBar extends View {
    private int stars=5; private float rating=0; private int starColor=Paint.rgb(255,200,0);
    private int emptyColor=Paint.rgb(80,80,80); private int starSize=28; private Runnable onChanged;
    public RatingBar(){ super(); }
    public RatingBar(int x,int y,int stars){ super(x,y,stars*32,32); this.stars=stars; }
    public void setRating(float r)      { this.rating=Math.max(0,Math.min(stars,r)); }
    public float getRating()            { return rating; }
    public void setStars(int s)         { this.stars=s; }
    public void setStarColor(int c)     { this.starColor=c; }
    public void setOnChanged(Runnable r){ this.onChanged=r; }
    @Override public void applyAttr(String name,String value){
        switch(name){
            case "rating":     rating=parseFloat(value,rating); break;
            case "stars":      stars=parseInt(value,stars); break;
            case "starColor":  starColor=Paint.parseColor(value); break;
            case "emptyColor": emptyColor=Paint.parseColor(value); break;
            case "starSize":   starSize=parseInt(value,starSize); break;
            default: super.applyAttr(name,value);
        }
    }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){
        int rx=x-wx, ry=y-wy;
        for(int i=0;i<stars;i++){
            Paint p=new Paint(); p.setColor(i<(int)rating?starColor:emptyColor); p.setTextSize(starSize);
            canvas.drawText("★", rx+i*(starSize+4), ry+starSize, p);
        }
    }
}
