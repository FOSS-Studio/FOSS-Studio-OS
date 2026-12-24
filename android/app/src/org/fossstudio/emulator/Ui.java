// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator;

import android.app.Activity;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** As pecas das telas: cores e medidas do desenho aprovado. Tudo em codigo, sem biblioteca. */
final class Ui {
    static final int BG = 0xfff5f6f8, SURFACE = 0xffffffff, LINE = 0xffe5e7ec, TEXT = 0xff14161a, MUTED = 0xff575d68,
            ACCENT = 0xff2557d6, ACCENT_SOFT = 0xffeaf0fd, OK = 0xff14663a, OK_BG = 0xffe2f4e9, WARN = 0xff7a4800,
            WARN_BG = 0xfffff1d6, DANGER = 0xffb42318, DANGER_BG = 0xfffde8e6, GUEST = 0xff111317;

    final Activity a;

    Ui(Activity a) {
        this.a = a;
        a.getWindow().setStatusBarColor(BG);
        a.getWindow().setNavigationBarColor(BG);
        a.getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR);
    }

    int dp(int v) { return Math.round(v * a.getResources().getDisplayMetrics().density); }

    GradientDrawable shape(int fill, int radius, int stroke) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(dp(radius));
        if (stroke != 0) d.setStroke(dp(1), stroke);
        return d;
    }

    void tap(View v, int fill, int radius, int stroke, final Runnable r) {
        v.setBackground(new RippleDrawable(ColorStateList.valueOf(0x22000000), shape(fill, radius, stroke), shape(0xffffffff, radius, 0)));
        v.setOnClickListener(x -> r.run());
    }

    TextView text(String s, int sp, int color, boolean bold) {
        TextView t = new TextView(a);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        t.setLineSpacing(0, 1.15f);
        return t;
    }

    TextView title(String s) { return text(s, 28, TEXT, true); }

    TextView heading(String s) { return text(s, 17, TEXT, true); }

    TextView muted(String s) { return text(s, 14, MUTED, false); }

    TextView button(String label, int fg, int fill, int stroke, Runnable r) {
        TextView t = text(label, 16, fg, true);
        t.setGravity(Gravity.CENTER);
        t.setMinHeight(dp(52));
        t.setPadding(dp(16), dp(6), dp(16), dp(6));
        tap(t, fill, 16, stroke, r);
        return t;
    }

    TextView primary(String label, Runnable r) { return button(label, SURFACE, ACCENT, 0, r); }

    TextView secondary(String label, Runnable r) { return button(label, TEXT, SURFACE, LINE, r); }

    TextView chip(String label, int fg, int bg) {
        TextView t = text(label, 12, fg, true);
        t.setPadding(dp(10), dp(4), dp(10), dp(4));
        t.setBackground(shape(bg, 20, 0));
        return t;
    }

    LinearLayout column() {
        LinearLayout l = new LinearLayout(a);
        l.setOrientation(LinearLayout.VERTICAL);
        return l;
    }

    LinearLayout line() {
        LinearLayout l = new LinearLayout(a);
        l.setGravity(Gravity.CENTER_VERTICAL);
        return l;
    }

    LinearLayout card() {
        LinearLayout l = column();
        l.setBackground(shape(SURFACE, 20, LINE));
        l.setPadding(dp(16), dp(8), dp(16), dp(8));
        return l;
    }

    /** Linha de cartao: titulo, explicacao e algo a direita (pode ser null). */
    LinearLayout row(String title, String sub, View right, Runnable r) {
        LinearLayout l = line();
        l.setMinimumHeight(dp(56));
        l.setPadding(0, dp(8), 0, dp(8));
        LinearLayout texts = column();
        texts.addView(text(title, 15, TEXT, true));
        if (sub != null) texts.addView(text(sub, 13, MUTED, false));
        l.addView(texts, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        if (right != null) {
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            p.leftMargin = dp(12);
            l.addView(right, p);
        }
        if (r != null) l.setOnClickListener(v -> r.run());
        return l;
    }

    void add(LinearLayout parent, View child, int gapDp) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        p.topMargin = parent.getChildCount() == 0 ? 0 : dp(gapDp);
        parent.addView(child, p);
    }

    /** Segmentos de progresso (passo de 3). */
    View steps(int done) {
        LinearLayout l = line();
        for (int k = 0; k < 3; k++) {
            View v = new View(a);
            v.setBackground(shape(k < done ? ACCENT : LINE, 2, 0));
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, dp(4), 1);
            p.leftMargin = k == 0 ? 0 : dp(6);
            l.addView(v, p);
        }
        return l;
    }

    /** Tela com corpo que rola e botoes presos embaixo (footer pode ser null). */
    View page(LinearLayout body, LinearLayout footer) {
        LinearLayout root = column();
        root.setBackgroundColor(BG);
        body.setPadding(dp(20), dp(20), dp(20), dp(20));
        ScrollView s = new ScrollView(a);
        s.addView(body);
        root.addView(s, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        if (footer != null) {
            footer.setPadding(dp(20), dp(8), dp(20), dp(16));
            root.addView(footer);
        }
        return root;
    }
}
