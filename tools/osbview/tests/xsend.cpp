// Manda eventos de X para a janela do osbview (teste): xsend DISPLAY_TITLE_PREFIX COMANDO...
//   xsend click X Y | motion X Y | key SIMBOLO down|up | size W H
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Window find(Display* d, Window w, const char* prefix) {
    char* name = nullptr;
    if (XFetchName(d, w, &name) && name) {
        const bool ok = !strncmp(name, prefix, strlen(prefix));
        XFree(name);
        if (ok) return w;
    }
    Window root, parent, *kids = nullptr;
    unsigned n = 0;
    if (!XQueryTree(d, w, &root, &parent, &kids, &n)) return 0;
    Window r = 0;
    for (unsigned i = 0; i < n && !r; i++) r = find(d, kids[i], prefix);
    if (kids) XFree(kids);
    return r;
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    Display* d = XOpenDisplay(nullptr);
    if (!d) return 3;
    const Window w = find(d, DefaultRootWindow(d), "FOSS Studio OS");
    if (!w) return 4;
    XEvent e;
    memset(&e, 0, sizeof e);
    const char* cmd = argv[2];
    if (!strcmp(cmd, "click") || !strcmp(cmd, "motion")) {
        const int x = atoi(argv[3]), y = atoi(argv[4]);
        if (!strcmp(cmd, "motion")) {
            e.type = MotionNotify;
            e.xmotion.window = w;
            e.xmotion.x = x;
            e.xmotion.y = y;
            XSendEvent(d, w, False, PointerMotionMask, &e);
        } else {
            for (int up = 0; up < 2; up++) {
                memset(&e, 0, sizeof e);
                e.type = up ? ButtonRelease : ButtonPress;
                e.xbutton.window = w;
                e.xbutton.x = x;
                e.xbutton.y = y;
                e.xbutton.button = Button1;
                XSendEvent(d, w, False, up ? ButtonReleaseMask : ButtonPressMask, &e);
            }
        }
    } else if (!strcmp(cmd, "key")) {
        const KeySym ks = XStringToKeysym(argv[3]);
        e.type = !strcmp(argv[4], "down") ? KeyPress : KeyRelease;
        e.xkey.window = w;
        e.xkey.keycode = XKeysymToKeycode(d, ks);
        XSendEvent(d, w, False, e.type == KeyPress ? KeyPressMask : KeyReleaseMask, &e);
    } else if (!strcmp(cmd, "size")) {
        XResizeWindow(d, w, unsigned(atoi(argv[3])), unsigned(atoi(argv[4])));
    }
    XSync(d, False);
    return 0;
}
