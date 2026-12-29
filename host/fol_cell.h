#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#define FOL_STEEP 3.7321       // tan(75 degrees): no place on ground steeper than this
#define FOL_LEAN 0.3640        // tan(20 degrees): a place leans from straight up at most this
#define FOL_FLAT 4            // a place's tilt byte (look byte 0, about degrees) at most
#define FOL_BAND_TOP 3.98     // m over a listing's band a place's y byte still holds
#define FOL_SINK 0.05         // m a place sits under the ground
#define FOL_CELL_MAX 1024     // places in a cell (layers x places a layer) at most
#define FOL_REROLLS 24        // new spots tried for a place whose band has no listing with room

#define FOL_STRETCH 5.0   // the bake writes a kind's largest size (head float FOL_STRETCH_AT + 1) times this: 500 %

typedef int (*FolGround)(void *ctx, double x, double z, double *y);
// a kind's 2 m thickness layer; lo, hi: each cell's size range in FOL_SIZE_STEP % (0: the call's), byte_of: a step's size byte
typedef struct { const uint8_t *g; int w, h; double x0, z0, cell; const uint8_t *lo, *hi, *byte_of; } FolPaint;

static const int FOL_SIZE_AT[4] = {4, 8, 4, 4};        // Turf blade height, Moss leaf scale, Stone size, Undergrowth scale
static const int FOL_STRETCH_AT[4] = {2, -1, 0, -1};   // head floats of the size range (Turf c3[80..81], Stone c5[116..117]); -1 none
static const int FOL_SIZE_TOP[4] = {500, 500, 500, 100};
#define FOL_MOSS_TOP 500.0   // Moss byte 8 at 255 is 5x a plain tuft: vk_shader.cpp kSurvivorsMossLeaf / kSurvivorsMossLeafPlain
#define FOL_SIZE_MIN 10
#define FOL_SIZE_STEP 10
#define FOL_SIZE_STEPS 50

// a size in % as kind k's size byte; head: the file's 6 head floats as written (stretched)
static int fol_size_byte(int k, int pct, const float *head) {
    double v = pct * 255.0 / (k == 1 ? FOL_MOSS_TOP : 100.0);
    const int at = FOL_STRETCH_AT[k];
    if (at >= 0 && head[at + 1] > head[at])
        v = (pct / 100.0 * head[at + 1] / FOL_STRETCH - head[at]) / (head[at + 1] - head[at]) * 255.0;
    const int b = (int)lround(v < 0 ? 0 : v > 255 ? 255 : v);
    return k == 1 && b < 1 ? 1 : b;   // (Moss byte 8 at 0 is full size)
}
static void fol_size_bytes(int k, const float *head, uint8_t byte_of[FOL_SIZE_STEPS + 1]) {
    for (int s = 0; s <= FOL_SIZE_STEPS; s++) byte_of[s] = (uint8_t)fol_size_byte(k, s * FOL_SIZE_STEP, head);
}
// the size bytes painted at world (x, z): the cell's, else the most painted of its 8 neighbours with sizes; none keeps lo, hi
static void fol_paint_size(const FolPaint *p, double x, double z, int *lo, int *hi) {
    if (!p || !p->g || !p->lo || !p->hi || !p->byte_of) return;
    const long cx = (long)floor((x - p->x0) / p->cell), cz = (long)floor((z - p->z0) / p->cell);
    long best = -1;
    int most = -1;
    for (int q = 0; q < 9; q++) {
        const long qx = cx + q % 3 - 1, qz = cz + q / 3 - 1;
        if (qx < 0 || qz < 0 || qx >= p->w || qz >= p->h) continue;
        const size_t i = (size_t)qz * p->w + qx;
        if (!p->lo[i] || !p->hi[i] || p->lo[i] > FOL_SIZE_STEPS || p->hi[i] > FOL_SIZE_STEPS) continue;
        const int v = q == 4 ? 256 : p->g[i];
        if (v > most) most = v, best = (long)i;
    }
    if (best < 0) return;
    const int a = p->lo[best], b = p->hi[best];
    *lo = p->byte_of[a < b ? a : b], *hi = p->byte_of[b];
}

static uint32_t fol_hash(long gx, long gz, int place) {
    uint32_t h = (uint32_t)gx * 73856093u ^ (uint32_t)gz * 19349663u ^ (uint32_t)(place + 1) * 83492791u;
    h ^= h >> 15, h *= 2246822519u, h ^= h >> 13, h *= 3266489917u, h ^= h >> 16;
    return h;
}
// 0.02 .. 1: the place shows where the thickness / 255 at its spot (fol_place_spot) is over it
static double fol_place_draw(long gx, long gz, int place) { return 0.02 + 0.98 * ((fol_hash(gx, gz, place) & 0xffff) / 65536.0); }
// a place's spot in its 4 m cell, in 1/64 m
#define FOL_DRAWN_STEP (62.5 / 32)   // m between the game's terrain mesh corners (program de97d1daff5eb7a7: 32 squares a 62.5 m patch)
// a point in a square of the drawn mesh: u, v 0..1 from its (x low, z low) corner; split from (x low, z high) to (x high, z low)
static double fol_drawn_tri(double h00, double h10, double h01, double h11, double u, double v) {
    return u + v <= 1 ? h00 + u * (h10 - h00) + v * (h01 - h00) : h11 + (1 - u) * (h01 - h11) + (1 - v) * (h10 - h11);
}
// the ground from heights at the drawn mesh's corners (x0, z0 a corner; 0: not kept): 0 where a corner is not kept
static int fol_drawn_height(const float *hy, uint32_t w, uint32_t h, float x0, float z0, double x, double z, double *y) {
    const double fx = (x - x0) / FOL_DRAWN_STEP, fz = (z - z0) / FOL_DRAWN_STEP;
    const long cx = (long)floor(fx), cz = (long)floor(fz);
    if (!hy || cx < 0 || cz < 0 || cx + 1 >= (long)w || cz + 1 >= (long)h) return 0;
    const float *r0 = hy + (size_t)cz * w + cx, *r1 = r0 + w;
    if (r0[0] == 0 || r0[1] == 0 || r1[0] == 0 || r1[1] == 0) return 0;
    *y = fol_drawn_tri(r0[0], r0[1], r1[0], r1[1], fx - cx, fz - cz);
    return 1;
}
static void fol_place_spot(long gx, long gz, int kind, int place, uint8_t *x, uint8_t *z) {
    const uint32_t h = fol_hash(gx, gz, place + 7919 + kind * 1000003);
    *x = (uint8_t)h, *z = (uint8_t)(h >> 8);
}
// the thickness (0 .. 255) at world (x, z) of a w x h grid of cells from corner x0, z0: between the cells' middles
static double fol_grid_at(const uint8_t *g, int w, int h, double x0, double z0, double cell, double x, double z) {
    if (!g) return 0;
    const double fx = (x - x0) / cell - 0.5, fz = (z - z0) / cell - 0.5;
    const long ix = (long)floor(fx), iz = (long)floor(fz);
    const double tx = fx - ix, tz = fz - iz;
    double v = 0;
    for (int q = 0; q < 4; q++) {
        const long cx = ix + (q & 1), cz = iz + (q >> 1);
        if (cx >= 0 && cz >= 0 && cx < w && cz < h) v += g[(size_t)cz * w + cx] * ((q & 1) ? tx : 1 - tx) * ((q >> 1) ? tz : 1 - tz);
    }
    return v;
}

// One 4 m cell (world grid gx, gz; corner wx, wz) of L listings of m places. Each listing has its own 4 m band, so a
// cell on a slope spreads its bands over its listings; a place whose band has no listing with room is tried at other
// spots in the cell where the paint is thick enough for it, else left off. Writes band_byte[L] (0: listing off) and the rows of the listings on; tails NULL
// keeps each row's look bytes. Returns the places on.
// look byte 3 whose up direction is nearest the unit normal n (the game's mesh programs: tilt from c, turn b3 x 3.8832 rad)
static uint8_t fol_tilt_byte(double nx, double ny, double nz) {
    int best = 0;
    double most = -2;
    for (int b = 0; b < 128; b++) {
        const double c = 1 - (2.0 * b + 1) / 256, th = 1.5707963 - 0.8727 * c - 0.6981 * c * c * c, ph = b * 3.8832;
        const double ux = sin(th) * cos(ph), uz = sin(th) * sin(ph), len = sqrt(ux * ux + c * c + uz * uz);
        const double d = (ux * nx + c * ny + uz * nz) / len;
        if (d > most) most = d, best = b;
    }
    return (uint8_t)best;
}
static int fol_steep(FolGround ground, void *ctx, double x, double z) {
    double x0, x1, z0, z1;
    if (!ground(ctx, x - 0.5, z, &x0) || !ground(ctx, x + 0.5, z, &x1) || !ground(ctx, x, z - 0.5, &z0) || !ground(ctx, x, z + 0.5, &z1))
        return 0;
    return (x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0) > FOL_STEEP * FOL_STEEP;
}
static int fol_cell_lay(int L, int m, const uint8_t *on_at, long gx, long gz, double wx, double wz, FolGround ground, void *ctx,
                        const FolPaint *paint, int kind, const uint8_t *tails, uint32_t ntails, int size_at, int size_lo, int size_hi, uint8_t *rows, uint8_t *band_byte) {
    const int places = L * m < FOL_CELL_MAX ? L * m : FOL_CELL_MAX;
    enum { BANDS = 16 };
    long band_of[BANDS];
    int band_n = 0, count[BANDS] = {0}, layers[BANDS] = {0}, used[BANDS] = {0};
    uint8_t px[FOL_CELL_MAX], pz[FOL_CELL_MAX], look[FOL_CELL_MAX];
    double py[FOL_CELL_MAX];
    signed char pb[FOL_CELL_MAX];
    for (int i = 0; i < places; i++) {
        pb[i] = -1;
        if (!on_at[i]) continue;
        fol_place_spot(gx, gz, kind, i, &px[i], &pz[i]);
        look[i] = (uint8_t)(fol_hash(gx, gz, i + 7919 + kind * 1000003) >> 16);
        if (!ground(ctx, wx + px[i] / 64.0, wz + pz[i] / 64.0, &py[i]) || fol_steep(ground, ctx, wx + px[i] / 64.0, wz + pz[i] / 64.0)) continue;
        const long b = (long)floor((py[i] - FOL_SINK) / 4.0);
        int k = 0;
        while (k < band_n && band_of[k] != b) k++;
        if (k == band_n) {
            if (band_n == BANDS) continue;
            band_of[band_n++] = b;
        }
        count[k]++, pb[i] = (signed char)k;
    }
    for (int given = 0; given < L; given++) {   // first a listing to each band, most places first; then to the most left over
        int best = -1;
        long most = 0;
        for (int k = 0; k < band_n; k++) {
            const long over = count[k] - (long)layers[k] * m, score = layers[k] ? over : 1000000L + count[k];
            if (over > 0 && score > most) most = score, best = k;
        }
        if (best < 0) break;
        layers[best]++;
    }
    for (int i = 0; i < places; i++) {
        if (pb[i] < 0) continue;
        if (layers[pb[i]] && used[pb[i]] < layers[pb[i]] * m) { used[pb[i]]++; continue; }
        pb[i] = -1;
        for (int t = 1; t <= FOL_REROLLS && pb[i] < 0; t++) {
            const uint32_t h = fol_hash(gx, gz, i + 7919 + t * 104723 + kind * 1000003);
            const uint8_t x = (uint8_t)h, z = (uint8_t)(h >> 8);
            double y;
            if (paint && fol_grid_at(paint->g, paint->w, paint->h, paint->x0, paint->z0, paint->cell, wx + x / 64.0, wz + z / 64.0) / 255.0 <=
                             fol_place_draw(gx, gz, i)) continue;
            if (!ground(ctx, wx + x / 64.0, wz + z / 64.0, &y) || fol_steep(ground, ctx, wx + x / 64.0, wz + z / 64.0)) continue;
            const long b = (long)floor((y - FOL_SINK) / 4.0);
            for (int k = 0; k < band_n; k++)
                if (band_of[k] == b && used[k] < layers[k] * m) {
                    px[i] = x, pz[i] = z, py[i] = y, pb[i] = (signed char)k, used[k]++;
                    break;
                }
        }
    }
    int on_n = 0, l = 0;
    for (int k = 0; k < band_n; k++) {
        const long by = 127 + band_of[k];
        int next = 0;
        for (int n = 0; n < layers[k] && l < L; n++, l++) {
            uint8_t *lr = rows + 12 * (size_t)l * m;
            int slot = 0;
            for (; next < places && slot < m; next++) {
                if (pb[next] != k) continue;
                uint8_t *r = lr + 12 * slot++;
                r[0] = px[next], r[2] = pz[next];
                const long y = lround((py[next] - FOL_SINK - band_of[k] * 4.0) / 4.0 * 256);
                r[1] = (uint8_t)(y < 0 ? 0 : y > 255 ? 255 : y);
                if (tails && ntails) memcpy(r + 3, tails + 9 * (size_t)(look[next] % ntails), 9);
                double yx0, yx1, yz0, yz1;
                const double sx = wx + px[next] / 64.0, sz = wz + pz[next] / 64.0;
                if (kind != 1 && ground(ctx, sx - 0.5, sz, &yx0) && ground(ctx, sx + 0.5, sz, &yx1) && ground(ctx, sx, sz - 0.5, &yz0) &&
                    ground(ctx, sx, sz + 0.5, &yz1)) {
                    const double s = sqrt((yx0 - yx1) * (yx0 - yx1) + (yz0 - yz1) * (yz0 - yz1)), k = s > FOL_LEAN ? FOL_LEAN / s : 1;
                    const double gx_ = (yx0 - yx1) * k, gz_ = (yz0 - yz1) * k, len = sqrt(gx_ * gx_ + 1 + gz_ * gz_);
                    r[3] = fol_tilt_byte(gx_ / len, 1 / len, gz_ / len);
                } else if (r[3] > FOL_FLAT) r[3] = FOL_FLAT;
                if (size_at >= 0) {
                    int lo = size_lo, hi = size_hi;
                    fol_paint_size(paint, sx, sz, &lo, &hi);
                    if (lo > hi) lo = hi;
                    r[size_at] = (uint8_t)(lo + fol_hash(gx, gz, next + 104729) % (uint32_t)(hi - lo + 1));
                }
            }
            band_byte[l] = slot && by > 0 && by <= 255 ? (uint8_t)by : 0;
            if (!band_byte[l]) continue;
            on_n += slot;
            for (int s = slot; s < m; s++) memcpy(lr + 12 * s, lr, 12);   // (an empty slot draws as one with the first)
        }
    }
    for (; l < L; l++) band_byte[l] = 0;
    return on_n;
}
