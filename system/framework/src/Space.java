package framework;
public class Space extends View {
    public Space(){ super(); }
    public Space(int x,int y,int w,int h){ super(x,y,w,h); }
    @Override public void applyAttr(String name,String value){ super.applyAttr(name,value); }
    @Override public void drawRelative(Canvas canvas,int wx,int wy){} // invisível
}
