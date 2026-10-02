package framework;
public interface OnChangeListener<T> {
    void onChange(View v, T oldValue, T newValue);
}
