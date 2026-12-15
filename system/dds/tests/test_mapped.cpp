// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// MmapAllocator com memfd de verdade, e o compositor por cima dele.
#include "compositor.h"
#include "mapped_alloc.h"
#include "memfd_alloc.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
static uint64_t g_now = 5000000000ull;
static uint64_t clk() { return g_now; }

static int maps() {  // quantos mapeamentos de buffer do DDS (memfd "dds-buf") o processo tem
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return -1;
    int n = 0;
    char line[512];
    while (fgets(line, sizeof line, f))
        if (strstr(line, "memfd:dds-buf")) n++;
    fclose(f);
    return n;
}

int main() {
    {  // memfd do buffer: sem exec, com o selo (quando o kernel conhece o flag)
        const long probe = syscall(__NR_memfd_create, "probe", 1u | 2u | 8u);
        const bool kernel_knows = probe >= 0;
        if (probe >= 0) close(int(probe));
        MemfdAllocator a;
        const uint64_t h = a.alloc(4096);
        const int fd = MemfdAllocator::fd_of(h);
        const int seals = h ? fcntl(fd, 1034 /* F_GET_SEALS */) : -1;
        struct stat st;
        const bool st_ok = h && fstat(fd, &st) == 0;
        check("memfd-do-buffer-nasce-bem", h != 0 && (seals & 7) == 7);
        check("memfd-sem-exec-quando-o-kernel-sabe", !kernel_knows || (seals >= 0 && (seals & 0x20) != 0 && st_ok && (st.st_mode & 0111) == 0));
        a.release(h);
    }
    {
        MmapAllocator a;
        const int maps0 = maps();
        const uint64_t h = a.alloc(8192);
        check("aloca-e-aparece-nos-mapeamentos", h != 0 && a.live() == 1 && a.size_of(h) == 8192 && maps() == maps0 + 1);
        uint8_t* p = a.ptr_of(h);
        check("mapeado-para-escrita", p != nullptr && (p[0] = 7, p[8191] = 9, true));
        // o fd que o Server entrega ao app enxerga os mesmos bytes
        const int fd = MemfdAllocator::fd_of(h);
        void* q = mmap(nullptr, 8192, PROT_READ, MAP_SHARED, fd, 0);
        check("o-fd-do-app-ve-os-mesmos-bytes", q != MAP_FAILED && static_cast<uint8_t*>(q)[0] == 7 && static_cast<uint8_t*>(q)[8191] == 9);
        if (q != MAP_FAILED) munmap(q, 8192);
        a.release(h);
        check("liberar-desmapeia", a.ptr_of(h) == nullptr && a.size_of(h) == 0 && a.live() == 0);
        a.release(h);
        a.release(0);
        a.release(999999);
        check("liberar-de-novo-ou-lixo-e-inofensivo", a.live() == 0);
        check("handle-que-nunca-existiu", a.ptr_of(0) == nullptr && a.ptr_of(12345) == nullptr && a.ptr_of(~0ull) == nullptr && a.size_of(~0ull) == 0);
        check("tamanho-zero-e-grande-demais-recusados", a.alloc(0) == 0 && a.alloc(200ull << 20) == 0);
        const uint64_t h2 = a.alloc(4096), h3 = a.alloc(4096);
        check("dois-buffers-sao-memorias-diferentes", h2 != h3 && a.ptr_of(h2) != a.ptr_of(h3));
        a.release(h2);
        const uint64_t h4 = a.alloc(4096);
        check("fd-reaproveitado-vira-buffer-novo-e-zerado", h4 == h2 && a.ptr_of(h4)[0] == 0);
        a.release(h3);
        a.release(h4);
        check("tudo-liberado", a.live() == 0);
        check("nenhum-mapeamento-sobrou", maps0 >= 0 && maps() == maps0);
    }
    {  // do app ao pixel, com memoria de verdade
        MmapAllocator mem;
        Core core(CoreConfig{16, 12, 60000}, &mem);
        Scene scene(16, 12);
        Compositor comp(core, mem, scene, clk);
        uint32_t back[16 * 12];
        for (auto& p : back) p = 0xABABABABu;
        int c = -1;
        core.on_connect(10000, g_now, &c);
        auto pump = [&]() {
            for (int i = 0; i < 16 && core.action_count(); i++) {
                Action v[kMaxActions];
                const size_t n = core.action_count();
                for (size_t k = 0; k < n; k++) v[k] = core.action(k);
                core.clear_actions();
                for (size_t k = 0; k < n; k++) comp.on_action(v[k]);
            }
        };
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = kMsgHello;
        m.v[0] = kProtocolVersion;
        core.on_message(c, m, g_now);
        memset(&m, 0, sizeof m);
        m.type = kMsgCreateWindow;
        m.v[0] = 4;
        m.v[1] = 3;
        m.v[2] = 1;
        core.on_message(c, m, g_now);
        uint32_t win = 0;
        uint64_t h0 = 0;
        for (size_t i = 0; i < core.action_count(); i++) {
            if (core.action(i).kind == ActionKind::WindowCreated) win = core.action(i).win;
            if (core.action(i).kind == ActionKind::Send && core.action(i).msg.type == kMsgWindowBuffers) h0 = core.action(i).handles[0];
        }
        pump();
        uint32_t* px = reinterpret_cast<uint32_t*>(mem.ptr_of(h0));
        uint32_t w = 0, h = 0, stride = 0;
        core.geometry_of(win, &w, &h, &stride);
        for (uint32_t y = 0; y < 3; y++)
            for (uint32_t x = 0; x < 4; x++) px[y * (stride / 4) + x] = 0xFF112233u;
        memset(&m, 0, sizeof m);
        m.type = kMsgCommit;
        m.v[kCommitWin] = win;
        m.v[kCommitBuffer] = 0;
        m.v[kCommitW] = 4;
        m.v[kCommitH] = 3;
        core.on_message(c, m, g_now);
        pump();
        Rect out[kDamageMax];
        g_now += 20000000ull;
        comp.frame(g_now, reinterpret_cast<uint8_t*>(back), 16 * 4, out);
        pump();
        check("do-app-ao-pixel-com-memfd-de-verdade", back[0] == 0xFF112233u && back[2 * 16 + 3] == 0xFF112233u && back[4] == 0xFF000000u);
        core.on_disconnect(c);
        pump();
        g_now += 20000000ull;
        comp.frame(g_now, reinterpret_cast<uint8_t*>(back), 16 * 4, out);
        check("desconectar-devolve-toda-a-memoria", back[0] == 0xFF000000u && mem.live() == 0);
    }
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
