/* libc_min — the three string primitives the freestanding device build needs.
 * Volatile byte loops so the compiler cannot turn them back into a call to memset/memcpy. */
#include <stddef.h>
#include <stdint.h>

void *memset(void *d, int c, size_t n) {
    volatile uint8_t *p = d;
    while (n--) *p++ = (uint8_t)c;
    return d;
}

void *memcpy(void *d, const void *s, size_t n) {
    volatile uint8_t *p = d;
    const volatile uint8_t *q = s;
    while (n--) *p++ = *q++;
    return d;
}

void *memmove(void *d, const void *s, size_t n) {
    volatile uint8_t *p = d;
    const volatile uint8_t *q = s;
    if (p < q) { while (n--) *p++ = *q++; }
    else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
