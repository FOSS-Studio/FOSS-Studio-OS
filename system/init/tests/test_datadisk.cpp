// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "datadisk.h"

#include "registry.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
struct Log : SvLog {
    std::vector<std::string> lines;
    void line(const char* m) override { lines.push_back(m); }
};

struct FakeOps : DataOps {
    bool readable = true, is_blank = false, format_ok = true;
    int mount_err = 0;
    std::string calls;
    bool blank(const char*, bool* out) override { calls += "b"; *out = is_blank; return readable; }
    bool format(const char*) override { calls += "f"; return format_ok; }
    int mount_disk(const char*) override { calls += "m"; return mount_err; }
    bool mount_broken() override { calls += "t"; return true; }
};

static std::string base;
static void disk(const char* name, const char* serial) {
    const std::string d = base + "/block/" + name;
    mkdir(d.c_str(), 0755);
    if (!serial) return;
    FILE* f = fopen((d + "/serial").c_str(), "w");
    fputs(serial, f);
    fclose(f);
}

// Um "disco" de 2 GB esparso, com os bytes dados em off.
static bool blank_with(off_t off, const void* bytes, size_t n, off_t size, bool* blank) {
    const std::string p = base + "/disk.img";
    const int fd = open(p.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || ftruncate(fd, size) != 0 || (n && pwrite(fd, bytes, n, off) != ssize_t(n))) return false;
    const bool ok = disk_blank(fd, blank);
    close(fd);
    return ok;
}

int main() {
    char tmpl[] = "/tmp/fso-datadisk-XXXXXX";
    if (!mkdtemp(tmpl)) return 1;
    base = tmpl;
    mkdir((base + "/block").c_str(), 0755);

    Disks d;
    disks_find((base + "/block").c_str(), &d);
    check("sem-disco", !d.system[0] && !d.data[0]);
    disk("loop0", nullptr);
    disk("vda", "");
    disks_find((base + "/block").c_str(), &d);
    check("so-o-sistema", strcmp(d.system, "/dev/vda") == 0 && !d.data[0]);
    disk("vdb", "fsdata\n");
    disks_find((base + "/block").c_str(), &d);
    check("sistema-e-dados", strcmp(d.system, "/dev/vda") == 0 && strcmp(d.data, "/dev/vdb") == 0);
    // ordem invertida (virtio-mmio): vale o serial, nao o nome
    disk("vda", "fsdata");
    disk("vdb", "");
    disks_find((base + "/block").c_str(), &d);
    check("ordem-invertida", strcmp(d.system, "/dev/vdb") == 0 && strcmp(d.data, "/dev/vda") == 0);

    const off_t big = off_t(2) << 30;
    const unsigned char one = 1, magic[2] = {0x53, 0xEF};
    bool b = false;
    check("zerado-e-branco", blank_with(0, nullptr, 0, big, &b) && b);
    check("superbloco-nao-e-branco", blank_with(1024 + 56, magic, 2, big, &b) && !b);
    check("fim-do-primeiro-mib-nao-e-branco", blank_with(1024 * 1024 - 1, &one, 1, big, &b) && !b);
    check("reserva-32768-nao-e-branco", blank_with(off_t(32768) * 4096 + 56, magic, 2, big, &b) && !b);
    check("reserva-294912-nao-e-branco", blank_with(off_t(294912) * 4096 + 56, magic, 2, big, &b) && !b);
    check("disco-pequeno-zerado", blank_with(0, nullptr, 0, 8 << 20, &b) && b);
    check("menor-que-1-mib-nao-se-sabe", !blank_with(0, nullptr, 0, 4096, &b) && !b);

    const Disks none = {"/dev/vda", ""}, two = {"/dev/vda", "/dev/vdb"};
    Log l;
    {
        FakeOps o;
        check("sem-disco-de-dados-nada-faz", data_setup(o, none, l) == DataState::None && o.calls.empty());
    }
    {
        FakeOps o;
        o.is_blank = true;
        check("branco-formata-e-monta", data_setup(o, two, l) == DataState::Mounted && o.calls == "bfm");
    }
    {
        FakeOps o;
        check("usado-so-monta", data_setup(o, two, l) == DataState::Mounted && o.calls == "bm");
    }
    {
        FakeOps o;
        o.mount_err = EUCLEAN;
        check("com-erro-nunca-formata", data_setup(o, two, l) == DataState::Broken && o.calls == "bmt");
    }
    {
        FakeOps o;
        o.readable = false;
        o.is_blank = true;
        check("ilegivel-nunca-formata", data_setup(o, two, l) == DataState::Broken && o.calls == "bt");
    }
    {
        FakeOps o;
        o.is_blank = true;
        o.format_ok = false;
        check("formatacao-falha", data_setup(o, two, l) == DataState::Broken && o.calls == "bft");
    }

    // pastas de dados dos apps do sistema
    {
        const std::string root = base + "/root", sys = root + "/system";
        mkdir(root.c_str(), 0755);
        mkdir(sys.c_str(), 0755);
        AppRecord rec;
        memset(&rec, 0, sizeof rec);
        rec.uid = 10001;
        rec.version[0] = 1;
        memset(rec.key_hex, 'a', sizeof rec.key_hex - 1);
        rec.state = AppState::Installed;
        check("monta-registro", reg_init(sys.c_str()) == RegError::Ok && reg_write_app(sys.c_str(), "br.foss.launcher", rec) == RegError::Ok);
        rec.state = AppState::Removed;
        rec.uid = 10002;
        check("monta-removido", reg_write_app(sys.c_str(), "br.foss.velho", rec) == RegError::Ok);
        Log sl;
        const bool isroot = getuid() == 0;
        check("cria", data_seed_system_apps(root.c_str(), isroot, sl) == 0);
        struct stat st;
        const std::string p = root + "/data/br.foss.launcher";
        check("0700", stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 07777) == 0700 && (!isroot || st.st_uid == 10001));
        check("removido-sem-pasta", stat((root + "/data/br.foss.velho").c_str(), &st) != 0);
        chmod(p.c_str(), 0777);
        check("existente-e-ajustada", data_seed_system_apps(root.c_str(), isroot, sl) == 0 && stat(p.c_str(), &st) == 0 && (st.st_mode & 07777) == 0700);
        rmdir(p.c_str());
        check("link-recusado", symlink("/etc", p.c_str()) == 0 && data_seed_system_apps(root.c_str(), false, sl) == 1 && sl.lines.size() == 1);
        check("sem-registro", data_seed_system_apps((base + "/block").c_str(), false, sl) == 0);
    }

    const std::string rm = "rm -rf " + base;
    if (system(rm.c_str()) != 0) printf("# nao limpei %s\n", base.c_str());
    printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
