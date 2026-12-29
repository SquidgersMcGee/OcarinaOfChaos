// (Survivors) The level editor's Design tool: the player boxes an area of the game view, draws on its picture and writes what to change; the AI reads it (op request)
#if defined(_WIN32)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../third_party/stb_image/stb_image.h"
#pragma GCC diagnostic pop

enum { SK_PENS = 5, SK_ERASE = SK_PENS, SK_BRUSHES };
enum { A_SK = 20000, A_SK_UNDO = A_SK + SK_BRUSHES, A_SK_REDO, A_SK_CLEAR, A_SK_TEXT, A_SK_SEND, A_SK_LINK, A_SK_NEW, A_SK_END };
enum { RQ_NONE, RQ_HIDE, RQ_SHOT, RQ_READY };
#define SK_STROKES 512
#define SK_POINTS 16384
#define SK_UNDO 24
#define SK_ITEMS (MKWVK_EDIT_ITEMS - 320)
#define SK_TEXT 300
#define SK_ROW 52
#define SK_HIDE_TICKS 3
#define SK_SHOT_TICKS 600
static const char *const sk_brush_names[SK_BRUSHES] = {"Red", "Yellow", "Green", "Blue", "White", "Erase"};
static const uint8_t sk_rgb[SK_PENS][3] = {{235, 50, 40}, {250, 215, 40}, {60, 210, 80}, {60, 140, 250}, {250, 250, 250}};
static const float SKX0 = 0.272f, SKX1 = 0.992f, SKY0 = 0.02f, SKY1 = 0.76f, SKT0 = 0.772f, SKT1 = 0.935f;
static const float SK_PEN_W = 0.004f, SK_ERASE_R = 0.03f;   // window heights; picture heights
typedef struct { float u, v; } SkPoint;   // in the picture: 0..1 from its left, 0..1 from its top
typedef struct { int pen, first, n; } SkStroke;
typedef struct { int sn, pn; SkStroke s[SK_STROKES]; SkPoint p[SK_POINTS]; } SkData;
typedef struct {
    float r[4];                        // the box on the screen: x0 y0 x1 y1, 0..1 from the top left
    double eye[3], look[3], fov_x, fov_y;   // fov in degrees
    float corner[4][3];                // the ground under the picture's top left, top right, bottom right, bottom left: x, z, height
    int hit[4];
    char text[SK_TEXT + 1];
    int strokes;
} SkReq;
static SkData sk, sk_tmp;
static SkData *sk_hist[2][SK_UNDO];
static int sk_hist_n[2];
static SkReq rq, rq_sent;
static int rq_state, rq_drag, rq_ticks, rq_gen, sk_brush, sk_mode, sk_full_said, sk_sent_wait, sk_pic_id, sk_hid;
static float rq_a[2], rq_b[2];
static float sk_q[4];   // the picture's place on the screen: x0 y0 x1 y1
static uint8_t *rq_full, *rq_crop;
static int rq_fw, rq_fh, rq_cw, rq_ch;
static char sk_pic[40], rq_shot[MAX_PATH], rq_drawn[MAX_PATH], rq_boxed[MAX_PATH];
static int64_t sk_clear_at, sk_sent_at, sk_taken_at, sk_read_at, sk_back_at;
static volatile int sk_shot_gen_done, sk_shot_ok;

static float sk_aspect(void) { return rq_ch > 0 ? (float)rq_cw / (float)rq_ch : 1; }

/* ---- the drawing on the picture and its undo ---- */

static void sk_hist_free(int w) {
    while (sk_hist_n[w]) free(sk_hist[w][--sk_hist_n[w]]);
}
static void sk_hist_push(int w) {
    if (sk_hist_n[w] == SK_UNDO) free(sk_hist[w][0]), memmove(sk_hist[w], sk_hist[w] + 1, (SK_UNDO - 1) * sizeof *sk_hist[w]), sk_hist_n[w]--;
    SkData *d = (SkData *)malloc(sizeof *d);
    if (d) memcpy(d, &sk, sizeof *d), sk_hist[w][sk_hist_n[w]++] = d;
}
static void sk_step(void) { sk_hist_push(0), sk_hist_free(1); }
static void sketch_undo(int back) {
    const int from = back ? 0 : 1;
    if (!sk_hist_n[from]) return say("nothing to %s in the drawing", back ? "undo" : "redo");
    sk_hist_push(!from);
    SkData *d = sk_hist[from][--sk_hist_n[from]];
    memcpy(&sk, d, sizeof sk), free(d);
}
static void sk_add(float u, float v) {
    if (sk.pn >= SK_POINTS) {
        if (!sk_full_said) say("the drawing is full: erase some of it"), sk_full_said = 1;
        return;
    }
    sk.p[sk.pn++] = (SkPoint){fminf(1, fmaxf(0, u)), fminf(1, fmaxf(0, v))};
    sk.s[sk.sn - 1].n++;
}
static void sk_begin(float u, float v) {
    if (sk.sn >= SK_STROKES || sk.pn >= SK_POINTS) return say("the drawing is full: erase some of it");
    sk_step();
    sk.s[sk.sn++] = (SkStroke){sk_brush, sk.pn, 0};
    sk_full_said = 0;
    sk_add(u, v);
    sk_mode = 1;
}
static void sk_draw_to(float u, float v) {
    const SkStroke *s = &sk.s[sk.sn - 1];
    const SkPoint *q = &sk.p[s->first + s->n - 1];
    if (hypotf((u - q->u) * sk_aspect(), v - q->v) >= 0.004f) sk_add(u, v);
}
static void sk_erase(float u, float v) {   // the points within SK_ERASE_R go; a stroke cut in two is two strokes
    SkData *o = &sk_tmp;
    const float a = sk_aspect();
    int changed = 0;
    o->sn = o->pn = 0;
    for (int i = 0; i < sk.sn; i++) {
        const SkStroke *s = &sk.s[i];
        int start = -1;
        for (int k = 0; k <= s->n; k++) {
            const int cut = k == s->n || hypotf((sk.p[s->first + k].u - u) * a, sk.p[s->first + k].v - v) <= SK_ERASE_R;
            if (k < s->n && cut) changed = 1;
            if (!cut) {
                if (start < 0) start = k;
                continue;
            }
            if (start < 0) continue;
            const int n = k - start;
            start = -1;
            if (o->sn >= SK_STROKES) return;
            o->s[o->sn] = (SkStroke){s->pen, o->pn, n};
            memcpy(&o->p[o->pn], &sk.p[s->first + k - n], (size_t)n * sizeof *o->p);
            o->pn += n, o->sn++;
        }
    }
    if (changed) memcpy(&sk, o, sizeof sk);
}

/* ---- pictures: the shot read back, cropped, drawn on; PNGs in editor_thumbs ---- */

static uint32_t sk_crc(const uint8_t *p, size_t n) {
    static uint32_t tab[256];
    static int made;
    if (!made) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xedb88320u ^ (v >> 1) : v >> 1;
            tab[i] = v;
        }
        made = 1;
    }
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; i++) c = tab[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}
static void sk_put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v; }
static int sk_png(const char *path, const uint8_t *rgb, int w, int h) {   // RGB, deflate's stored blocks
    const size_t row = (size_t)w * 3 + 1, raw = row * (size_t)h, blocks = (raw + 65534) / 65535, idat = 2 + raw + blocks * 5 + 4;
    uint8_t *r = (uint8_t *)malloc(raw), *c = (uint8_t *)malloc(idat + 12);
    FILE *f = r && c ? fopen(path, "wb") : NULL;
    if (!f) return free(r), free(c), 0;
    for (int y = 0; y < h; y++) r[row * (size_t)y] = 0, memcpy(r + row * (size_t)y + 1, rgb + (size_t)y * w * 3, (size_t)w * 3);
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw; i++) a = (a + r[i]) % 65521, b = (b + a) % 65521;
    uint8_t *o = c + 8;
    *o++ = 0x78, *o++ = 0x01;
    for (size_t at = 0; at < raw; at += 65535) {
        const size_t n = raw - at < 65535 ? raw - at : 65535;
        *o++ = at + n >= raw, *o++ = (uint8_t)n, *o++ = (uint8_t)(n >> 8), *o++ = (uint8_t)~n, *o++ = (uint8_t)(~n >> 8);
        memcpy(o, r + at, n), o += n;
    }
    sk_put32(o, b << 16 | a), o += 4;
    sk_put32(c, (uint32_t)idat), memcpy(c + 4, "IDAT", 4), sk_put32(o, sk_crc(c + 4, idat + 4));
    uint8_t ih[25] = {0, 0, 0, 13, 'I', 'H', 'D', 'R'}, end[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xae, 0x42, 0x60, 0x82};
    sk_put32(ih + 8, (uint32_t)w), sk_put32(ih + 12, (uint32_t)h), ih[16] = 8, ih[17] = 2, sk_put32(ih + 21, sk_crc(ih + 4, 17));
    const int ok = fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8 && fwrite(ih, 1, 25, f) == 25 && fwrite(c, 1, idat + 12, f) == idat + 12 && fwrite(end, 1, 12, f) == 12;
    fclose(f), free(r), free(c);
    return ok;
}
static uint8_t *sk_read_png(const char *path, int *w, int *h) {   // RGB
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? (uint8_t *)malloc((size_t)n) : NULL;
    const int got = b && fread(b, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    int ch;
    uint8_t *px = got ? stbi_load_from_memory(b, (int)n, w, h, &ch, 3) : NULL;
    free(b);
    return px;
}
static void sk_dot(uint8_t *rgb, int w, int h, double x, double y, double r, const uint8_t col[3]) {
    for (int j = (int)floor(y - r); j <= (int)ceil(y + r); j++)
        for (int i = (int)floor(x - r); i <= (int)ceil(x + r); i++) {
            if (i < 0 || j < 0 || i >= w || j >= h || (i + 0.5 - x) * (i + 0.5 - x) + (j + 0.5 - y) * (j + 0.5 - y) > r * r) continue;
            memcpy(rgb + ((size_t)j * w + i) * 3, col, 3);
        }
}
static void sk_burn(uint8_t *rgb, int w, int h) {
    const double r = fmax(1.5, h * 0.006);
    for (int i = 0; i < sk.sn; i++) {
        const SkStroke *s = &sk.s[i];
        const SkPoint *p = &sk.p[s->first];
        for (int k = 0; k < s->n; k++) {
            const SkPoint *a = &p[k ? k - 1 : 0], *b = &p[k];
            const double ax = a->u * w, ay = a->v * h, bx = b->u * w, by = b->v * h, d = hypot(bx - ax, by - ay);
            const int m = (int)fmin(4000, ceil(d / (r * 0.5))) + 1;
            for (int q = 0; q <= m; q++) sk_dot(rgb, w, h, ax + (bx - ax) * q / m, ay + (by - ay) * q / m, r, sk_rgb[s->pen]);
        }
    }
}
static void sk_pic_drop(void) {
    char path[MAX_PATH], rel[64];
    if (sk_pic[0] && snprintf(rel, sizeof rel, "editor_thumbs\\%s.png", sk_pic) < (int)sizeof rel && survivors_home(path, sizeof path, rel)) DeleteFileA(path);
    sk_pic[0] = 0;
}
static int sk_crop_make(void) {
    int w, h;
    uint8_t *full = sk_read_png(rq_shot, &w, &h);
    if (!full) return 0;
    const int x0 = (int)floorf(rq.r[0] * w), y0 = (int)floorf(rq.r[1] * h);
    const int x1 = (int)ceilf(rq.r[2] * w), y1 = (int)ceilf(rq.r[3] * h);
    const int cw = (x1 < w ? x1 : w) - (x0 > 0 ? x0 : 0), ch = (y1 < h ? y1 : h) - (y0 > 0 ? y0 : 0);
    uint8_t *crop = cw > 1 && ch > 1 ? (uint8_t *)malloc((size_t)cw * ch * 3) : NULL;
    if (!crop) return stbi_image_free(full), 0;
    for (int j = 0; j < ch; j++) memcpy(crop + (size_t)j * cw * 3, full + ((size_t)(y0 + j) * w + x0) * 3, (size_t)cw * 3);
    char path[MAX_PATH], rel[64];
    if (!sk_pic_id && survivors_home(path, sizeof path, "editor_thumbs\\request_crop_*.png")) {   // (the last run's)
        WIN32_FIND_DATAA fd;
        HANDLE fh = FindFirstFileA(path, &fd);
        char old[MAX_PATH];
        for (int more = fh != INVALID_HANDLE_VALUE; more; more = FindNextFileA(fh, &fd))
            if (snprintf(rel, sizeof rel, "editor_thumbs\\%s", fd.cFileName) < (int)sizeof rel && survivors_home(old, sizeof old, rel)) DeleteFileA(old);
        if (fh != INVALID_HANDLE_VALUE) FindClose(fh);
    }
    snprintf(rel, sizeof rel, "editor_thumbs\\request_crop_%d.png", sk_pic_id + 1);
    if (!survivors_home(path, sizeof path, rel) || !sk_png(path, crop, cw, ch)) return stbi_image_free(full), free(crop), 0;
    sk_pic_drop();
    snprintf(sk_pic, sizeof sk_pic, "request_crop_%d", ++sk_pic_id);
    if (rq_full) stbi_image_free(rq_full);
    free(rq_crop);
    rq_full = full, rq_fw = w, rq_fh = h, rq_crop = crop, rq_cw = cw, rq_ch = ch;
    return 1;
}

/* ---- the request: the box dragged, its camera and ground, the shot ---- */

static void sk_shot_done(void *ctx, int64_t present, int ok) {
    (void)present;
    __atomic_store_n(&sk_shot_ok, ok, __ATOMIC_RELAXED);
    __atomic_store_n(&sk_shot_gen_done, (int)(intptr_t)ctx, __ATOMIC_RELEASE);
}
static void sk_unhide(void) {
    if (sk_hid) ai_hide_panels = 0, sk_hid = 0;
}
static void sketch_close(void) {
    sk_unhide();
    if (rq_state == RQ_SHOT) rq_gen = rq_gen % 1000000 + 1;
    rq_state = RQ_NONE, rq_drag = 0, sk_mode = 0;
    sk.sn = sk.pn = 0, sk_hist_free(0), sk_hist_free(1);
    rq.text[0] = 0;
    if (ed_typing == 3) ed_typing = 0;
    sk_pic_drop();
}
static void sketch_new_box(void) {
    char keep[sizeof rq.text];
    memcpy(keep, rq.text, sizeof keep);
    sketch_close();
    memcpy(rq.text, keep, sizeof keep);
}
static int sketch_open(void) { return rq_state == RQ_READY; }
static void sk_box_taken(void) {
    rq.r[0] = fminf(rq_a[0], rq_b[0]), rq.r[1] = fminf(rq_a[1], rq_b[1]), rq.r[2] = fmaxf(rq_a[0], rq_b[0]), rq.r[3] = fmaxf(rq_a[1], rq_b[1]);
    double eye[3], dir[3];
    if (view_ray(0, 0, eye, dir)) memcpy(rq.eye, eye, sizeof eye), memcpy(rq.look, dir, sizeof dir);
    rq.fov_y = p11 > 0 ? 2 * atan(1 / p11) * 57.29577951308232 : 0, rq.fov_x = p00 > 0 ? 2 * atan(1 / p00) * 57.29577951308232 : 0;   // degrees a radian
    const float cu[4] = {rq.r[0], rq.r[2], rq.r[2], rq.r[0]}, cv[4] = {rq.r[1], rq.r[1], rq.r[3], rq.r[3]};
    for (int i = 0; i < 4; i++) {
        float g[3] = {0, 0, 0};
        rq.hit[i] = aim_at(cu[i] * 2 - 1, 1 - cv[i] * 2, g);
        rq.corner[i][0] = g[0], rq.corner[i][1] = g[2], rq.corner[i][2] = g[1];
    }
}
static void sk_shot_tick(void) {
    if (rq_state == RQ_HIDE) {
        ai_hide_panels = 1, sk_hid = 1;
        if (++rq_ticks < SK_HIDE_TICKS) return;
        rq_gen = rq_gen % 1000000 + 1;
        if (!survivors_home(rq_shot, sizeof rq_shot, "editor_thumbs\\request_shot.png") || !rx_control_shot(rq_shot, -1, sk_shot_done, (void *)(intptr_t)rq_gen)) {
            sk_unhide(), rq_state = RQ_NONE;
            return say("the game view's picture could not be asked for");
        }
        rq_state = RQ_SHOT, rq_ticks = 0;
        return;
    }
    if (rq_state != RQ_SHOT) return;
    ai_hide_panels = 1;
    const int done = __atomic_load_n(&sk_shot_gen_done, __ATOMIC_ACQUIRE) == rq_gen;
    if (!done && ++rq_ticks <= SK_SHOT_TICKS) return;
    sk_unhide();
    if (!done || !__atomic_load_n(&sk_shot_ok, __ATOMIC_RELAXED) || !sk_crop_make()) {
        rq_state = RQ_NONE;
        return say("the game view's picture was not taken");
    }
    sk.sn = sk.pn = 0, sk_hist_free(0), sk_hist_free(1);
    rq_state = RQ_READY;
}

/* ---- the panel: the picture with its drawing, the text box under it; the tool's settings ---- */

static void sk_seg(float u0, float v0, float u1, float v1, float wh, uint32_t col) {
    char t[16];
    snprintf(t, sizeof t, "%.4f", wh);
    it(9, u0, v0, u1, v1, col, t);
}
static float sk_sx(float u) { return sk_q[0] + u * (sk_q[2] - sk_q[0]); }
static float sk_sy(float v) { return sk_q[1] + v * (sk_q[3] - sk_q[1]); }
static uint32_t sk_col(int pen) { return COL(sk_rgb[pen][0], sk_rgb[pen][1], sk_rgb[pen][2], 255); }
static void sk_place(void) {
    const float aw = SKX1 - SKX0 - 0.012f, ah = SKY1 - SKY0 - 0.012f, a = sk_aspect();
    const float h = fminf(ah, aw * scr_aspect / a), w = h * a / scr_aspect, mx = (SKX0 + SKX1) / 2, my = (SKY0 + SKY1) / 2;
    sk_q[0] = mx - w / 2, sk_q[1] = my - h / 2, sk_q[2] = mx + w / 2, sk_q[3] = my + h / 2;
}
static void sk_panel(void);
static void sketch_panels(void) {
    if (rq_state == RQ_READY) sk_panel();
    if (rq_drag) {
        const float x0 = fminf(rq_a[0], rq_b[0]), y0 = fminf(rq_a[1], rq_b[1]), x1 = fmaxf(rq_a[0], rq_b[0]), y1 = fmaxf(rq_a[1], rq_b[1]);
        it(1, x0, y0, x1, y1, COL(0, 0, 0, 200), NULL);
        it(1, x0 + 0.0015f, y0 + 0.0025f, x1 - 0.0015f, y1 - 0.0025f, c_gold, NULL);
    }
}
static void sk_panel(void) {
    sk_place();
    it(0, SKX0, SKY0, SKX1, SKT1, c_bg, NULL);
    it(1, SKX0, SKY0, SKX1, SKT1, c_edge, NULL);
    it(3, sk_q[0], sk_q[1], sk_q[2], sk_q[3], COL(255, 255, 255, 255), sk_pic);
    it(7, sk_q[0], sk_q[1], sk_q[2], sk_q[3], 0, NULL);
    for (int i = 0; i < sk.sn && panel.n < SK_ITEMS; i++) {
        const SkStroke *s = &sk.s[i];
        const SkPoint *p = &sk.p[s->first];
        if (s->n == 1) {
            it(5, sk_sx(p->u), sk_sy(p->v), SK_PEN_W / 2, 0, sk_col(s->pen), NULL);
            continue;
        }
        for (int a = 0, k = 1; k < s->n && panel.n < SK_ITEMS; k++) {
            const float du = (sk_sx(p[k].u) - sk_sx(p[a].u)) * scr_aspect, dv = sk_sy(p[k].v) - sk_sy(p[a].v);
            if (k < s->n - 1 && du * du + dv * dv < 0.004f * 0.004f) continue;
            sk_seg(sk_sx(p[a].u), sk_sy(p[a].v), sk_sx(p[k].u), sk_sy(p[k].v), SK_PEN_W, sk_col(s->pen)), a = k;
        }
    }
    if (ptr_x >= sk_q[0] && ptr_x <= sk_q[2] && ptr_y >= sk_q[1] && ptr_y <= sk_q[3])
        it(10, ptr_x, ptr_y, sk_brush == SK_ERASE ? SK_ERASE_R * (sk_q[3] - sk_q[1]) : SK_PEN_W, 0,
           sk_brush == SK_ERASE ? COL(255, 255, 255, 230) : sk_col(sk_brush), NULL);
    it(8, 0, 0, 0, 0, 0, NULL);
    it(1, sk_q[0], sk_q[1], sk_q[2], sk_q[3], c_edge, NULL);
    const int typing = ed_typing == 3;
    const float tx0 = SKX0 + 0.006f, tx1 = SKX1 - 0.006f, ty0 = SKT0, ty1 = SKT1 - 0.006f;
    it(0, tx0, ty0, tx1, ty1, typing ? c_on : c_btn, NULL);
    it(1, tx0, ty0, tx1, ty1, typing ? c_gold : c_edge, NULL);
    hit(tx0, ty0, tx1, ty1, A_SK_TEXT);
    if (!rq.text[0] && !typing) {
        ctext(tx0, ty0, tx1, ty1, c_dim, "Click here and write what to change");
        return;
    }
    char shown[SK_TEXT + 2], line[SK_ROW + 1];
    snprintf(shown, sizeof shown, "%s%s", rq.text, typing ? "_" : "");
    const float rh = (ty1 - ty0 - 0.006f) / 6;
    for (size_t at = 0, n = strlen(shown), r = 0; at < n && r < 6; r++) {
        size_t take = n - at < SK_ROW ? n - at : SK_ROW;
        if (at + take < n) {
            size_t sp = take;
            while (sp > SK_ROW / 2 && shown[at + sp] != ' ') sp--;
            if (shown[at + sp] == ' ') take = sp + 1;
        }
        memcpy(line, shown + at, take), line[take] = 0;
        text(tx0 + 0.006f, ty0 + 0.003f + (float)r * rh, c_text, "%s", line);
        at += take;
    }
}

static void sketch_flyout(float *py, float X0, float X1) {
    float y = *py;
    const float h = row_h, W = X1 - X0, bw = W / 3, tw = W / 3;
    const int64_t now = hos_now_ns();
    char l[64];
    if (rq_state != RQ_READY) {
        ctext(X0, y, X1, y + h, c_text, rq_state == RQ_HIDE || rq_state == RQ_SHOT ? "Taking the picture" : "Left drag over the game: box an area"), y += h;
        ctext(X0, y, X1, y + h, c_dim, "Right drag: look. Wheel: move. W A S D: fly."), y += h + 0.008f;
    } else {
        button(X0, y, X1, y + h, 0, A_SK_NEW, "New box (hide the picture)");
        y += h + 0.004f;
        for (int i = 0; i < SK_BRUSHES; i++) {
            const float x0 = X0 + (float)(i % 3) * bw, y0 = y + (float)(i / 3) * (h + 0.004f);
            button(x0, y0, x0 + bw - 0.003f, y0 + h, sk_brush == i, A_SK + i, sk_brush_names[i]);
            if (i < SK_PENS) it(0, x0 + 0.005f, y0 + h - 0.0045f, x0 + bw - 0.008f, y0 + h - 0.0015f, sk_col(i), NULL);
        }
        y += 2 * (h + 0.004f);
        const int asking = sk_clear_at && now - sk_clear_at < 3000000000LL;
        button(X0, y, X0 + tw - 0.003f, y + h, 0, A_SK_UNDO, "Undo");
        button(X0 + tw, y, X0 + 2 * tw - 0.003f, y + h, 0, A_SK_REDO, "Redo");
        button(X0 + 2 * tw, y, X1, y + h, asking, A_SK_CLEAR, asking ? "Sure? Click" : "Clear");
        y += h + 0.008f;
    }
    button(X0, y, X1, y + h, survivors_ai_link_want, A_SK_LINK, survivors_ai_link_want ? "AI link: on" : "AI link: off");
    y += h + 0.004f;
    const float sh = 0.042f;
    button(X0, y, X1, y + sh, sk_sent_wait, A_SK_SEND, "Send to AI");
    y += sh + 0.003f;
    if (!survivors_ai_link_want) snprintf(l, sizeof l, "The AI link is off: the AI cannot see the editor");
    else if (!sk_sent_at) snprintf(l, sizeof l, "Not sent yet");
    else if (sk_read_at > sk_sent_at) snprintf(l, sizeof l, "The AI read the request");
    else if (sk_taken_at > sk_sent_at) snprintf(l, sizeof l, "The AI was told. It reads it next");
    else snprintf(l, sizeof l, "Waiting for the AI link (%d s)", (int)((now - sk_sent_at) / 1000000000LL));
    ctext(X0, y, X1, y + h, sk_read_at > sk_sent_at ? c_gold : c_dim, l), y += h + 0.004f;
    if (rq_state == RQ_READY) {
        ctext(X0, y, X1, y + h, c_dim, "Left drag on the picture: draw."), y += h;
        ctext(X0, y, X1, y + h, c_dim, "Enter: send. Esc: close."), y += h;
    }
    *py = y;
}

static int sketch_over(double fx, double fy) { return rq_state == RQ_READY && fx >= SKX0 && fx <= SKX1 && fy >= SKY0 && fy <= SKT1; }

static int sk_send(void) {
    if (!level_dir[0]) return say("the AI changes custom levels only: make or open one"), 0;
    if (rq_state != RQ_READY || !rq_crop || !rq_full) return say("box an area first: left drag over the game"), 0;
    if (!rq.text[0] && !sk.sn) return say("write what to change first"), 0;
    uint8_t *drawn = (uint8_t *)malloc((size_t)rq_cw * rq_ch * 3), *boxed = (uint8_t *)malloc((size_t)rq_fw * rq_fh * 3);
    int ok = drawn && boxed && survivors_home(rq_drawn, sizeof rq_drawn, "editor_thumbs\\request_drawn.png") &&
             survivors_home(rq_boxed, sizeof rq_boxed, "editor_thumbs\\request_boxed.png");
    if (ok) {
        memcpy(drawn, rq_crop, (size_t)rq_cw * rq_ch * 3), sk_burn(drawn, rq_cw, rq_ch);
        memcpy(boxed, rq_full, (size_t)rq_fw * rq_fh * 3);
        const int x0 = (int)floorf(rq.r[0] * rq_fw), y0 = (int)floorf(rq.r[1] * rq_fh), x1 = (int)ceilf(rq.r[2] * rq_fw) - 1, y1 = (int)ceilf(rq.r[3] * rq_fh) - 1;
        static const uint8_t box_col[3] = {255, 220, 0};
        for (int j = y0 - 2; j <= y1 + 2; j++)
            for (int i = x0 - 2; i <= x1 + 2; i++) {
                const int edge = i < x0 + 1 || i > x1 - 1 || j < y0 + 1 || j > y1 - 1;
                if (edge && i >= 0 && j >= 0 && i < rq_fw && j < rq_fh) memcpy(boxed + ((size_t)j * rq_fw + i) * 3, box_col, 3);
            }
        ok = sk_png(rq_drawn, drawn, rq_cw, rq_ch) && sk_png(rq_boxed, boxed, rq_fw, rq_fh);
    }
    free(drawn), free(boxed);
    if (!ok) return say("the request's pictures were not written"), 0;
    rq.strokes = sk.sn, rq_sent = rq;
    sk_sent_at = hos_now_ns(), sk_sent_wait = 1, survivors_ai_link_want = 1;
    if (ed_typing == 3) ed_typing = 0;
    say("sent to the AI");
    return 1;
}

static int sketch_act(int a) {
    if (a == A_UNDO || a == A_REDO) {
        if (!sketch_open()) return 0;
        return sketch_undo(a == A_UNDO), 1;
    }
    if (a < A_SK || a >= A_SK_END) return 0;
    if (a < A_SK + SK_BRUSHES) sk_brush = a - A_SK;
    else if (a == A_SK_UNDO || a == A_SK_REDO) sketch_undo(a == A_SK_UNDO);
    else if (a == A_SK_NEW) sketch_new_box();
    else if (a == A_SK_CLEAR) {
        if (sk_clear_at && hos_now_ns() - sk_clear_at < 3000000000LL) sk_step(), sk.sn = sk.pn = 0, sk_clear_at = 0, say("drawing cleared (Undo brings it back)");
        else sk_clear_at = hos_now_ns();
    } else if (a == A_SK_TEXT) ed_typing = ed_typing == 3 ? 0 : 3, sk_back_at = 0;
    else if (a == A_SK_SEND) sk_send();
    else if (a == A_SK_LINK) {
        survivors_ai_link_want = !survivors_ai_link_want;
        say(survivors_ai_link_want ? "AI link on: the AI can read and change this level" : "AI link off: the AI cannot see the editor");
    }
    return 1;
}

static void sketch_keys(void) {   // the request's text: letters (Shift: capitals), digits, space and punctuation; Enter sends, Esc leaves
    static const char shifted[] = ")!@#$%^&*(";
    static const struct { int vk; char plain, shift; } marks[] = {
        {VK_SPACE, ' ', ' '},   {VK_OEM_MINUS, '-', '_'}, {VK_OEM_PLUS, '=', '+'}, {VK_OEM_COMMA, ',', '<'}, {VK_OEM_PERIOD, '.', '>'},
        {VK_OEM_1, ';', ':'},   {VK_OEM_2, '/', '?'},     {VK_OEM_7, '\'', '"'},  {VK_OEM_4, '[', '{'},     {VK_OEM_6, ']', '}'}};
    size_t n = strlen(rq.text);
    const int shift = key(VK_SHIFT);
    for (int vk = 'A'; vk <= 'Z'; vk++)
        if (pressed(vk) && n < SK_TEXT) rq.text[n++] = (char)(shift ? vk : tolower(vk));
    for (int vk = '0'; vk <= '9'; vk++)
        if (pressed(vk) && n < SK_TEXT) rq.text[n++] = shift ? shifted[vk - '0'] : (char)vk;
    for (size_t i = 0; i < sizeof marks / sizeof *marks; i++)
        if (pressed(marks[i].vk) && n < SK_TEXT) rq.text[n++] = shift ? marks[i].shift : marks[i].plain;
    const int64_t now = hos_now_ns();
    if (pressed(VK_BACK)) {
        if (n) n--;
        sk_back_at = now + 450000000LL;
    } else if (key(VK_BACK) && sk_back_at && now >= sk_back_at) {
        if (n) n--;
        sk_back_at = now + 35000000LL;
    }
    rq.text[n] = 0;
    if (pressed(VK_RETURN)) ed_typing = 0, sk_send();
    else if (pressed(VK_ESCAPE)) ed_typing = 0;
}

static void sketch_tick(int on, double fx, double fy, int ptr_ok, int lmb, int click, int over_ui) {
    sk_shot_tick();
    if (!on) {
        rq_drag = 0;
        if (ed_typing == 3) ed_typing = 0;
        sk_mode = 0;
        return;
    }
    const int in_pic = rq_state == RQ_READY && fx >= sk_q[0] && fx <= sk_q[2] && fy >= sk_q[1] && fy <= sk_q[3];
    const float u = sk_q[2] > sk_q[0] ? (float)((fx - sk_q[0]) / (sk_q[2] - sk_q[0])) : 0, v = sk_q[3] > sk_q[1] ? (float)((fy - sk_q[1]) / (sk_q[3] - sk_q[1])) : 0;
    if (click && !sk_mode && rq_state != RQ_HIDE && rq_state != RQ_SHOT) {
        if (in_pic && sk_brush == SK_ERASE) sk_step(), sk_mode = 2;
        else if (in_pic) sk_begin(u, v);
        else if (ptr_ok && !over_ui) {
            if (ed_typing == 3) ed_typing = 0;
            rq_a[0] = rq_b[0] = (float)fmin(1, fmax(0, fx)), rq_a[1] = rq_b[1] = (float)fmin(1, fmax(0, fy)), rq_drag = 1;
        }
    }
    if (sk_mode == 1) {
        if (lmb) sk_draw_to(u, v);
        else sk_mode = 0;
    } else if (sk_mode == 2) {
        if (lmb) sk_erase(u, v);
        else sk_mode = 0;
    } else if (rq_drag) {
        rq_b[0] = (float)fmin(1, fmax(0, fx)), rq_b[1] = (float)fmin(1, fmax(0, fy));
        if (!lmb) {
            rq_drag = 0;
            if (fabsf(rq_b[0] - rq_a[0]) < 0.02f || fabsf(rq_b[1] - rq_a[1]) < 0.02f) return;   // fractions of the window
            if (ai_look_state) return say("the AI is taking pictures: try again in a moment");
            sk_mode = 0, sk_box_taken(), rq_state = RQ_HIDE, rq_ticks = 0;
        }
    }
}

/* ---- the AI's side (survivors_ai.c, the game's thread): the request sent, and Send to AI's flag for the MCP bridge ---- */

static const char sk_rules[] =
    "The player boxed an area of the editor's game view, wrote what to change there (text) and may have drawn on its "
    "picture. pictures[0] is the boxed area as the camera saw it, with the player's drawing over it; pictures[1] is the "
    "whole view with the box drawn on it in yellow. The drawing is a rough sketch: it never gives exact positions, sizes "
    "or shapes. Where the picture is in the level: corners are the ground under the picture's top left, top right, bottom "
    "right and bottom left as [x, z, height] in metres (null where that corner shows no ground); box is their bounds; "
    "camera is the eye, its look direction and its field of view. ground and models are what is inside box now. Make "
    "the change the text asks for with the tools (ground, models, layout with change, dress with box), inside box unless "
    "the text says otherwise, in as few calls as the tools allow, each one undo step. Change nothing else. Do not answer "
    "the player in words: the change in the game is the answer.";

int survivors_request_ready(void) { return rq_sent.r[2] > rq_sent.r[0]; }
int survivors_request_json(AiBuf *b, float box[4]) {
    if (!survivors_request_ready()) return 0;
    const SkReq *r = &rq_sent;
    sk_read_at = hos_now_ns();
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    for (int i = 0; i < 4; i++)
        if (r->hit[i]) lo[0] = fminf(lo[0], r->corner[i][0]), lo[1] = fminf(lo[1], r->corner[i][1]), hi[0] = fmaxf(hi[0], r->corner[i][0]), hi[1] = fmaxf(hi[1], r->corner[i][1]);
    const int has_box = hi[0] >= lo[0];
    ai_buf_printf(b, "{\"text\":");
    ai_buf_str(b, r->text);
    ai_buf_printf(b, ",\"rules\":");
    ai_buf_str(b, sk_rules);
    ai_buf_printf(b, ",\"drawn_strokes\":%d,\"camera\":{\"eye\":[%.2f,%.2f,%.2f],\"look\":[%.4f,%.4f,%.4f],\"fov_x\":%.1f,\"fov_y\":%.1f}", r->strokes,
                  r->eye[0], r->eye[1], r->eye[2], r->look[0], r->look[1], r->look[2], r->fov_x, r->fov_y);
    ai_buf_printf(b, ",\"screen_box\":[%.4f,%.4f,%.4f,%.4f],\"corners\":[", r->r[0], r->r[1], r->r[2], r->r[3]);
    for (int i = 0; i < 4; i++) {
        if (r->hit[i]) ai_buf_printf(b, "%s[%.2f,%.2f,%.2f]", i ? "," : "", r->corner[i][0], r->corner[i][1], r->corner[i][2]);
        else ai_buf_printf(b, "%snull", i ? "," : "");
    }
    ai_buf_printf(b, "]");
    if (has_box) {
        box[0] = lo[0], box[1] = lo[1], box[2] = hi[0], box[3] = hi[1];
        const float span = fmaxf(hi[0] - lo[0], hi[1] - lo[1]);
        const int n = (int)fminf(16, fmaxf(2, ceilf(span / 2)));   // a row every 2 m at most
        ai_buf_printf(b, ",\"box\":[%.2f,%.2f,%.2f,%.2f],\"ground\":{\"n\":%d,\"heights\":[", lo[0], lo[1], hi[0], hi[1], n);
        for (int j = 0; j < n; j++) {
            ai_buf_printf(b, "%s[", j ? "," : "");
            for (int i = 0; i < n; i++) {
                float g;
                const double x = lo[0] + (hi[0] - lo[0]) * i / (n - 1), z = lo[1] + (hi[1] - lo[1]) * j / (n - 1);
                if (ground_at(x, z, &g)) ai_buf_printf(b, "%s%.2f", i ? "," : "", g);
                else ai_buf_printf(b, "%snull", i ? "," : "");
            }
            ai_buf_printf(b, "]");
        }
        ai_buf_printf(b, "],\"rows\":\"z from box[1] to box[3], each row x from box[0] to box[2]\"}");
    } else ai_buf_printf(b, ",\"box\":null,\"ground\":null");
    ai_buf_printf(b, ",\"pictures\":[");
    ai_buf_str(b, rq_drawn);
    ai_buf_printf(b, ",");
    ai_buf_str(b, rq_boxed);
    ai_buf_printf(b, "]");
    return has_box ? 1 : 2;
}
void survivors_sketch_inbox(AiBuf *b) {
    ai_buf_printf(b, "{\"sent\":%s,\"level\":", sk_sent_wait ? "true" : "false");
    ai_buf_str(b, lv_name);
    ai_buf_printf(b, "}");
    if (sk_sent_wait) sk_sent_wait = 0, sk_taken_at = hos_now_ns();
}
#else
int survivors_request_ready(void) { return 0; }
int survivors_request_json(AiBuf *b, float box[4]) { (void)b, (void)box; return 0; }
void survivors_sketch_inbox(AiBuf *b) { ai_buf_printf(b, "{\"sent\":false}"); }
#endif
