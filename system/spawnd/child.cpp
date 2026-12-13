// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "child.h"

#include <errno.h>
#include <string.h>
#include <unistd.h>

namespace {

void put_u32(uint8_t* p, uint32_t v) {
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
    p[2] = uint8_t(v >> 16);
    p[3] = uint8_t(v >> 24);
}
uint32_t get_u32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

void send_report(int fd, ChildStep step, int err) {
    uint8_t b[kChildReportSize];
    child_report_encode(step, err, b);
    size_t off = 0;
    while (off < sizeof b) {
        const ssize_t w = write(fd, b + off, sizeof b - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return;
        }
        off += size_t(w);
    }
}

ChildResult fail(int fd, ChildStep s, int err) {
    send_report(fd, s, err);
    return ChildResult{false, s, err};
}

}  // namespace

ChildResult child_run(ChildOps& ops, const LaunchPlan& plan, int report_fd) {
    if (report_fd < 3) return ChildResult{false, ChildStep::Args, EINVAL};  // sem como avisar

    int e;
    if ((e = ops.join_cgroup(plan.cgroup)) != 0) return fail(report_fd, ChildStep::JoinCgroup, e);
    if ((e = ops.drop_groups()) != 0) return fail(report_fd, ChildStep::DropGroups, e);
    if ((e = ops.set_gid(plan.gid)) != 0) return fail(report_fd, ChildStep::SetGid, e);
    if ((e = ops.set_uid(plan.uid)) != 0) return fail(report_fd, ChildStep::SetUid, e);
    if ((e = ops.drop_caps()) != 0) return fail(report_fd, ChildStep::DropCaps, e);
    if ((e = ops.no_new_privs()) != 0) return fail(report_fd, ChildStep::NoNewPrivs, e);
    if ((e = ops.close_fds(report_fd)) != 0) return fail(report_fd, ChildStep::CloseFds, e);
    if ((e = ops.stdio_null()) != 0) return fail(report_fd, ChildStep::StdioNull, e);
    if ((e = ops.change_dir(plan.home)) != 0) return fail(report_fd, ChildStep::ChangeDir, e);

    if ((e = ops.landlock(plan)) != 0) return fail(report_fd, ChildStep::Landlock, e);

    if ((e = ops.seccomp()) != 0) return fail(report_fd, ChildStep::Seccomp, e);

    char* const argv[] = {const_cast<char*>(plan.exec_path), nullptr};
    char* const envp[] = {const_cast<char*>(plan.env_home), nullptr};
    e = ops.exec(plan.exec_path, argv, envp);
    if (e != 0) return fail(report_fd, ChildStep::Exec, e);
    return ChildResult{true, ChildStep::Exec, 0};
}

void child_report_encode(ChildStep step, int err, uint8_t out[kChildReportSize]) {
    put_u32(out, uint32_t(step));
    put_u32(out + 4, err > 0 ? uint32_t(err) : 0);
}

ReportKind child_report_decode(const uint8_t* buf, size_t n, ChildStep* step, int* err) {
    if (n == 0) return ReportKind::ExecOk;
    if (n != kChildReportSize) return ReportKind::Garbled;
    const uint32_t s = get_u32(buf), e = get_u32(buf + 4);
    if (s < kChildStepFirst || s > kChildStepLast) return ReportKind::Garbled;
    if (e < 1 || e > 4095) return ReportKind::Garbled;
    *step = ChildStep(s);
    *err = int(e);
    return ReportKind::Failed;
}

ReportKind child_read_report(int fd, ChildStep* step, int* err) {
    uint8_t b[kChildReportSize];
    size_t n = 0;
    while (n < sizeof b) {
        const ssize_t r = read(fd, b + n, sizeof b - n);
        if (r < 0) {
            if (errno == EINTR) continue;
            return ReportKind::IoError;
        }
        if (r == 0) break;
        n += size_t(r);
    }
    return child_report_decode(b, n, step, err);
}
