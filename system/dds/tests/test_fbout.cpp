// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "fbout.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static void ch(fb_bitfield* c, uint32_t off, uint32_t len) { c->offset = off; c->length = len; c->msb_right = 0; }

static void mkscreen(fb_var_screeninfo* v, fb_fix_screeninfo* f, uint32_t bpp, uint32_t ro, uint32_t rl, uint32_t go, uint32_t gl, uint32_t bo, uint32_t bl) {
    memset(v, 0, sizeof *v);
    memset(f, 0, sizeof *f);
    v->xres = 64;
    v->yres = 48;
    v->bits_per_pixel = bpp;
    ch(&v->red, ro, rl);
    ch(&v->green, go, gl);
    ch(&v->blue, bo, bl);
    f->visual = FB_VISUAL_TRUECOLOR;
    f->line_length = 64 * (bpp / 8) + 16;
    f->smem_len = f->line_length * 48;
}
static void bgra(fb_var_screeninfo* v, fb_fix_screeninfo* f) { mkscreen(v, f, 32, 16, 8, 8, 8, 0, 8); }

static const FbFormat F_BGRA = {32, 16, 8, 8, 8, 0, 8};
static const FbFormat F_RGBA = {32, 0, 8, 8, 8, 16, 8};
static const FbFormat F_565 = {16, 11, 5, 5, 6, 0, 5};
static const FbFormat F_888 = {24, 16, 8, 8, 8, 0, 8};
static const FbFormat F_556 = {16, 11, 5, 6, 5, 0, 6};  // canais de tamanhos diferentes
static const FbFormat F_1555 = {16, 10, 5, 5, 5, 0, 5};

// Os bits sem canal (o byte do alfa em 32 bpp) nao sao definidos: o caminho rapido repassa o do
// back buffer e o generico grava zero. A comparacao ignora esse byte.
static bool same_px(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const FbFormat& f) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (!(f.bpp == 32 && i % 4 == 3) && a[i] != b[i]) return false;
    return true;
}

static bool bad(void (*mut)(fb_var_screeninfo*, fb_fix_screeninfo*)) {
    fb_var_screeninfo v;
    fb_fix_screeninfo f;
    bgra(&v, &f);
    mut(&v, &f);
    FbInfo o;
    return !fb_format_from(v, f, &o);
}

int main() {
    // ---- leitura do formato ----
    {
        fb_var_screeninfo v;
        fb_fix_screeninfo f;
        FbInfo o;
        bgra(&v, &f);
        check("bgra-ok", fb_format_from(v, f, &o) && o.w == 64 && o.h == 48 && o.stride == 64 * 4 + 16 && o.fmt.bpp == 32 && o.fmt.ro == 16 &&
                             o.fmt.bo == 0 && o.size == size_t(o.stride) * 48 && o.mem == nullptr && o.refresh_mhz == 60000);
        mkscreen(&v, &f, 16, 11, 5, 5, 6, 0, 5);
        check("rgb565-ok", fb_format_from(v, f, &o) && o.fmt.bpp == 16 && o.fmt.gl == 6 && o.stride == 64 * 2 + 16);
        mkscreen(&v, &f, 24, 16, 8, 8, 8, 0, 8);
        check("rgb888-ok", fb_format_from(v, f, &o) && o.fmt.bpp == 24);
        check("pseudocolor-recusado", bad([](fb_var_screeninfo*, fb_fix_screeninfo* f) { f->visual = FB_VISUAL_PSEUDOCOLOR; }));
        check("8bpp-recusado", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->bits_per_pixel = 8; }));
        check("nonstd-recusado", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->nonstd = 1; }));
        check("grayscale-recusado", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->grayscale = 1; }));
        check("canal-len0", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->green.length = 0; }));
        check("canal-len9", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->green.length = 9; v->green.offset = 0; v->red.offset = 16; }));
        check("canal-fora-da-palavra", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->red.offset = 28; }));
        check("canais-sobrepostos", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->green.offset = 12; }));
        check("verde-e-azul-sobrepostos", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->blue.offset = 4; }));
        check("canal-um-bit-alem-da-palavra", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->red.offset = 25; }));
        check("canal-encostando-no-fim", !bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->red.offset = 24; }));
        check("msb-right", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->blue.msb_right = 1; }));
        check("tela-zero", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->xres = 0; }));
        check("tela-enorme", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->xres = 20000; }));
        check("pan-x", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->xoffset = 1; }));
        check("pan-y", bad([](fb_var_screeninfo* v, fb_fix_screeninfo*) { v->yoffset = 1; }));
        check("linha-curta", bad([](fb_var_screeninfo*, fb_fix_screeninfo* f) { f->line_length = 64 * 4 - 1; f->smem_len = f->line_length * 48; }));
        check("memoria-curta", bad([](fb_var_screeninfo*, fb_fix_screeninfo* f) { f->smem_len -= 1; }));
        check("linha-enorme", bad([](fb_var_screeninfo*, fb_fix_screeninfo* f) { f->line_length = (1u << 20) + 4; f->smem_len = 0xFFFFFFFFu; }));
    }
    // ---- taxa de atualizacao ----
    {
        fb_var_screeninfo v;
        memset(&v, 0, sizeof v);
        v.xres = 640; v.yres = 480; v.left_margin = 48; v.right_margin = 16; v.hsync_len = 96;
        v.upper_margin = 33; v.lower_margin = 10; v.vsync_len = 2;
        check("refresh-sem-pixclock", fb_refresh_mhz(v) == 60000);
        v.pixclock = 39722;  // VGA 640x480: 59,94 Hz
        const uint32_t r = fb_refresh_mhz(v);
        check("refresh-vga", r > 59900 && r < 60000);
        v.pixclock = 1;
        check("refresh-absurdo-alto", fb_refresh_mhz(v) == 60000);
        v.pixclock = 4000000000u;
        check("refresh-absurdo-baixo", fb_refresh_mhz(v) == 60000);
    }
    // ---- conversao de um pixel conhecido ----
    {
        // B=0x10 G=0x80 R=0xF0 A=0xFF
        uint8_t back[16] = {0x10, 0x80, 0xF0, 0xFF};
        Rect r = {0, 0, 1, 1};
        uint8_t o[8];
        memset(o, 0xAA, sizeof o);
        fb_copy_rects(back, 16, o, 8, &r, 1, F_BGRA);
        check("px-bgra", o[0] == 0x10 && o[1] == 0x80 && o[2] == 0xF0 && o[3] == 0xFF && o[4] == 0xAA);
        memset(o, 0xAA, sizeof o);
        fb_copy_rects(back, 16, o, 8, &r, 1, F_RGBA);
        check("px-rgba", o[0] == 0xF0 && o[1] == 0x80 && o[2] == 0x10 && o[3] == 0xFF && o[4] == 0xAA);
        memset(o, 0xAA, sizeof o);
        fb_copy_rects(back, 16, o, 8, &r, 1, F_565);
        check("px-565", o[0] == 0x02 && o[1] == 0xF4 && o[2] == 0xAA);
        memset(o, 0xAA, sizeof o);
        fb_copy_rects(back, 16, o, 8, &r, 1, F_888);
        check("px-888", o[0] == 0x10 && o[1] == 0x80 && o[2] == 0xF0 && o[3] == 0xAA);
        memset(o, 0xAA, sizeof o);
        fb_copy_rects(back, 16, o, 8, &r, 1, F_1555);
        // R=0xF0>>3=0x1E<<10, G=0x80>>3=0x10<<5, B=0x10>>3=2 -> 0x7800|0x200|2
        check("px-1555", o[0] == 0x02 && o[1] == 0x7A && o[2] == 0xAA);
        memset(o, 0xAA, sizeof o);
        fb_copy_rects(back, 16, o, 8, &r, 1, F_556);
        // R=0xF0>>3=0x1E<<11, G=0x80>>3=0x10<<5... aqui G tem 5 bits em 6 e B 6 bits em 0
        // B=0x10>>2=4, G=0x80>>3=0x10<<6=0x400, R=0xF0>>3=0x1E<<11=0xF000 -> 0xF404
        check("px-556-canais-diferentes", o[0] == 0x04 && o[1] == 0xF4 && o[2] == 0xAA);
        uint8_t w[4] = {0xFF, 0xFF, 0xFF, 0xFF}, z[4] = {0, 0, 0, 0};
        memset(o, 0xAA, sizeof o);
        fb_copy_rects(w, 4, o, 8, &r, 1, F_565);
        check("branco-565", o[0] == 0xFF && o[1] == 0xFF);
        fb_copy_rects(z, 4, o, 8, &r, 1, F_565);
        check("preto-565", o[0] == 0 && o[1] == 0);
    }
    // ---- so o retangulo muda; o resto do fb (e o padding) fica como estava ----
    {
        const FbFormat fm[] = {F_BGRA, F_RGBA, F_565, F_888, F_1555};
        const char* nm[] = {"bgra", "rgba", "565", "888", "1555"};
        for (int k = 0; k < 5; k++) {
            const uint32_t bytes = fm[k].bpp / 8, W = 20, H = 12, bs = W * 4, fs = W * bytes + 8;
            std::vector<uint8_t> back(bs * H), fb(fs * H, 0xAA);
            for (auto& b : back) b = uint8_t(rnd());
            Rect rc[2] = {{3, 2, 9, 5}, {10, 7, 20, 12}};
            fb_copy_rects(back.data(), bs, fb.data(), fs, rc, 2, fm[k]);
            bool outside_ok = true, inside_changed = true;
            for (uint32_t y = 0; y < H; y++)
                for (uint32_t x = 0; x < fs; x++) {
                    bool in = false;
                    for (auto& q : rc)
                        if (int(y) >= q.y0 && int(y) < q.y1 && int(x) >= int(q.x0 * bytes) && int(x) < int(q.x1 * bytes)) in = true;
                    if (!in && fb[y * fs + x] != 0xAA) outside_ok = false;
                }
                        std::vector<uint8_t> ref(fs * H, 0xAA);
            fb_copy_rects_generic(back.data(), bs, ref.data(), fs, rc, 2, fm[k]);
            inside_changed = same_px(ref, fb, fm[k]);
            char name[64];
            snprintf(name, sizeof name, "fora-do-retangulo-intacto-%s", nm[k]);
            check(name, outside_ok);
            snprintf(name, sizeof name, "caminho-rapido-igual-ao-generico-%s", nm[k]);
            check(name, inside_changed);
        }
    }
    // ---- fuzz: rapido == generico, retangulos aleatorios, vazios e sobrepostos ----
    {
        bool ok = true;
        const FbFormat fm[] = {F_BGRA, F_RGBA, F_565, F_888};
        for (int it = 0; it < 300 && ok; it++) {
            const FbFormat& f = fm[rnd() % 4];
            const uint32_t W = 1 + rnd() % 40, H = 1 + rnd() % 20, bs = W * 4 + (rnd() % 3) * 4, fs = W * (f.bpp / 8) + (rnd() % 3) * 4;
            std::vector<uint8_t> back(size_t(bs) * H), a(size_t(fs) * H, 0x55), b(size_t(fs) * H, 0x55);
            for (auto& x : back) x = uint8_t(rnd());
            Rect rc[kDamageMax];
            const uint32_t n = rnd() % (kDamageMax + 1);
            for (uint32_t i = 0; i < n; i++) {
                int32_t x0 = int32_t(rnd() % W), x1 = int32_t(rnd() % (W + 1)), y0 = int32_t(rnd() % H), y1 = int32_t(rnd() % (H + 1));
                rc[i] = Rect{x0, y0, x1, y1};  // pode ficar vazio (x1 <= x0)
            }
            fb_copy_rects(back.data(), bs, a.data(), fs, rc, n, f);
            fb_copy_rects_generic(back.data(), bs, b.data(), fs, rc, n, f);
            if (!same_px(a, b, f)) ok = false;
        }
        check("fuzz-rapido-igual-generico", ok);
    }
    // ---- Fbdev: o que nao e framebuffer e recusado ----
    {
        Fbdev d;
        check("fbdev-inexistente", !d.open_dev("/dev/nao-existe-fb") && d.info().mem == nullptr);
        check("fbdev-dev-null", !d.open_dev("/dev/null") && d.info().mem == nullptr);
        char path[128];
        snprintf(path, sizeof path, "%s/fbout-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
        const int fd = open(path, O_CREAT | O_RDWR, 0600);
        if (fd >= 0) { (void)!write(fd, "x", 1); close(fd); }
        check("fbdev-arquivo-comum", !d.open_dev(path) && d.info().mem == nullptr);
        unlink(path);
        d.close_dev();
        check("fbdev-fechar-duas-vezes", d.info().mem == nullptr);
    }
    if (failures) { printf("%d FALHOU\n", failures); return 1; }
    printf("todos os testes passaram\n");
    return 0;
}
