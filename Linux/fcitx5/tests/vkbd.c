// vkbd: a Wayland virtual keyboard (US layout) for the typing tests. Reads lines from stdin, types each one, then
// prints "ok" so the runner can check the focus before the next line. No Enter and no Ctrl: a stray line in the
// wrong window stays a draft. Escapes: \b BackSpace, \e Escape (the test windows clear on it).
#define _GNU_SOURCE
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <time.h>
#include "vk.h"
static struct wl_seat* seat; static struct zwp_virtual_keyboard_manager_v1* mgr;
static void reg(void* d, struct wl_registry* r, uint32_t n, const char* i, uint32_t v) {
    if (!strcmp(i, wl_seat_interface.name) && !seat) seat = wl_registry_bind(r, n, &wl_seat_interface, 1);
    if (!strcmp(i, zwp_virtual_keyboard_manager_v1_interface.name)) mgr = wl_registry_bind(r, n, &zwp_virtual_keyboard_manager_v1_interface, 1);
}
static void regrm(void* d, struct wl_registry* r, uint32_t n) {}
static const struct wl_registry_listener rl = { reg, regrm };
static struct zwp_virtual_keyboard_v1* kb; static struct wl_display* dpy; static int delay_ms = 25;
static uint32_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void sleepms(int m) { wl_display_flush(dpy); usleep(m * 1000); }
static void key(int code, int shift) {
    if (shift) zwp_virtual_keyboard_v1_modifiers(kb, 1, 0, 0, 0);
    zwp_virtual_keyboard_v1_key(kb, ms(), code, 1); sleepms(delay_ms / 2);
    zwp_virtual_keyboard_v1_key(kb, ms(), code, 0);
    if (shift) zwp_virtual_keyboard_v1_modifiers(kb, 0, 0, 0, 0);
    sleepms(delay_ms - delay_ms / 2);
}
static int codeOf(char c, int* shift) {
    static const char* lo = "1234567890-=qwertyuiop[]asdfghjkl;'`\\zxcvbnm,./";
    static const char* hi = "!@#$%^&*()_+QWERTYUIOP{}ASDFGHJKL:\"~|ZXCVBNM<>?";
    static const int codes[] = {2,3,4,5,6,7,8,9,10,11,12,13, 16,17,18,19,20,21,22,23,24,25,26,27, 30,31,32,33,34,35,36,37,38,39,40,41, 43, 44,45,46,47,48,49,50,51,52,53};
    if (c == ' ') { *shift = 0; return 57; }
    const char* p = strchr(lo, c); if (p) { *shift = 0; return codes[p - lo]; }
    p = strchr(hi, c); if (p) { *shift = 1; return codes[p - hi]; }
    return -1;
}
int main(int argc, char** argv) {
    if (argc > 2 && !strcmp(argv[1], "-d")) delay_ms = atoi(argv[2]);
    dpy = wl_display_connect(NULL); if (!dpy) { fprintf(stderr, "no display\n"); return 1; }
    struct wl_registry* r = wl_display_get_registry(dpy); wl_registry_add_listener(r, &rl, NULL); wl_display_roundtrip(dpy);
    if (!seat || !mgr) { fprintf(stderr, "no virtual keyboard manager\n"); return 1; }
    kb = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(mgr, seat);
    struct xkb_context* ctx = xkb_context_new(0);
    struct xkb_rule_names names = { .layout = "us" };
    struct xkb_keymap* km = xkb_keymap_new_from_names(ctx, &names, 0);
    char* s = xkb_keymap_get_as_string(km, XKB_KEYMAP_FORMAT_TEXT_V1); size_t n = strlen(s) + 1;
    int fd = memfd_create("vkbd", 0); if (ftruncate(fd, n)) return 1; void* m = mmap(0, n, PROT_WRITE, MAP_SHARED, fd, 0); memcpy(m, s, n); munmap(m, n);
    zwp_virtual_keyboard_v1_keymap(kb, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, n); wl_display_roundtrip(dpy); usleep(100000);
    printf("ready\n"); fflush(stdout);
    char line[4096];
    while (fgets(line, sizeof line, stdin)) {
        for (const char* p = line; *p && *p != '\n'; p++) {
            if (*p == '\\' && p[1] == 'b') { key(14, 0); p++; continue; }
            if (*p == '\\' && p[1] == 'e') { key(1, 0); p++; continue; }
            int sh; int c = codeOf(*p, &sh); if (c < 0) continue;
            key(c, sh);
        }
        wl_display_roundtrip(dpy); printf("ok\n"); fflush(stdout);
    }
    zwp_virtual_keyboard_v1_destroy(kb); wl_display_roundtrip(dpy); wl_display_disconnect(dpy);
    return 0;
}
