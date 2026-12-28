/* Self-contained host simulator. Read a CIC image as data, never run it.
 * Replay the menu resolver over the file-backed portions of PT_LOAD. */
#include <stdio.h>
#include <stdint.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "hmi_dynamic.h"

static unsigned char image[64u * 1024 * 1024];
static struct segment { unsigned addr, offset, size; } segments[64];
static unsigned count;

static int image_read(unsigned addr, void *out, unsigned size) {
    const unsigned char *source = NULL;
    for (unsigned i = 0; i < count; ++i) {
        const struct segment *s = &segments[i];
        if (addr < s->addr || size > s->size || addr - s->addr > s->size - size)
            continue;
        if (source) return -1;
        source = image + s->offset + (addr - s->addr);
    }
    if (!source) return -1;
    memcpy(out, source, size);
    return 0;
}

int main(void) {
    unsigned hdr[13], base = 0, headers = 0;
    struct hmi_profile profile;
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0) return 2;
#endif
    size_t n = fread(image, 1, sizeof image, stdin);
    if (getchar() != EOF || ferror(stdin) || n < sizeof hdr || sizeof(unsigned) != 4)
        return 2;
    memcpy(hdr, image, sizeof hdr);
    unsigned entries = hdr[11] & 65535;
    if (hdr[0] != 0x464c457f || hdr[10] != 0x00200034 || entries > 64 ||
        hdr[7] > n || entries > (n - hdr[7]) / 32) return 2;
    for (unsigned i = 0; i < entries; ++i) {
        unsigned ph[8];
        memcpy(ph, image + hdr[7] + 32*i, sizeof ph);
        if (ph[0] != 1 || !(ph[6] & 4)) continue;
        if (ph[1] > n || ph[4] > n - ph[1] || ph[4] > ph[5] ||
            ph[5] > UINT32_MAX - ph[2]) return 2;
        if (ph[1] == 0) { base = ph[2]; ++headers; }
        segments[count++] = (struct segment){ph[2], ph[1], ph[4]};
    }
    if (headers != 1) return 2;
    if (!hmi_resolve(image_read, base, &profile)) return 1;
    puts("resolved");
    return 0;
}
