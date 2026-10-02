package com.teste.app;

import os.app.Activity;
import os.app.OSBundle;
import os.widget.OSText;

public class MainActivity extends OSActivity {

    @Override
    protected void onCreate(OSBundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);
    }
}
