#include <assert.h>
#include <string.h>
#include "../src/cic_capabilities.h"

static void check(const struct cic_capabilities *profile, const char *expected)
{
    char out[256];
    size_t len = strlen(expected);
    assert(len < sizeof out);
    assert(cic_capabilities_summary(out, len + 1, profile) == 0);
    assert(strcmp(out, expected) == 0);
    assert(cic_capabilities_summary(out, len, profile) == -1);
    assert(out[0] == '\0');
}

int main(void)
{
    /* Synthetic combinations, not evidence of firmware compatibility. */
    const struct cic_capabilities wide = {
        "B1107-501-1123S", 1280, 480, "fixture-A",
        CIC_AVAILABLE, CIC_AVAILABLE, CIC_UNAVAILABLE, CIC_UNKNOWN, CIC_AVAILABLE
    };
    const struct cic_capabilities compact = {
        "fixture-B", 800, 480, NULL,
        CIC_UNAVAILABLE, CIC_UNKNOWN, CIC_AVAILABLE, CIC_AVAILABLE, CIC_UNAVAILABLE
    };
    struct cic_capabilities partial = {0};
    const char *unknown = "build=unknown resolution=unknown dsp=unknown "
        "display=unknown knob=unknown coding_read=unknown audio=unknown usb=unknown";
    char byte = 'x';

    check(&wide, "build=B1107-501-1123S resolution=1280x480 dsp=fixture-A "
          "display=available knob=available coding_read=unavailable audio=unknown usb=available");
    check(&compact, "build=fixture-B resolution=800x480 dsp=unknown "
          "display=unavailable knob=unknown coding_read=available audio=available usb=unavailable");
    check(NULL, unknown);
    check(&partial, unknown);
    partial.build = "";
    partial.dsp = "";
    partial.width = 800;
    partial.display = (enum cic_availability)99;
    check(&partial, unknown);
    partial.width = -1;
    partial.height = 480;
    partial.knob = CIC_AVAILABLE;
    partial.dsp = "fixture-C";
    check(&partial, "build=unknown resolution=unknown dsp=fixture-C "
          "display=unknown knob=available coding_read=unknown audio=unknown usb=unknown");
    assert(cic_capabilities_summary(NULL, 1, &wide) == -1);
    assert(cic_capabilities_summary(&byte, 0, &wide) == -1 && byte == 'x');
    assert(cic_capabilities_summary(&byte, 1, &wide) == -1 && byte == '\0');
    puts("cic_capabilities: OK");
    return 0;
}
