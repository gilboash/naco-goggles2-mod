/* core_dev_main — device entry for the analog core on the Sparrow2 backend.
 * Opens the radio, decodes one capture through the vtable, closes. Build-checked
 * only: it is not run from this tree, because that needs a Sparrow2 on the bus. */
#include <stdint.h>
#include "analog_core.h"
#include "radio_backend.h"

static void sys_exit(int code) {
    register long x8 __asm__("x8") = 94;   /* exit */
    register long x0 __asm__("x0") = code;
    __asm__ volatile("svc #0" :: "r"(x8), "r"(x0));
    for (;;) {}
}

static void on_frame(void *c, int frame, int ok, const g3_stat_t *st, const uint32_t *px) {
    (void)c; (void)frame; (void)ok; (void)st; (void)px;
}

void _start(void) {
    int h = backend_sparrow2.open();
    if (h < 0) sys_exit(2);
    analog_run(&backend_sparrow2, h, 2u, 1, on_frame, 0);
    backend_sparrow2.close(h);
    sys_exit(0);
}
