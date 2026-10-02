package framework;
public interface OnTouchListener {
    /** Retorna true para consumir o evento (não propaga) */
    boolean onTouch(View v, MotionEvent event);
}
