// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ferramenta app. Por enquanto so: app keygen <arquivo> [--senha-fd N]
#include "keyfile.h"
#include "build.h"
#include "install.h"
#include "registry.h"
#include "remove.h"
#include <dirent.h>
#include <stdlib.h>
#include "output.h"
#include "package.h"
#include "scan.h"
#include "sysio.h"

#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
#include "monocypher.h"
}

namespace {

int usage() {
    fputs("uso:\n  app keygen <arquivo-da-chave> [--senha-fd N]\n"
          "  app pack <pasta> <chave> <saida.app> [--senha-fd N] [--nivel 1-19]\n"
          "  app verify <arquivo.app> [--full] [--chave-publica <hex64>]\n"
          "  app install <pacote.app> [--root <pasta>] [--downgrade]\n"
          "  app list [--root <pasta>] [--full]\n"
          "  app remove <id> [--manter-dados] [--sim] [--root <pasta>]\n", stderr);
    return 2;
}

bool write_all(int fd, const uint8_t* p, size_t n) {
    while (n > 0) {
        const ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (w == 0) return false;
        p += w;
        n -= size_t(w);
    }
    return true;
}

void to_hex(const uint8_t* p, size_t n, char* out) {
    static const char d[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = d[p[i] >> 4];
        out[2 * i + 1] = d[p[i] & 15];
    }
    out[2 * n] = 0;
}

bool parse_fd(const char* s, int* fd) {
    const size_t n = strlen(s);
    if (n == 0 || n > 4) return false;
    int v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + (s[i] - '0');
    }
    *fd = v;
    return true;
}

const char* pass_msg(PassError e) {
    switch (e) {
    case PassError::Empty: return "senha vazia";
    case PassError::TooLong: return "senha longa demais (máximo 1024 bytes)";
    case PassError::NoTerminal: return "sem terminal para pedir a senha (use --senha-fd)";
    case PassError::Interrupted: return "interrompido";
    default: return "falha ao ler a senha";
    }
}

bool get_password(bool use_fd, int fd, uint8_t* pass, size_t cap, size_t* n) {
    PassError e;
    if (use_fd) {
        e = read_password_fd(fd, pass, cap, n);
    } else {
        fputs("Atenção: se você esquecer a senha, a chave está perdida. "
              "Não há recuperação.\n", stderr);
        e = read_password_tty("Senha da chave: ", pass, cap, n);
        if (e == PassError::Ok) {
            uint8_t again[kKeyMaxPassword];
            size_t m = 0;
            e = read_password_tty("Repita a senha: ", again, sizeof again, &m);
            const bool same = (e == PassError::Ok) && m == *n && memcmp(again, pass, m) == 0;
            crypto_wipe(again, sizeof again);
            if (e == PassError::Ok && !same) {
                crypto_wipe(pass, cap);
                *n = 0;
                fputs("as senhas não são iguais\n", stderr);
                return false;
            }
        }
    }
    if (e != PassError::Ok) {
        fprintf(stderr, "%s\n", pass_msg(e));
        return false;
    }
    return true;
}

// Reabre o arquivo e confere que tem exatamente o que gravamos.
bool file_matches(const char* path, const uint8_t* want, size_t n) {
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st;
    bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && size_t(st.st_size) == n;
    uint8_t buf[kKeyFileSize];
    size_t got = 0;
    while (ok && got < n) {
        const ssize_t r = read(fd, buf + got, n - got);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) ok = false;
        else got += size_t(r);
    }
    close(fd);
    return ok && memcmp(buf, want, n) == 0;
}

int keygen(int argc, char** argv) {
    if (argc != 3 && argc != 5) return usage();
    const char* path = argv[2];
    bool use_fd = false;
    int pfd = -1;
    if (argc == 5) {
        if (strcmp(argv[3], "--senha-fd") != 0 || !parse_fd(argv[4], &pfd)) return usage();
        use_fd = true;
    }

    char pubpath[4096];
    const size_t pl = strlen(path);
    if (pl == 0 || pl + 5 > sizeof pubpath) {
        fputs("caminho inválido ou longo demais\n", stderr);
        return 1;
    }
    memcpy(pubpath, path, pl);
    memcpy(pubpath + pl, ".pub", 5);

    struct stat st;
    if (lstat(path, &st) == 0 || lstat(pubpath, &st) == 0) {
        fprintf(stderr, "%s ou %s já existe; não vou sobrescrever\n", path, pubpath);
        return 1;
    }

    uint8_t pass[kKeyMaxPassword];
    size_t pn = 0;
    if (!get_password(use_fd, pfd, pass, sizeof pass, &pn)) return 1;
    if (pn < kKeyMinPassword) {
        crypto_wipe(pass, sizeof pass);
        fprintf(stderr, "senha curta demais (mínimo %u bytes)\n", unsigned(kKeyMinPassword));
        return 1;
    }

    uint8_t rnd[72];  // semente 32 + sal 16 + nonce 24
    if (!random_bytes(rnd, sizeof rnd)) {
        crypto_wipe(pass, sizeof pass);
        fputs("o sistema não forneceu bytes aleatórios; nada foi criado\n", stderr);
        return 1;
    }

    fputs("Derivando a chave (Argon2id, 64 MiB)...\n", stderr);
    uint8_t file[kKeyFileSize], pub[32];
    const KeyError ke = keyfile_create(file, pub, rnd, rnd + 32, rnd + 48, pass, pn,
                                       kKeyDefaultMemKiB, kKeyDefaultPasses);
    crypto_wipe(rnd, sizeof rnd);
    crypto_wipe(pass, sizeof pass);
    if (ke != KeyError::Ok) {
        fputs(ke == KeyError::OutOfMemory ? "sem memória para o Argon2 (64 MiB)\n"
                                          : "falha ao criar a chave\n", stderr);
        return 1;
    }

    // Chave: O_EXCL, modo 0600. Se algo falhar antes de conferir, apagamos
    // (ninguem pode ter usado ainda).
    const int kf = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (kf < 0) {
        fprintf(stderr, "não consegui criar %s: %s\n", path, strerror(errno));
        return 1;
    }
    bool ok = fchmod(kf, 0600) == 0 && write_all(kf, file, sizeof file) && fsync(kf) == 0;
    if (close(kf) != 0) ok = false;
    if (ok) ok = file_matches(path, file, sizeof file);
    crypto_wipe(file, sizeof file);
    if (!ok) {
        (void)unlink(path);
        fputs("falha ao gravar a chave; o arquivo parcial foi apagado\n", stderr);
        return 1;
    }

    // .pub: hexadecimal de 64 caracteres e '\n'.
    char hex[66];
    to_hex(pub, 32, hex);
    hex[64] = '\n';
    hex[65] = 0;
    const int pf = open(pubpath, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    bool pub_ok = pf >= 0;
    if (pub_ok) {
        pub_ok = write_all(pf, (const uint8_t*)hex, 65) && fsync(pf) == 0;
        if (close(pf) != 0) pub_ok = false;
        if (!pub_ok) (void)unlink(pubpath);
    }
    if (!pub_ok) {
        fprintf(stderr, "A chave %s foi criada, mas não consegui gravar %s.\n"
                        "A chave NÃO foi apagada. Chave pública: %.64s\n",
                path, pubpath, hex);
        return 1;
    }

    fputs(hex, stdout);
    fflush(stdout);
    fprintf(stderr, "Chave criada: %s (modo 0600)\nChave pública: %s\n"
                    "Senha esquecida = chave perdida, sem recuperação.\n", path, pubpath);
    return 0;
}

// ---- pack ----

constexpr size_t kBig = 8400;
char g_tmp[kBig];

void on_term(int) {
    if (g_tmp[0]) (void)unlink(g_tmp);
    _exit(130);
}

void drop_tmp() {
    if (g_tmp[0]) (void)unlink(g_tmp);
    g_tmp[0] = 0;
}

struct Wipe {
    uint8_t* p;
    size_t n;
    ~Wipe() { crypto_wipe(p, n); }
};

bool parse_level(const char* s, int* lv) {
    const size_t n = strlen(s);
    if (n == 0 || n > 2) return false;
    int v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + (s[i] - '0');
    }
    if (v < 1 || v > 19) return false;
    *lv = v;
    return true;
}

// 1 = sim, 0 = nao, -1 = sem terminal
int ask_yes(const char* q) {
    const int fd = open("/dev/tty", O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) return -1;
    const ssize_t w = write(fd, q, strlen(q));
    (void)w;
    char line[8];
    size_t n = 0;
    for (;;) {
        char c;
        const ssize_t r = read(fd, &c, 1);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0 || c == '\n') break;
        if (n < sizeof line) line[n++] = c;
    }
    close(fd);
    return n == 1 && (line[0] == 's' || line[0] == 'S');
}

bool discard(void*, const uint8_t*, size_t) { return true; }

bool fd_pread(void* c, uint64_t off, void* buf, size_t n) {
    const int fd = *(int*)c;
    uint8_t* p = (uint8_t*)buf;
    while (n > 0) {
        const ssize_t r = pread(fd, p, n, off_t(off));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        p += r;
        n -= size_t(r);
        off += uint64_t(r);
    }
    return true;
}

const char* region_name(PkgRegion r) {
    switch (r) {
    case PkgRegion::Footer: return "rodapé";
    case PkgRegion::Header: return "cabeçalho";
    case PkgRegion::Manifest: return "manifesto";
    case PkgRegion::Index: return "índice";
    case PkgRegion::Signature: return "assinatura";
    case PkgRegion::Chunk: return "chunk";
    }
    return "?";
}

void print_pkg_error(const PackageError& e) {
    fprintf(stderr, "o pacote gerado não passou na verificação: %s #%u, código %d: %s\n",
            region_name(e.region), e.index, int(e.code), e.detail);
    if (e.code == PkgError::BadManifest)
        fprintf(stderr, "  manifesto, linha %u, código %d: %s\n", e.manifest.line,
                int(e.manifest.code), e.manifest.detail);
}

bool read_key_file(const char* path, uint8_t out[kKeyFileSize]) {
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "não consegui abrir a chave %s: %s\n", path, strerror(errno));
        return false;
    }
    struct stat st;
    bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && size_t(st.st_size) == kKeyFileSize;
    size_t got = 0;
    while (ok && got < kKeyFileSize) {
        const ssize_t r = read(fd, out + got, kKeyFileSize - got);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) ok = false;
        else got += size_t(r);
    }
    close(fd);
    if (!ok) fprintf(stderr, "%s não é um arquivo de chave (tipo ou tamanho)\n", path);
    return ok;
}

bool get_password_once(bool use_fd, int fd, uint8_t* pass, size_t cap, size_t* n) {
    const PassError e = use_fd ? read_password_fd(fd, pass, cap, n)
                               : read_password_tty("Senha da chave: ", pass, cap, n);
    if (e != PassError::Ok) {
        fprintf(stderr, "%s\n", pass_msg(e));
        return false;
    }
    return true;
}

int pack_inner(const char* root, const char* keypath, const char* outarg, bool use_fd,
               int pfd, int level, ScanResult& R) {
    if (!scan_dir(root, &R)) {
        fprintf(stderr, "problemas na pasta %s:\n", root);
        for (uint32_t i = 0; i < R.problems_kept; i++)
            fprintf(stderr, "  %s: %s\n", R.problems[i].path[0] ? R.problems[i].path : ".",
                    R.problems[i].msg);
        if (R.problem_total > R.problems_kept)
            fprintf(stderr, "  +%u problemas\n", R.problem_total - R.problems_kept);
        fputs("nada foi gravado\n", stderr);
        return 1;
    }

    // Nome final. Existindo, so com terminal e depois de perguntar.
    char final_path[4096];
    if (strlen(outarg) == 0 || strlen(outarg) >= sizeof final_path) {
        fputs("nome de saída vazio ou longo demais\n", stderr);
        return 1;
    }
    snprintf(final_path, sizeof final_path, "%s", outarg);
    struct stat st;
    if (lstat(final_path, &st) == 0) {
        char alt[4096];
        if (!next_free_name(outarg, alt, sizeof alt)) {
            fprintf(stderr, "%s já existe e não achei nome livre (até 99)\n", outarg);
            return 1;
        }
        if (use_fd) {
            fprintf(stderr, "%s já existe. Com --senha-fd não há como perguntar; o nome livre "
                            "seria %s. Apague ou renomeie o antigo, ou use outro nome.\n",
                    outarg, alt);
            return 1;
        }
        char q[kBig];
        snprintf(q, sizeof q, "%s já existe. Salvar como %s? [s/n] ", outarg, alt);
        const int a = ask_yes(q);
        if (a < 0) {
            fprintf(stderr, "%s já existe e não há terminal para perguntar; o nome livre "
                            "seria %s\n", outarg, alt);
            return 1;
        }
        if (a == 0) {
            fputs("cancelado; nada foi gravado\n", stderr);
            return 1;
        }
        snprintf(final_path, sizeof final_path, "%s", alt);
    }

    // Chave: formato antes de pedir a senha.
    uint8_t kf[kKeyFileSize];
    if (!read_key_file(keypath, kf)) return 1;
    if (memcmp(kf, "FSOAKEY\0", 8) != 0 || kf[8] != 1 || kf[9] || kf[10] || kf[11]) {
        fprintf(stderr, "%s não é um arquivo de chave deste formato\n", keypath);
        return 1;
    }
    uint8_t pass[kKeyMaxPassword];
    size_t pn = 0;
    Wipe wp{pass, sizeof pass};
    if (!get_password_once(use_fd, pfd, pass, sizeof pass, &pn)) return 1;
    uint8_t secret[64];
    Wipe ws{secret, sizeof secret};
    fputs("Abrindo a chave (Argon2id)...\n", stderr);
    const KeyError ke = keyfile_open(kf, pass, pn, secret);
    crypto_wipe(pass, sizeof pass);
    if (ke != KeyError::Ok) {
        switch (ke) {
        case KeyError::BadFormat: fputs("não é um arquivo de chave\n", stderr); break;
        case KeyError::BadParams: fputs("parâmetros da chave fora do limite\n", stderr); break;
        case KeyError::OutOfMemory: fputs("sem memória para o Argon2\n", stderr); break;
        default: fputs("senha errada ou arquivo corrompido\n", stderr); break;
        }
        return 1;
    }

    // Temporario na mesma pasta da saida.
    const char* slash = strrchr(final_path, '/');
    char tmp[kBig];
    const int tw = slash ? snprintf(tmp, sizeof tmp, "%.*s/.%s.tmp-%d", int(slash - final_path),
                                    final_path, slash + 1, int(getpid()))
                         : snprintf(tmp, sizeof tmp, ".%s.tmp-%d", final_path, int(getpid()));
    if (tw < 0 || size_t(tw) >= sizeof tmp) {
        fputs("caminho do temporário longo demais\n", stderr);
        return 1;
    }
    int fd = open(tmp, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0) {
        fprintf(stderr, "não consegui criar %s: %s\n", tmp, strerror(errno));
        return 1;
    }
    memcpy(g_tmp, tmp, size_t(tw) + 1);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
    if (fchmod(fd, 0644) != 0) {
        close(fd);
        drop_tmp();
        fputs("não consegui ajustar o modo do temporário\n", stderr);
        return 1;
    }

    fprintf(stderr, "Montando (zstd nível %d)...\n", level);
    BuildError be;
    memset(&be, 0, sizeof be);
    if (!build_package(root, R, secret, fd, level, &be)) {
        close(fd);
        drop_tmp();
        fprintf(stderr, "falha ao montar o pacote: %s\n", be.msg);
        return 1;
    }
    struct stat ost;
    if (fsync(fd) != 0 || fstat(fd, &ost) != 0) {
        close(fd);
        drop_tmp();
        fputs("falha ao gravar o pacote no disco\n", stderr);
        return 1;
    }

    // Verificacao final: estrutura, assinatura e TODOS os chunks.
    fputs("Verificando o pacote gerado...\n", stderr);
    int fdv = fd;
    Source src{fd_pread, &fdv, uint64_t(ost.st_size)};
    PackageError pe;
    memset(&pe, 0, sizeof pe);
    VerifiedPackage* vp = verify_package(src, &pe);
    if (!vp) {
        print_pkg_error(pe);
        close(fd);
        drop_tmp();
        return 1;
    }
    if (memcmp(vp->public_key(), secret + 32, 32) != 0) {
        fputs("a chave pública do pacote não bate com a da chave\n", stderr);
        free_verified(vp);
        close(fd);
        drop_tmp();
        return 1;
    }
    for (uint32_t i = 0; i < vp->index().file_count; i++) {
        if (!read_file(*vp, i, discard, nullptr, &pe)) {
            print_pkg_error(pe);
            free_verified(vp);
            close(fd);
            drop_tmp();
            return 1;
        }
    }
    char hex[65];
    to_hex(vp->public_key(), 32, hex);
    const unsigned nfiles = vp->index().file_count, nchunks = vp->index().chunk_count;
    free_verified(vp);
    if (close(fd) != 0) {
        drop_tmp();
        fputs("falha ao fechar o pacote\n", stderr);
        return 1;
    }

    switch (commit_output(g_tmp, final_path)) {
    case CommitResult::Ok:
        g_tmp[0] = 0;
        fprintf(stderr, "Pacote criado: %s (%llu bytes, %u entradas, %u chunks)\nChave pública: %s\n",
                final_path, (unsigned long long)ost.st_size, nfiles, nchunks, hex);
        return 0;
    case CommitResult::Exists:
        drop_tmp();
        fprintf(stderr, "%s passou a existir durante a montagem; não sobrescrevi\n", final_path);
        return 1;
    default:
        drop_tmp();
        fprintf(stderr, "não consegui gravar %s: %s\n", final_path, strerror(errno));
        return 1;
    }
}

int pack(int argc, char** argv) {
    if (argc < 5) return usage();
    bool use_fd = false;
    int pfd = -1, level = 9;
    for (int i = 5; i < argc; i += 2) {
        if (i + 1 >= argc) return usage();
        if (strcmp(argv[i], "--senha-fd") == 0 && !use_fd) {
            if (!parse_fd(argv[i + 1], &pfd)) return usage();
            use_fd = true;
        } else if (strcmp(argv[i], "--nivel") == 0) {
            if (!parse_level(argv[i + 1], &level)) return usage();
        } else {
            return usage();
        }
    }
    static ScanResult R;
    const int rc = pack_inner(argv[2], argv[3], argv[4], use_fd, pfd, level, R);
    scan_free(&R);
    return rc;
}

// ---- verify ----

bool parse_hex64(const char* s, uint8_t out[32]) {
    if (strlen(s) != 64) return false;
    for (int i = 0; i < 32; i++) {
        int v[2];
        for (int k = 0; k < 2; k++) {
            const char c = s[2 * i + k];
            if (c >= '0' && c <= '9') v[k] = c - '0';
            else if (c >= 'a' && c <= 'f') v[k] = c - 'a' + 10;
            else return false;
        }
        out[i] = uint8_t(v[0] * 16 + v[1]);
    }
    return true;
}

int verify_cmd(int argc, char** argv) {
    if (argc < 3) return usage();
    bool full = false, has_key = false;
    uint8_t want[32];
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--full") == 0 && !full) {
            full = true;
        } else if (strcmp(argv[i], "--chave-publica") == 0 && !has_key && i + 1 < argc) {
            if (!parse_hex64(argv[++i], want)) return usage();
            has_key = true;
        } else {
            return usage();
        }
    }

    const int fd = open(argv[2], O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "não consegui abrir %s: %s\n", argv[2], strerror(errno));
        return 1;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        fprintf(stderr, "%s não é um arquivo regular\n", argv[2]);
        return 1;
    }
    int fdv = fd;
    Source src{fd_pread, &fdv, uint64_t(st.st_size)};
    PackageError pe;
    memset(&pe, 0, sizeof pe);
    VerifiedPackage* vp = verify_package(src, &pe);
    if (!vp) {
        fputs("Pacote inválido\n", stderr);
        fprintf(stderr, "  %s #%u, código %d: %s\n", region_name(pe.region), pe.index,
                int(pe.code), pe.detail);
        if (pe.code == PkgError::BadManifest)
            fprintf(stderr, "  manifesto, linha %u, código %d: %s\n", pe.manifest.line,
                    int(pe.manifest.code), pe.manifest.detail);
        close(fd);
        return 1;
    }

    char hex[65];
    to_hex(vp->public_key(), 32, hex);
    if (has_key && crypto_verify32(vp->public_key(), want) != 0) {
        char wh[65];
        to_hex(want, 32, wh);
        fprintf(stderr, "Pacote válido, mas assinado por outra chave\n  esperada: %s\n"
                        "  do pacote: %s\n", wh, hex);
        free_verified(vp);
        close(fd);
        return 1;
    }
    if (full) {
        for (uint32_t i = 0; i < vp->index().file_count; i++) {
            if (!read_file(*vp, i, discard, nullptr, &pe)) {
                fputs("Pacote inválido\n", stderr);
                fprintf(stderr, "  %s #%u, código %d: %s\n", region_name(pe.region), pe.index,
                        int(pe.code), pe.detail);
                free_verified(vp);
                close(fd);
                return 1;
            }
        }
    }
    const Manifest& m = vp->manifest();
    fprintf(stderr, "Pacote válido\n  id: %s\n  nome: %s\n  versão: %u.%u.%u\n"
                    "  entradas: %u, chunks: %u\n  chave pública: %s\n%s\n",
            m.id, m.name, m.version[0], m.version[1], m.version[2],
            vp->index().file_count, vp->index().chunk_count, hex,
            full ? "  todos os chunks lidos e conferidos"
                 : "  assinatura conferida; chunks não lidos (use --full)");
    free_verified(vp);
    close(fd);
    return 0;
}

// ---- install, list, remove ----

int install_cmd(int argc, char** argv) {
    if (argc < 3) return usage();
    const char* root = "/";
    bool down = false, has_root = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--downgrade") == 0 && !down) down = true;
        else if (strcmp(argv[i], "--root") == 0 && !has_root && i + 1 < argc) {
            root = argv[++i];
            has_root = true;
        } else return usage();
    }
    if (root[0] == 0) return usage();
    InstallOptions o = {};
    o.downgrade = down;
    static InstallResult R;
    const bool ok = install_file(root, argv[2], o, &R);
    fprintf(stderr, "%s\n", R.msg);
    if (!ok && R.code == InstallError::BadPackage)
        fprintf(stderr, "  %s #%u, código %d: %s\n", region_name(R.pkg.region), R.pkg.index,
                int(R.pkg.code), R.pkg.detail);
    return ok ? 0 : 1;
}

int cmp_ids(const void* a, const void* b) { return strcmp((const char*)a, (const char*)b); }

int list_cmd(int argc, char** argv) {
    const char* root = "/";
    bool full = false, has_root = false;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--full") == 0 && !full) full = true;
        else if (strcmp(argv[i], "--root") == 0 && !has_root && i + 1 < argc) {
            root = argv[++i];
            has_root = true;
        } else return usage();
    }
    if (root[0] == 0) return usage();
    if (!install_cleanup(root)) {
        fputs("não consegui limpar sobras (trava ocupada ou erro)\n", stderr);
        return 1;
    }
    char dir[4096];
    if (snprintf(dir, sizeof dir, "%s/data/system/packages", root) >= int(sizeof dir)) return 1;
    static char ids[4096][65];
    unsigned n = 0;
    if (DIR* d = opendir(dir)) {
        while (struct dirent* de = readdir(d)) {
            if (de->d_name[0] == '.' || !reg_valid_id(de->d_name) || n >= 4096) continue;
            const size_t l = strlen(de->d_name);
            if (l > 64) continue;
            memcpy(ids[n], de->d_name, l + 1);
            n++;
        }
        closedir(d);
    }
    qsort(ids, n, sizeof ids[0], cmp_ids);
    for (unsigned i = 0; i < n; i++) {
        AppRecord rec;
        if (reg_read_app(root, ids[i], &rec) != RegError::Ok) {
            printf("%s corrompido\n", ids[i]);
            continue;
        }
        printf("%s %u.%u.%u uid=%u %s %.*s\n", ids[i], rec.version[0], rec.version[1],
               rec.version[2], rec.uid, rec.state == AppState::Installed ? "installed" : "removed",
               full ? 64 : 16, rec.key_hex);
    }
    return 0;
}

int remove_cmd(int argc, char** argv) {
    if (argc < 3) return usage();
    const char* root = "/";
    bool keep = false, yes = false, has_root = false;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--manter-dados") == 0 && !keep) keep = true;
        else if (strcmp(argv[i], "--sim") == 0 && !yes) yes = true;
        else if (strcmp(argv[i], "--root") == 0 && !has_root && i + 1 < argc) {
            root = argv[++i];
            has_root = true;
        } else return usage();
    }
    if (root[0] == 0) return usage();
    if (!keep && !yes) {
        char q[kBig];
        snprintf(q, sizeof q, "Apagar %s e todos os dados dele? [s/n] ", argv[2]);
        int a = isatty(STDIN_FILENO) ? ask_yes(q) : -1;
        if (a < 0) {
            fputs("sem terminal para confirmar; use --sim\n", stderr);
            return 1;
        }
        if (a == 0) {
            fputs("cancelado; nada foi apagado\n", stderr);
            return 1;
        }
    }
    RemoveResult R;
    const bool ok = remove_app(root, argv[2], keep, &R);
    fprintf(stderr, "%s\n", R.msg);
    return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && strcmp(argv[1], "keygen") == 0) return keygen(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "pack") == 0) return pack(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "verify") == 0) return verify_cmd(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "install") == 0) return install_cmd(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "list") == 0) return list_cmd(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "remove") == 0) return remove_cmd(argc, argv);
    return usage();
}
