// dds.c
//
// Display Drawing System - compositor process. Receives frames from
// client apps over a Unix socket and composites them onto the real
// framebuffer.
//
// CHANGES FROM THE ORIGINAL VERSION:
//
//   Security fixes:
//     - data_size is now capped (MAX_FRAME_SIZE) before any malloc,
//       closing a trivial DoS where a client could claim an
//       arbitrarily large data_size and exhaust memory.
//     - width/height/data_size are cross-validated: data_size must
//       exactly equal width*height*4 (RGBA). A mismatched frame is
//       rejected and the client disconnected, closing a buffer
//       overread where fb_composite could read past the actual
//       allocated buffer if a client lied about dimensions.
//     - width/height are also capped to the framebuffer's own
//       dimensions - no client can claim a frame larger than the
//       physical screen.
//
//   Functional fixes:
//     - z_order is now actually used: frames are composited in
//       z_order, so windows/apps draw in the right stacking order
//       instead of whatever order their socket data happened to
//       arrive in.
//     - fb_clear() is called at the start of each composite pass,
//       so a smaller frame from one client doesn't leave leftover
//       pixels from a larger previous frame.
//
//   NOT YET DONE (documented honestly, not silently skipped):
//     - no per-client identity/capability check yet - any process
//       that can reach the socket can still send frames. Capability
//       enforcement needs the broader OS-level capability system
//       (declared in RootC, enforced by the kernel/launcher) to
//       exist first - this file alone can't decide who's "allowed"
//       to draw without that context.
//     - still single-buffered (writes directly to the mapped
//       framebuffer) - double buffering to eliminate tearing is a
//       separate, larger change deferred for now.
//     - socket permissions (/tmp/dds.sock world-writable by default)
//       not hardened in this pass - needs a decision on what user/
//       group the compositor and apps run as first.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <linux/fb.h>
#include <stdint.h>
#include <limits.h>

#define DDS_SOCKET "/tmp/dds.sock"
#define DDS_VERSION 1
#define MAX_CLIENTS 16

// Hard cap on a single frame's data size, checked BEFORE any malloc.
// 64MB is generous for any realistic phone screen resolution at RGBA
// (e.g. a 4K frame at RGBA is ~33MB) while still being far below
// "attacker claims 4GB and exhausts memory."
#define MAX_FRAME_SIZE (64u * 1024u * 1024u)

struct DDSFrame {
    uint32_t version;
    uint32_t width;
    uint32_t height;
    int32_t  x;
    int32_t  y;
    int32_t  z_order;
    uint32_t format;
    uint32_t data_size;
};

// Per-client pending frame, held until composite time so frames can
// be sorted by z_order before being drawn. Without this, z_order in
// the protocol was accepted but silently ignored - frames were drawn
// in whatever order they arrived on the socket, not in stacking order.
struct PendingFrame {
    int in_use;
    struct DDSFrame header;
    unsigned char *data;
};

struct {
    int fd;
    unsigned char *pixels;
    int width;
    int height;
    int bpp;
    long size;
    struct fb_fix_screeninfo finfo;
    struct fb_var_screeninfo vinfo;
} fb;

static struct PendingFrame pending[MAX_CLIENTS];

void fb_clear(void) {
    memset(fb.pixels, 0, fb.size);
}

int fb_init(void) {
    fb.fd = open("/dev/fb0", O_RDWR);
    if (fb.fd < 0) { perror("dds: erro abrindo /dev/fb0"); return -1; }
    ioctl(fb.fd, FBIOGET_VSCREENINFO, &fb.vinfo);
    ioctl(fb.fd, FBIOGET_FSCREENINFO, &fb.finfo);
    fb.width  = fb.vinfo.xres;
    fb.height = fb.vinfo.yres;
    fb.bpp    = fb.vinfo.bits_per_pixel / 8;
    fb.size   = fb.finfo.line_length * fb.height;
    fb.pixels = mmap(0, fb.size, PROT_READ | PROT_WRITE, MAP_SHARED, fb.fd, 0);
    if (fb.pixels == MAP_FAILED) { perror("dds: erro no mmap"); return -1; }
    printf("dds: framebuffer %dx%d %dbpp\n", fb.width, fb.height, fb.bpp * 8);
    return 0;
}

int socket_init(void) {
    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd < 0) { perror("dds: erro criando socket"); return -1; }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, DDS_SOCKET, sizeof(addr.sun_path) - 1);
    unlink(DDS_SOCKET);
    if (bind(sock_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { perror("dds: bind"); return -1; }
    if (listen(sock_fd, MAX_CLIENTS) < 0) { perror("dds: listen"); return -1; }
    printf("dds: socket em %s\n", DDS_SOCKET);
    return sock_fd;
}

// Validates a received frame header before any memory is allocated
// for its payload. Returns 1 if the header is acceptable, 0 if the
// client should be disconnected for sending a malformed/malicious
// header.
int validate_header(const struct DDSFrame *header) {
    if (header->version != DDS_VERSION) {
        return 0;
    }

    // Reject before allocating - this is the fix for the
    // unbounded-malloc DoS in the original version.
    if (header->data_size == 0 || header->data_size > MAX_FRAME_SIZE) {
        fprintf(stderr, "dds: rejecting frame with invalid data_size=%u\n",
                header->data_size);
        return 0;
    }

    // No client may claim a frame larger than the physical screen.
    if (header->width == 0 || header->height == 0 ||
        header->width > (uint32_t)fb.width ||
        header->height > (uint32_t)fb.height) {
        fprintf(stderr, "dds: rejecting frame with invalid dimensions %ux%u\n",
                header->width, header->height);
        return 0;
    }

    // Cross-check: data_size must exactly match width*height*4 (RGBA).
    // Use 64-bit arithmetic to avoid overflow when multiplying.
    uint64_t expected = (uint64_t)header->width * header->height * 4;
    if (expected != header->data_size) {
        fprintf(stderr, "dds: rejecting frame - data_size %u does not match "
                "width*height*4=%llu\n", header->data_size,
                (unsigned long long)expected);
        return 0;
    }

    return 1;
}

void fb_composite_one(struct DDSFrame *header, unsigned char *data) {
    int src_w = header->width, src_h = header->height;
    int dst_x = header->x,    dst_y = header->y;
    for (int y = 0; y < src_h; y++) {
        int fb_y = dst_y + y;
        if (fb_y < 0 || fb_y >= fb.height) continue;
        for (int x = 0; x < src_w; x++) {
            int fb_x = dst_x + x;
            if (fb_x < 0 || fb_x >= fb.width) continue;
            int src_off = (y * src_w + x) * 4;
            int dst_off = fb_y * fb.finfo.line_length + fb_x * fb.bpp;
            unsigned char r = data[src_off+0], g = data[src_off+1];
            unsigned char b = data[src_off+2], a = data[src_off+3];
            if (a == 255) {
                fb.pixels[dst_off+0] = b;
                fb.pixels[dst_off+1] = g;
                fb.pixels[dst_off+2] = r;
            } else if (a > 0) {
                fb.pixels[dst_off+0] = (b*a + fb.pixels[dst_off+0]*(255-a))/255;
                fb.pixels[dst_off+1] = (g*a + fb.pixels[dst_off+1]*(255-a))/255;
                fb.pixels[dst_off+2] = (r*a + fb.pixels[dst_off+2]*(255-a))/255;
            }
        }
    }
}

// Composites all currently-pending frames in z_order (lowest first,
// so higher z_order draws on top), then clears the pending list.
// Called once per main loop iteration after reading whatever data
// was available from clients.
void composite_frame(void) {
    fb_clear();

    // Simple insertion-order selection sort by z_order - MAX_CLIENTS
    // is small (16) so this is fine without needing a real sort.
    int order[MAX_CLIENTS];
    int count = 0;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (pending[i].in_use) {
            order[count++] = i;
        }
    }

    for (int a = 0; a < count; a++) {
        for (int b = a + 1; b < count; b++) {
            if (pending[order[b]].header.z_order < pending[order[a]].header.z_order) {
                int tmp = order[a];
                order[a] = order[b];
                order[b] = tmp;
            }
        }
    }

    for (int i = 0; i < count; i++) {
        struct PendingFrame *pf = &pending[order[i]];
        fb_composite_one(&pf->header, pf->data);
    }
}

void clear_pending(int slot) {
    if (pending[slot].data != NULL) {
        free(pending[slot].data);
        pending[slot].data = NULL;
    }
    pending[slot].in_use = 0;
}

void main_loop(int sock_fd) {
    int clients[MAX_CLIENTS];
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i] = -1;
        pending[i].in_use = 0;
        pending[i].data = NULL;
    }

    int max_fd = sock_fd;
    printf("dds: aguardando clientes...\n");

    while (1) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(sock_fd, &fds);
        max_fd = sock_fd;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i] != -1) {
                FD_SET(clients[i], &fds);
                if (clients[i] > max_fd) max_fd = clients[i];
            }
        }

        if (select(max_fd + 1, &fds, NULL, NULL, NULL) < 0) continue;

        if (FD_ISSET(sock_fd, &fds)) {
            int new_fd = accept(sock_fd, NULL, NULL);
            if (new_fd >= 0) {
                int slot = -1;
                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (clients[i] == -1) { slot = i; break; }
                }
                if (slot == -1) {
                    // No room for more clients - reject politely
                    // instead of silently dropping the connection,
                    // so a client doesn't wait forever on a socket
                    // we have no intention of servicing.
                    fprintf(stderr, "dds: max clients reached, rejecting connection\n");
                    close(new_fd);
                } else {
                    clients[slot] = new_fd;
                }
            }
        }

        int any_new_frame = 0;

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i] == -1 || !FD_ISSET(clients[i], &fds)) continue;

            struct DDSFrame header;
            int n = read(clients[i], &header, sizeof(header));
            if (n != sizeof(header)) {
                close(clients[i]);
                clients[i] = -1;
                clear_pending(i);
                continue;
            }

            if (!validate_header(&header)) {
                // Disconnect clients sending malformed/oversized
                // headers rather than trying to recover - this is
                // the enforcement point for the security fixes
                // above.
                close(clients[i]);
                clients[i] = -1;
                clear_pending(i);
                continue;
            }

            unsigned char *data = malloc(header.data_size);
            if (!data) {
                // Allocation failure (system genuinely out of
                // memory) - drop this client rather than crash the
                // whole compositor.
                close(clients[i]);
                clients[i] = -1;
                clear_pending(i);
                continue;
            }

            uint32_t received = 0;
            while (received < header.data_size) {
                int r = read(clients[i], data + received, header.data_size - received);
                if (r <= 0) break;
                received += r;
            }

            if (received != header.data_size) {
                free(data);
                close(clients[i]);
                clients[i] = -1;
                clear_pending(i);
                continue;
            }

            // Replace this client's previous pending frame (if any)
            // with the new one.
            clear_pending(i);
            pending[i].in_use = 1;
            pending[i].header = header;
            pending[i].data = data;
            any_new_frame = 1;
        }

        if (any_new_frame) {
            composite_frame();
        }
    }
}

int main(void) {
    printf("DDS - Display Drawing System\n");
    if (fb_init() < 0) return 1;
    int sock_fd = socket_init();
    if (sock_fd < 0) return 1;
    main_loop(sock_fd);
    return 0;
}
