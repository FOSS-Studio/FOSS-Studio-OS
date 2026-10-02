import framework.*;

public class TesteApp extends Window {

    @Override
    public void onCreate() {
        setBackgroundColor(Paint.rgb(20, 20, 30));
        setSize(480, 800);
        setContentView("res/layout/main.xml");

        TextView title = (TextView) findViewById("title");
        title.setText("Teste");

        Button btn = (Button) findViewById("startBtn");
        btn.setOnClickListener(v -> {
            Toast.makeText(this, "Welcome!", Toast.SHORT).show();
        });
    }

    public static void main(String[] args) {
        new TesteApp().show();
    }
}
