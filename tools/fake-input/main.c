// Sends real compositor-level input inside scripts/headless.sh. Commands on stdin, positions in logical desktop units:
//   move X Y | rel DX DY | down|up left|right | wheel V | key EVDEV_CODE 0|1 | sleep MS
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wayland-client.h>
#include "fake-input-client.h"

static struct org_kde_kwin_fake_input* input;
static void global(void* d, struct wl_registry* r, uint32_t name, const char* interface, uint32_t version) {
    (void)d; (void)version;
    if (!strcmp(interface, "org_kde_kwin_fake_input")) input = wl_registry_bind(r, name, &org_kde_kwin_fake_input_interface, 4);
}
static void gone(void* d, struct wl_registry* r, uint32_t n) { (void)d; (void)r; (void)n; }

int main(void) {
    struct wl_display* display = wl_display_connect(NULL);
    if (!display) { fprintf(stderr, "no Wayland display\n"); return 1; }
    static const struct wl_registry_listener listener = {global, gone};
    wl_registry_add_listener(wl_display_get_registry(display), &listener, NULL);
    wl_display_roundtrip(display);
    if (!input) { fprintf(stderr, "the compositor offers no fake input\n"); return 1; }
    org_kde_kwin_fake_input_authenticate(input, "pizza2-native tests", "automated tests");
    char line[256], op[16], word[16];
    while (fgets(line, sizeof line, stdin)) {
        double a = 0, b = 0;
        if (sscanf(line, "%15s", op) != 1) continue;
        if (sscanf(line, "%*s %lf %lf", &a, &b) < 1) sscanf(line, "%*s %15s", word);
        if (!strcmp(op, "move")) org_kde_kwin_fake_input_pointer_motion_absolute(input, wl_fixed_from_double(a), wl_fixed_from_double(b));
        else if (!strcmp(op, "rel")) org_kde_kwin_fake_input_pointer_motion(input, wl_fixed_from_double(a), wl_fixed_from_double(b));
        else if (!strcmp(op, "down") || !strcmp(op, "up")) org_kde_kwin_fake_input_button(input, strcmp(word, "right") ? 0x110 : 0x111, op[0] == 'd');
        else if (!strcmp(op, "wheel")) org_kde_kwin_fake_input_axis(input, 0, wl_fixed_from_double(a));
        else if (!strcmp(op, "key")) org_kde_kwin_fake_input_keyboard_key(input, (uint32_t)a, (uint32_t)b);
        else if (!strcmp(op, "sleep")) { wl_display_roundtrip(display); usleep((useconds_t)(a * 1000)); }
        wl_display_flush(display);
    }
    wl_display_roundtrip(display);
    return 0;
}
