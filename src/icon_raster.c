/* Vector mark: teal rounded square, white braces.
   Rasterized per pixel size so Windows never has to scale a bitmap. */

#include "icon_raster.h"

#include <math.h>
#include <string.h>

typedef struct {
    double x, y;
} V2;

static double lin_chan(int c) {
    double x = (double)c / 255.0;
    if (x <= 0.04045) return x / 12.92;
    return pow((x + 0.055) / 1.055, 2.4);
}

static int srgb_chan(double c) {
    double x;
    if (c <= 0.0031308) x = 12.92 * c;
    else x = 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    if (x < 0.0) x = 0.0;
    if (x > 1.0) x = 1.0;
    return (int)(x * 255.0 + 0.5);
}

static const double k_dark_src[3] = {10.0, 90.0, 86.0};
static const double k_teal_src[3] = {13.0, 122.0, 114.0};

static double g_teal[3];
static double g_dark[3];
static int g_color_ready;

static void ensure_colors(void) {
    int i;
    if (g_color_ready) return;
    for (i = 0; i < 3; i++) {
        g_teal[i] = lin_chan((int)k_teal_src[i]);
        g_dark[i] = lin_chan((int)k_dark_src[i]);
    }
    g_color_ready = 1;
}

static void add_pt(V2 *pts, int *n, int cap, double x, double y) {
    if (*n > 0) {
        double dx = pts[*n - 1].x - x;
        double dy = pts[*n - 1].y - y;
        if (dx * dx + dy * dy < 1e-12) return;
    }
    if (*n < cap) {
        pts[*n].x = x;
        pts[*n].y = y;
        (*n)++;
    }
}

static void add_cubic(V2 *pts, int *n, int cap, V2 a, V2 b, V2 c, V2 d, int steps) {
    int i;
    for (i = 0; i <= steps; i++) {
        double t = (double)i / (double)steps;
        double u = 1.0 - t;
        double x = u * u * u * a.x + 3.0 * u * u * t * b.x + 3.0 * u * t * t * c.x + t * t * t * d.x;
        double y = u * u * u * a.y + 3.0 * u * u * t * b.y + 3.0 * u * t * t * c.y + t * t * t * d.y;
        add_pt(pts, n, cap, x, y);
    }
}

/* `{` in a unit box: nose on the left, hooks on the right. */
static int brace_local(V2 *pts, int cap) {
    int n = 0;
    add_cubic(pts, &n, cap, (V2){0.72, 0.02}, (V2){0.55, 0.02}, (V2){0.40, 0.08}, (V2){0.38, 0.18}, 8);
    add_pt(pts, &n, cap, 0.38, 0.38);
    add_cubic(pts, &n, cap, (V2){0.38, 0.38}, (V2){0.38, 0.44}, (V2){0.10, 0.44}, (V2){0.02, 0.50}, 8);
    add_cubic(pts, &n, cap, (V2){0.02, 0.50}, (V2){0.10, 0.56}, (V2){0.38, 0.56}, (V2){0.38, 0.62}, 8);
    add_pt(pts, &n, cap, 0.38, 0.82);
    add_cubic(pts, &n, cap, (V2){0.38, 0.82}, (V2){0.40, 0.92}, (V2){0.55, 0.98}, (V2){0.72, 0.98}, 8);
    return n;
}

static void place_brace(const V2 *local, int n, V2 *out, int right, double size) {
    int i;
    for (i = 0; i < n; i++) {
        double x = size * (0.05 + local[i].x * 0.40);
        double y = size * (0.15 + local[i].y * 0.70);
        if (right) x = size - x;
        out[i].x = x;
        out[i].y = y;
    }
}

static double dist_seg(double px, double py, V2 a, V2 b) {
    double vx = b.x - a.x;
    double vy = b.y - a.y;
    double wx = px - a.x;
    double wy = py - a.y;
    double c2 = vx * vx + vy * vy;
    double t = c2 == 0.0 ? 0.0 : (wx * vx + wy * vy) / c2;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    return hypot(px - (a.x + t * vx), py - (a.y + t * vy));
}

static double stroke_sd(double px, double py, const V2 *pts, int n, double rad) {
    double d = 1e9;
    int i;
    for (i = 0; i < n - 1; i++) {
        double dist = dist_seg(px, py, pts[i], pts[i + 1]);
        if (dist < d) d = dist;
    }
    return d - rad;
}

static double sd_round_rect(double px, double py, double size, double radius, double bleed) {
    double half = size * 0.5 + bleed;
    double r = radius;
    double qx, qy, outside, inside;
    if (r > size * 0.5) r = size * 0.5;
    qx = fabs(px - size * 0.5) - (half - r);
    qy = fabs(py - size * 0.5) - (half - r);
    outside = hypot(qx > 0.0 ? qx : 0.0, qy > 0.0 ? qy : 0.0);
    inside = qx > qy ? qx : qy;
    if (inside > 0.0) inside = 0.0;
    return outside + inside - r;
}

static double coverage(double sd) {
    /* About one pixel of edge. Narrower than a blur, wide enough to stay smooth. */
    double c = 0.5 - sd / 0.85;
    if (c < 0.0) return 0.0;
    if (c > 1.0) return 1.0;
    return c;
}

void icon_render_rgba(unsigned char *rgba, int size) {
    V2 local[96];
    V2 left[96];
    V2 right[96];
    int n, y, x, samples, sy, sx;
    double stroke;
    double tile_r;
    const double bleed = 0.6;

    if (!rgba || size < 1) return;
    if (size > 256) size = 256;
    ensure_colors();
    n = brace_local(local, 96);
    place_brace(local, n, left, 0, (double)size);
    place_brace(local, n, right, 1, (double)size);
    stroke = (double)size * 0.055;
    if (stroke < 1.15) stroke = 1.15;
    tile_r = (double)size * 0.22;
    samples = size <= 48 ? 8 : 4;

    for (y = 0; y < size; y++) {
        for (x = 0; x < size; x++) {
            double acc_a = 0.0, acc_r = 0.0, acc_g = 0.0, acc_b = 0.0;
            int count = samples * samples;
            for (sy = 0; sy < samples; sy++) {
                for (sx = 0; sx < samples; sx++) {
                    double px = (double)x + ((double)sx + 0.5) / (double)samples;
                    double py = (double)y + ((double)sy + 0.5) / (double)samples;
                    double tile = coverage(sd_round_rect(px, py, (double)size, tile_r, bleed));
                    double shade = (py / (double)size);
                    double cr, cg, cb, sd, ink, oa, pr, pg, pb;
                    shade = shade * shade * 0.8;
                    cr = g_teal[0] * (1.0 - shade) + g_dark[0] * shade;
                    cg = g_teal[1] * (1.0 - shade) + g_dark[1] * shade;
                    cb = g_teal[2] * (1.0 - shade) + g_dark[2] * shade;
                    sd = stroke_sd(px, py, left, n, stroke);
                    {
                        double sd_r = stroke_sd(px, py, right, n, stroke);
                        if (sd_r < sd) sd = sd_r;
                    }
                    ink = coverage(sd) * tile;
                    oa = ink + tile * (1.0 - ink);
                    if (oa > 0.0) {
                        pr = (ink + cr * tile * (1.0 - ink)) / oa;
                        pg = (ink + cg * tile * (1.0 - ink)) / oa;
                        pb = (ink + cb * tile * (1.0 - ink)) / oa;
                    } else {
                        pr = pg = pb = 0.0;
                    }
                    acc_a += oa;
                    acc_r += pr * oa;
                    acc_g += pg * oa;
                    acc_b += pb * oa;
                }
            }
            {
                double oa = acc_a / (double)count;
                unsigned char *p = rgba + ((size_t)y * (size_t)size + (size_t)x) * 4;
                int a;
                if (oa < 1.0 / 255.0) {
                    p[0] = p[1] = p[2] = p[3] = 0;
                    continue;
                }
                a = (int)(oa * 255.0 + 0.5);
                if (a > 255) a = 255;
                p[0] = (unsigned char)srgb_chan((acc_r / (double)count) / oa);
                p[1] = (unsigned char)srgb_chan((acc_g / (double)count) / oa);
                p[2] = (unsigned char)srgb_chan((acc_b / (double)count) / oa);
                p[3] = (unsigned char)a;
            }
        }
    }
}
