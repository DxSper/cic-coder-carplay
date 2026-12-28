#ifndef CIC_CAPABILITIES_H
#define CIC_CAPABILITIES_H

#include <stddef.h>
#include <stdio.h>

/* Observations supplied by the caller, never inferred from a build or
 * another feature. A zero-initialized profile has no known observations.
 * Availability describes observations only and grants no coding permission. */
enum cic_availability {
    CIC_UNKNOWN = 0,
    CIC_UNAVAILABLE,
    CIC_AVAILABLE
};

struct cic_capabilities {
    const char *build;          /* borrowed, single-line identifier or NULL */
    int width, height;          /* pixels, both required */
    const char *dsp;            /* borrowed, single-line identifier or NULL */
    enum cic_availability display, knob, coding_read, audio, usb;
};

static inline const char *cic_availability_name(enum cic_availability state)
{
    switch (state) {
    case CIC_AVAILABLE: return "available";
    case CIC_UNAVAILABLE: return "unavailable";
    default: return "unknown";
    }
}

/* Return 0 on success. On failure return -1 and leave no partial summary. */
static inline int cic_capabilities_summary(char *out, size_t size,
                                           const struct cic_capabilities *profile)
{
    const struct cic_capabilities empty = {0};
    const struct cic_capabilities *p = profile ? profile : &empty;
    char resolution[32] = "unknown";
    int n;

    if (!out || !size) return -1;
    out[0] = '\0';
    if (p->width > 0 && p->height > 0) {
        n = snprintf(resolution, sizeof resolution, "%dx%d", p->width, p->height);
        if (n < 0 || (size_t)n >= sizeof resolution) return -1;
    }
    n = snprintf(out, size,
                 "build=%s resolution=%s dsp=%s display=%s knob=%s "
                 "coding_read=%s audio=%s usb=%s",
                 p->build && *p->build ? p->build : "unknown", resolution,
                 p->dsp && *p->dsp ? p->dsp : "unknown",
                 cic_availability_name(p->display), cic_availability_name(p->knob),
                 cic_availability_name(p->coding_read), cic_availability_name(p->audio),
                 cic_availability_name(p->usb));
    if (n < 0 || (size_t)n >= size) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

#endif
