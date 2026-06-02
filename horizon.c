=== horizon ===
/*
 * horizon.c - Schwarzschild black hole renderer
 *
 * Real-time ray-traced rendering of a non-rotating black hole
 * with a glowing accretion disk and gravitational lensing of
 * the background. Light rays are integrated step-by-step under
 * a 1/r^3 acceleration that approximates the geodesic equation
 * for a Schwarzschild photon.
 *
 * Build:  gcc horizon.c -o horizon -lm
 * Run:    ./horizon
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>

#define WIDTH        80
#define HEIGHT       32

/* ---------- vector helpers ---------- */
typedef struct { float x, y, z; } V3;
static inline V3 v3(float x, float y, float z) { V3 r = {x, y, z}; return r; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x+b.x, a.y+b.y, a.z+b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x-b.x, a.y-b.y, a.z-b.z); }
static inline V3 vmul(V3 a, float s) { return v3(a.x*s, a.y*s, a.z*s); }
static inline V3 vmix(V3 a, V3 b, float t) {
    return v3(a.x*(1-t)+b.x*t, a.y*(1-t)+b.y*t, a.z*(1-t)+b.z*t);
}
static inline float vdot(V3 a, V3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline float vlen(V3 a) { return sqrtf(vdot(a,a)); }
static inline V3 vnorm(V3 a) { float l = vlen(a); return v3(a.x/l, a.y/l, a.z/l); }
static inline V3 vcross(V3 a, V3 b) {
    return v3(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x);
}

/* ---------- black hole params ---------- */
static const float RS            = 1.0f;          /* Schwarzschild radius          */
static const float EVENT_HORIZON = 1.05f;         /* photon-capture radius         */
static const float R_INNER       = 2.6f;          /* disk inner radius             */
static const float R_OUTER       = 7.5f;          /* disk outer radius             */
static const float ESCAPE_R      = 40.0f;         /* declare photon "escaped"      */
static const int   MAX_STEPS     = 260;
static const float STEP          = 0.18f;

/* ---------- shading helpers ---------- */
static V3 sky(V3 dir) {
    float t = 0.5f * (dir.y + 1.0f);
    V3 deep = v3(0.02f, 0.01f, 0.05f);
    V3 high = v3(0.06f, 0.02f, 0.12f);
    V3 c = vmix(deep, high, t);
    /* deterministic "star" sprinkle from direction */
    float h = sinf(dir.x * 91.345f + dir.y * 47.853f + dir.z * 73.156f) * 4321.7f;
    h -= floorf(h);
    if (h > 0.9985f) return v3(0.95f, 0.95f, 1.00f);
    if (h > 0.9970f) return v3(0.55f, 0.55f, 0.70f);
    return c;
}

static V3 disk_color(float r, float phi) {
    float frac = (r - R_INNER) / (R_OUTER - R_INNER);
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    /* hot white-yellow at the inner edge, deep red at the outer */
    V3 hot  = v3(1.00f, 0.95f, 0.75f);
    V3 cool = v3(0.55f, 0.10f, 0.02f);
    V3 c = vmix(hot, cool, frac);
    /* swirl: gentle radial + angular ripple */
    float swirl = 0.7f + 0.3f * sinf(phi * 6.0f + r * 2.5f);
    return vmul(c, swirl);
}

/* ---------- photon integrator ---------- */
static V3 trace_photon(V3 pos, V3 dir) {
    float prev_y = pos.y;
    V3    prev   = pos;

    for (int i = 0; i < MAX_STEPS; i++) {
        float r = vlen(pos);

        if (r < EVENT_HORIZON) return v3(0.0f, 0.0f, 0.0f);   /* swallowed */
        if (r > ESCAPE_R)       return sky(dir);              /* escaped   */

        /* Apply gravitational pull on the photon.
         * Choosing -1.5 * RS / r^3 * r_vec roughly matches the
         * Schwarzschild light-bending angle 4GM/(c^2 b) for grazing rays. */
        float r3 = r * r * r;
        V3 accel = vmul(pos, -1.5f * RS / r3);
        dir = vnorm(vadd(dir, vmul(accel, STEP)));

        prev = pos;
        prev_y = pos.y;
        pos = vadd(pos, vmul(dir, STEP));

        /* Disk crossing in y = 0 plane */
        if (prev_y * pos.y < 0.0f) {
            float t = prev_y / (prev_y - pos.y);
            V3 cross = vadd(prev, vmul(vsub(pos, prev), t));
            float cr = sqrtf(cross.x * cross.x + cross.z * cross.z);
            if (cr >= R_INNER && cr <= R_OUTER) {
                float phi = atan2f(cross.z, cross.x);
                return disk_color(cr, phi);
            }
        }
    }
    return v3(0.0f, 0.0f, 0.0f);
}

/* ---------- color to ANSI 256 ---------- */
static int rgb_to_ansi(V3 c) {
    float r = c.x, g = c.y, b = c.z;
    r = powf(r < 0 ? 0 : r > 1 ? 1 : r, 1.0f / 2.2f);
    g = powf(g < 0 ? 0 : g > 1 ? 1 : g, 1.0f / 2.2f);
    b = powf(b < 0 ? 0 : b > 1 ? 1 : b, 1.0f / 2.2f);
    int ri = (int)(r * 5.0f + 0.5f);
    int gi = (int)(g * 5.0f + 0.5f);
    int bi = (int)(b * 5.0f + 0.5f);
    return 16 + 36 * ri + 6 * gi + bi;
}

/* ---------- main ---------- */
int main(void) {
    printf("\x1b[?25l\x1b[2J");
    float angle = 0.0f;
    char  line[WIDTH * 24 + 32];

    for (;;) {
        /* Camera orbits the BH at radius ~9, slightly above the disk */
        V3 cam = v3(9.0f * cosf(angle), 1.6f, 9.0f * sinf(angle));
        V3 fwd = vnorm(vsub(v3(0, 0, 0), cam));
        V3 right = vnorm(vcross(fwd, v3(0, 1, 0)));
        V3 up = vcross(right, fwd);

        const float FOV          = 0.95f;
        const float ASPECT_CHAR  = 0.5f;

        printf("\x1b[H");
        for (int y = 0; y < HEIGHT; y++) {
            int prev = -1;
            char *q = line;
            for (int x = 0; x < WIDTH; x++) {
                float u = (float)(x - WIDTH/2) / (WIDTH/2);
                float v = (float)(HEIGHT/2 - y) / (HEIGHT/2);
                V3 dir = vnorm(vadd(vadd(vmul(right, u * FOV),
                                         vmul(up,    v * FOV * ASPECT_CHAR)),
                                    fwd));
                V3 c = trace_photon(cam, dir);
                int col = rgb_to_ansi(c);
                if (col != prev) {
                    q += sprintf(q, "\x1b[48;5;%dm", col);
                    prev = col;
                }
                *q++ = ' ';
            }
            q += sprintf(q, "\x1b[0m\n");
            fwrite(line, 1, q - line, stdout);
        }
        fflush(stdout);

        angle += 0.012f;
        usleep(15000);
    }
    return 0;
}

