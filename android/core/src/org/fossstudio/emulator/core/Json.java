// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
package org.fossstudio.emulator.core;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/** JSON estrito e pequeno: inteiros viram Long, chave repetida e sobra no fim sao erro. */
public final class Json {
    private static final int MAX_DEPTH = 16;
    private final String s;
    private int i;

    private Json(String s) { this.s = s; }

    public static Object parse(String text) throws BadData {
        Json p = new Json(text);
        Object v = p.value(0);
        p.space();
        if (p.i != p.s.length()) throw new BadData("sobra depois do JSON");
        return v;
    }

    private void space() {
        while (i < s.length() && " \t\r\n".indexOf(s.charAt(i)) >= 0) i++;
    }

    private char peek() throws BadData {
        space();
        if (i >= s.length()) throw new BadData("JSON cortado");
        return s.charAt(i);
    }

    private void expect(char c) throws BadData {
        if (peek() != c) throw new BadData("esperava " + c);
        i++;
    }

    private Object value(int depth) throws BadData {
        if (depth > MAX_DEPTH) throw new BadData("JSON fundo demais");
        char c = peek();
        if (c == '{') {
            i++;
            Map<String, Object> m = new LinkedHashMap<>();
            if (peek() == '}') { i++; return m; }
            for (;;) {
                if (peek() != '"') throw new BadData("chave sem aspas");
                String k = string();
                expect(':');
                if (m.containsKey(k)) throw new BadData("chave repetida: " + k);
                m.put(k, value(depth + 1));
                if (peek() == ',') { i++; continue; }
                expect('}');
                return m;
            }
        }
        if (c == '[') {
            i++;
            List<Object> l = new ArrayList<>();
            if (peek() == ']') { i++; return l; }
            for (;;) {
                l.add(value(depth + 1));
                if (peek() == ',') { i++; continue; }
                expect(']');
                return l;
            }
        }
        if (c == '"') return string();
        if (s.startsWith("true", i)) { i += 4; return Boolean.TRUE; }
        if (s.startsWith("false", i)) { i += 5; return Boolean.FALSE; }
        if (s.startsWith("null", i)) { i += 4; return null; }
        return number();
    }

    private Object number() throws BadData {
        int start = i;
        while (i < s.length() && "+-.eE0123456789".indexOf(s.charAt(i)) >= 0) i++;
        String n = s.substring(start, i);
        if (!n.matches("-?(0|[1-9][0-9]*)(\\.[0-9]+)?([eE][+-]?[0-9]+)?")) throw new BadData("valor invalido");
        try {
            if (n.indexOf('.') < 0 && n.indexOf('e') < 0 && n.indexOf('E') < 0) return Long.valueOf(n);
        } catch (NumberFormatException e) {
            throw new BadData("numero grande demais");
        }
        return Double.valueOf(n);
    }

    private String string() throws BadData {
        i++;
        StringBuilder b = new StringBuilder();
        while (i < s.length()) {
            char c = s.charAt(i++);
            if (c == '"') return b.toString();
            if (c < 0x20) throw new BadData("controle dentro do texto");
            if (c != '\\') { b.append(c); continue; }
            if (i >= s.length()) break;
            char e = s.charAt(i++);
            int k = "\"\\/bfnrt".indexOf(e);
            if (k >= 0) { b.append("\"\\/\b\f\n\r\t".charAt(k)); continue; }
            if (e != 'u' || i + 4 > s.length() || !s.substring(i, i + 4).matches("[0-9a-fA-F]{4}")) throw new BadData("escape invalido");
            b.append((char) Integer.parseInt(s.substring(i, i + 4), 16));
            i += 4;
        }
        throw new BadData("texto sem fim");
    }

    public static String quote(String t) {
        StringBuilder b = new StringBuilder("\"");
        for (int k = 0; k < t.length(); k++) {
            char c = t.charAt(k);
            if (c == '"' || c == '\\') b.append('\\').append(c);
            else if (c < 0x20 || c > 0x7e) b.append(String.format("\\%c%04x", 'u', (int) c));
            else b.append(c);
        }
        return b.append('"').toString();
    }
}
