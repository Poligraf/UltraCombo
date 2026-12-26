/* The display's refresh. SDL on the device puts a picture up without waiting for it, so a game paced by a timer drifts
   through it. The kernel can be asked directly (DRM_IOCTL_WAIT_VBLANK) without owning the display. Times are
   CLOCK_MONOTONIC in ms. ULTRACOMBO_VBLANK=0 leaves the pace to the timer. */
#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
typedef union {                                  /* union drm_wait_vblank */
    struct { unsigned type, sequence; unsigned long signal; } request;
    struct { unsigned type, sequence; long sec, usec; } reply;
} vbl_t;
static int vbl_fd = -1;                          /* set before the threads start; -1: the timer paces */

static int vblank(unsigned ahead, double *at, unsigned *seq) { /* 0: the last one; 1: wait for the next; ... */
    vbl_t v;
    int r;
    if (vbl_fd < 0) return 0;
    do {
        memset(&v, 0, sizeof v);
        v.request.type = 1;                      /* relative */
        v.request.sequence = ahead;
        r = ioctl(vbl_fd, _IOWR('d', 0x3a, vbl_t), &v);
    } while (r < 0 && (errno == EINTR || errno == EAGAIN));
    if (r < 0) return 0;
    *at = v.reply.sec * 1000.0 + v.reply.usec / 1000.0;
    *seq = v.reply.sequence;
    return 1;
}

static double vblank_open(void) { /* the refresh period in ms, or 0 */
    const char *e = getenv("ULTRACOMBO_VBLANK");
    double t0 = 0, t = 0, p, ago;
    unsigned s0 = 0, s = 0;
    if (e && *e == '0') { fprintf(stderr, "display: ULTRACOMBO_VBLANK=0, the timer paces\n"); return 0; }
    vbl_fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (vbl_fd < 0) { fprintf(stderr, "display: /dev/dri/card0: %s, the timer paces\n", strerror(errno)); return 0; }
    if (vblank(1, &t0, &s0) && vblank(60, &t, &s) && s != s0) {
        p = (t - t0) / (s - s0);
        ago = now_ms() - t;
        if (p > 16.3 && p < 17.3 && ago < 50 && ago > -1) {
            fprintf(stderr, "display: %.2f Hz, the game follows it (made for 58.96 Hz)\n", 1000 / p);
            return p;
        }
        fprintf(stderr, "display: refresh every %.3f ms, seen %.1f ms late: not used, the timer paces\n", p, ago);
    }
    else fprintf(stderr, "display: no refresh to wait for (%s), the timer paces\n", strerror(errno));
    close(vbl_fd);
    vbl_fd = -1;
    return 0;
}
