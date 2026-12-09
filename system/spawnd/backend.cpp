// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "backend.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

bool read_mem_total(const char* path, uint64_t* bytes) {
    *bytes = 0;
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool ok = false;
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "MemTotal:", 9) != 0) continue;
        const char* p = line + 9;
        while (*p == ' ' || *p == '\t') p++;
        if (*p < '0' || *p > '9') break;
        errno = 0;
        char* end = nullptr;
        const unsigned long long kb = strtoull(p, &end, 10);
        if (errno != 0 || end == p) break;
        while (*end == ' ') end++;
        if (strncmp(end, "kB", 2) != 0) break;
        if (kb == 0 || kb > (~uint64_t(0) >> 10)) break;
        *bytes = uint64_t(kb) << 10;
        ok = true;
        break;
    }
    fclose(f);
    return ok;
}

AppBackend::AppBackend(const char* root, const char* cgroup_base, uint64_t mem_total, CgroupDriver* cg,
                       ChildOps* ops, int remove_timeout_ms)
    : mem_total_(mem_total), env_{cg, ops}, remove_timeout_ms_(remove_timeout_ms < 0 ? 0 : remove_timeout_ms), n_(0) {
    snprintf(root_, sizeof root_, "%s", root ? root : "");
    snprintf(cgroup_base_, sizeof cgroup_base_, "%s", cgroup_base ? cgroup_base : "");
    for (pid_t& p : pids_) p = -1;
}

bool AppBackend::plan_dir(uint32_t uid, char* out, size_t cap) const {
    const int w = snprintf(out, cap, "%s/app-%u", cgroup_base_, unsigned(uid));
    return w > 0 && size_t(w) < cap;
}

pid_t AppBackend::pid_of(uint32_t uid) const {
    if (uid < kSpAppUidFirst || uid > kSpAppUidLast) return -1;
    return pids_[uid - kSpAppUidFirst];
}

bool AppBackend::installed(uint32_t uid) {
    AppInfo info;
    return lookup_app(root_, uid, &info) == LookupError::Ok;
}

uint32_t AppBackend::spawn(uint32_t uid) {
    LaunchPlan plan;
    switch (launch_for_uid(root_, cgroup_base_, uid, mem_total_, &plan)) {
        case LaunchForUid::Ok: break;
        case LaunchForUid::BadUid: return kSpBadUid;
        case LaunchForUid::NotInstalled: return kSpNotInstalled;
        default: return kSpFailed;
    }
    if (pid_of(uid) != -1) return kSpRunning;  // o servidor ja barra isso; aqui nunca perde um pid
    const SpawnOutcome o = spawn_app(env_, plan);
    if (o.code != kSpOk) return kSpFailed;
    pids_[uid - kSpAppUidFirst] = o.pid;
    n_++;
    return kSpOk;
}

void AppBackend::kill_app(uint32_t uid) {
    char dir[kLaunchPathMax];
    if (pid_of(uid) == -1 || !plan_dir(uid, dir, sizeof dir)) return;
    (void)env_.cg->kill(dir);  // sem resposta; o fim chega por next_exit
}

void AppBackend::set_state(uint32_t uid, uint32_t state) {
    char dir[kLaunchPathMax];
    if (pid_of(uid) == -1 || !plan_dir(uid, dir, sizeof dir)) return;
    (void)env_.cg->set_state(dir, mem_total_, state);  // sem resposta
}

void AppBackend::kill_all() {
    for (uint32_t i = 0; i < kSpAppCount; i++)
        if (pids_[i] != -1) kill_app(kSpAppUidFirst + i);
}

bool sweep_stale_cgroups(const char* base, CgroupDriver& cg, int timeout_ms, SweepResult* out) {
    *out = SweepResult{0, 0, 0};
    if (!base || strcmp(base, "/") == 0 || !launch_valid_base(base) || strlen(base) > kLaunchRootMax) return false;
    DIR* d = opendir(base);
    if (!d) return false;
    static uint8_t seen[kSpAppCount];  // so o laco do spawnd, sem fio: um por uid
    memset(seen, 0, sizeof seen);
    while (const struct dirent* e = readdir(d)) {
        const char* n = e->d_name;
        if (strncmp(n, "app-", 4) != 0) continue;
        const char* p = n + 4;
        if (*p < '1' || *p > '9') continue;  // sem zero na frente e sem vazio
        uint32_t uid = 0;
        size_t digits = 0;
        for (; *p >= '0' && *p <= '9' && digits < 6; p++, digits++) uid = uid * 10 + uint32_t(*p - '0');
        if (*p != 0 || digits != 5 || uid < kSpAppUidFirst || uid > kSpAppUidLast) continue;
        seen[uid - kSpAppUidFirst] = 1;
    }
    closedir(d);
    char dir[kLaunchPathMax];
    for (uint32_t i = 0; i < kSpAppCount; i++) {  // primeiro mata todos, depois espera
        if (!seen[i]) continue;
        out->found++;
        if (snprintf(dir, sizeof dir, "%s/app-%u", base, unsigned(kSpAppUidFirst + i)) > 0) (void)cg.kill(dir);
    }
    for (uint32_t i = 0; i < kSpAppCount; i++) {
        if (!seen[i]) continue;
        snprintf(dir, sizeof dir, "%s/app-%u", base, unsigned(kSpAppUidFirst + i));
        if (cg_remove_when_empty(cg, dir, timeout_ms) == 0) out->removed++;
        else out->failed++;
    }
    return true;
}

bool AppBackend::next_exit(AppExit* out) {
    if (n_ == 0) return false;
    for (uint32_t i = 0; i < kSpAppCount; i++) {
        const pid_t pid = pids_[i];
        if (pid == -1) continue;
        int st = 0;
        const pid_t w = waitpid(pid, &st, WNOHANG);
        if (w == 0) continue;  // ainda roda
        if (w < 0 && errno == EINTR) continue;

        AppExit x;
        x.uid = kSpAppUidFirst + i;
        if (w == pid && WIFSIGNALED(st)) {
            x.how = kSpSignal;
            x.value = uint32_t(WTERMSIG(st));
        } else {
            x.how = kSpExit;  // w < 0 (alguem ja recolheu: nao deveria) conta como saida 0 [?]
            x.value = w == pid && WIFEXITED(st) ? uint32_t(WEXITSTATUS(st)) : 0;
        }

        char dir[kLaunchPathMax];
        if (plan_dir(x.uid, dir, sizeof dir)) {
            (void)env_.cg->kill(dir);  // neto que sobrou
            (void)cg_remove_when_empty(*env_.cg, dir, remove_timeout_ms_);
        }
        pids_[i] = -1;
        n_--;
        *out = x;
        return true;
    }
    return false;
}
