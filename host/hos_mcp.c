#include "hos_mcp.h"
#include "control.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#endif

#define MCP_REQUEST_MAX 65000        // the pipe takes lines up to 65536 bytes (CTL_LINE_MAX in control.c)
#define MCP_PICTURE_MAX (24u << 20)  // bytes of one picture file

typedef struct { char *p; size_t n, cap; int failed; } Text;

static void text_put(Text *t, const char *s, size_t n) {
    if (t->failed) return;
    if (t->n + n + 1 > t->cap) {
        size_t cap = t->cap ? t->cap : 1024;
        while (t->n + n + 1 > cap) cap *= 2;
        char *p = (char *)realloc(t->p, cap);
        if (!p) { t->failed = 1; return; }
        t->p = p, t->cap = cap;
    }
    memcpy(t->p + t->n, s, n);
    t->n += n;
    t->p[t->n] = 0;
}
static void text_puts(Text *t, const char *s) { text_put(t, s, strlen(s)); }
static void text_printf(Text *t, const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n > 0) text_put(t, tmp, (size_t)n < sizeof tmp ? (size_t)n : sizeof tmp - 1);
}
static void text_json(Text *t, const char *s, size_t n) {
    text_put(t, "\"", 1);
    for (size_t i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { const char e[2] = {'\\', (char)c}; text_put(t, e, 2); }
        else if (c == '\n') text_put(t, "\\n", 2);
        else if (c == '\r') text_put(t, "\\r", 2);
        else if (c == '\t') text_put(t, "\\t", 2);
        else if (c < 0x20) text_printf(t, "\\u%04x", c);
        else text_put(t, (const char *)&c, 1);
    }
    text_put(t, "\"", 1);
}
static void text_base64(Text *t, const unsigned char *b, size_t n) {
    static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t v = (uint32_t)b[i] << 16 | (i + 1 < n ? (uint32_t)b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        const char q[4] = {k[v >> 18], k[v >> 12 & 63], i + 1 < n ? k[v >> 6 & 63] : '=', i + 2 < n ? k[v & 63] : '='};
        text_put(t, q, 4);
    }
}
static void text_free(Text *t) { free(t->p); memset(t, 0, sizeof *t); }

typedef struct { const char *p, *end; } Span;

static const char *js_space(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    return p;
}
static const char *js_string_end(const char *p, const char *end) {
    for (p++; p < end; p++) {
        if (*p == '\\') p++;
        else if (*p == '"') return p + 1;
    }
    return NULL;
}
static const char *js_value_end(const char *p, const char *end, int depth) {
    p = js_space(p, end);
    if (p >= end || depth > 64) return NULL;
    if (*p == '"') return js_string_end(p, end);
    if (*p == '{' || *p == '[') {
        const char close = *p == '{' ? '}' : ']';
        const int object = *p == '{';
        p = js_space(p + 1, end);
        if (p < end && *p == close) return p + 1;
        for (;;) {
            if (object) {
                p = js_space(p, end);
                if (p >= end || *p != '"') return NULL;
                p = js_string_end(p, end);
                if (!p) return NULL;
                p = js_space(p, end);
                if (p >= end || *p != ':') return NULL;
                p++;
            }
            p = js_value_end(p, end, depth + 1);
            if (!p) return NULL;
            p = js_space(p, end);
            if (p >= end) return NULL;
            if (*p == close) return p + 1;
            if (*p != ',') return NULL;
            p++;
        }
    }
    const char *q = p;
    while (q < end && *q != ',' && *q != '}' && *q != ']' && *q != ' ' && *q != '\t' && *q != '\n' && *q != '\r') q++;
    return q > p ? q : NULL;
}
static int js_whole(const char *p, size_t n, Span *out) {
    const char *end = p + n;
    p = js_space(p, end);
    const char *e = js_value_end(p, end, 0);
    if (!e || js_space(e, end) != end) return 0;
    out->p = p, out->end = e;
    return 1;
}
static int js_is(Span v, char first) { return v.p && v.p < v.end && *v.p == first; }
static int js_key_is(Span key, const char *name) {
    const size_t n = strlen(name);
    return (size_t)(key.end - key.p) == n + 2 && !memcmp(key.p + 1, name, n);
}
static int js_get(Span obj, const char *name, Span *out) {
    out->p = out->end = NULL;
    if (!js_is(obj, '{')) return 0;
    const char *p = js_space(obj.p + 1, obj.end);
    while (p < obj.end && *p == '"') {
        Span key = {p, js_string_end(p, obj.end)};
        if (!key.end) return 0;
        p = js_space(key.end, obj.end);
        if (p >= obj.end || *p != ':') return 0;
        Span val = {js_space(p + 1, obj.end), NULL};
        val.end = js_value_end(val.p, obj.end, 0);
        if (!val.end) return 0;
        if (js_key_is(key, name)) return *out = val, 1;
        p = js_space(val.end, obj.end);
        if (p < obj.end && *p == ',') p = js_space(p + 1, obj.end);
    }
    return 0;
}
static int js_next(Span arr, const char **at, Span *out) {
    if (!js_is(arr, '[')) return 0;
    const char *p = js_space(*at ? *at : arr.p + 1, arr.end);
    if (p < arr.end && *p == ',') p = js_space(p + 1, arr.end);
    if (p >= arr.end || *p == ']') return 0;
    out->p = p, out->end = js_value_end(p, arr.end, 0);
    if (!out->end) return 0;
    *at = out->end;
    return 1;
}
static void utf8_put(char **o, unsigned cp) {
    if (cp < 0x80) *(*o)++ = (char)cp;
    else if (cp < 0x800) *(*o)++ = (char)(0xC0 | cp >> 6), *(*o)++ = (char)(0x80 | (cp & 63));
    else if (cp < 0x10000) *(*o)++ = (char)(0xE0 | cp >> 12), *(*o)++ = (char)(0x80 | (cp >> 6 & 63)), *(*o)++ = (char)(0x80 | (cp & 63));
    else *(*o)++ = (char)(0xF0 | cp >> 18), *(*o)++ = (char)(0x80 | (cp >> 12 & 63)), *(*o)++ = (char)(0x80 | (cp >> 6 & 63)),
         *(*o)++ = (char)(0x80 | (cp & 63));
}
static unsigned hex4(const char *p) {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        const char c = p[i];
        v = v << 4 | (unsigned)(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0);
    }
    return v;
}
static char *js_text(Span v) {
    if (!js_is(v, '"')) return NULL;
    char *out = (char *)malloc((size_t)(v.end - v.p) + 1), *o = out;
    if (!out) return NULL;
    for (const char *p = v.p + 1; p < v.end - 1; p++) {
        if (*p != '\\') { *o++ = *p; continue; }
        p++;
        if (*p == 'n') *o++ = '\n';
        else if (*p == 't') *o++ = '\t';
        else if (*p == 'r') *o++ = '\r';
        else if (*p == 'b') *o++ = '\b';
        else if (*p == 'f') *o++ = '\f';
        else if (*p == 'u' && p + 4 < v.end) {
            unsigned cp = hex4(p + 1);
            p += 4;
            if (cp >= 0xD800 && cp < 0xDC00 && p + 6 < v.end && p[1] == '\\' && p[2] == 'u') {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (hex4(p + 3) - 0xDC00);
                p += 6;
            }
            utf8_put(&o, cp);
        } else *o++ = *p;
    }
    *o = 0;
    return out;
}
static int js_text_is(Span v, const char *want) {
    char *s = js_text(v);
    const int same = s && !strcmp(s, want);
    free(s);
    return same;
}

#ifdef _WIN32
static HANDLE std_in, std_out;
static int std_open(void) {
    std_in = GetStdHandle(STD_INPUT_HANDLE), std_out = GetStdHandle(STD_OUTPUT_HANDLE);
    return std_in && std_in != INVALID_HANDLE_VALUE && std_out && std_out != INVALID_HANDLE_VALUE;
}
static long std_read(char *p, size_t n) {
    DWORD got = 0;
    return ReadFile(std_in, p, (DWORD)n, &got, NULL) ? (long)got : -1;
}
static int std_wait(int ms) {   // 1: something to read (or the pipe gone, or not a pipe), 0: nothing in ms
    for (int t = 0; t < ms; t += 20) {
        DWORD ready = 0;
        if (!PeekNamedPipe(std_in, NULL, 0, NULL, &ready, NULL) || ready) return 1;
        Sleep(20);
    }
    return 0;
}
static int std_write(const char *p, size_t n) {
    while (n) {
        DWORD put = 0;
        if (!WriteFile(std_out, p, (DWORD)(n > 65536 ? 65536 : n), &put, NULL) || !put) return 0;
        p += put, n -= put;
    }
    return 1;
}
#else
static int std_open(void) { return 1; }
static int std_wait(int ms) {
    struct pollfd pf = {0, POLLIN, 0};
    return poll(&pf, 1, ms) != 0;
}
static long std_read(char *p, size_t n) {
    for (;;) {
        const ssize_t r = read(0, p, n);
        if (r >= 0 || errno != EINTR) return (long)r;
    }
}
static int std_write(const char *p, size_t n) {
    while (n) {
        const ssize_t r = write(1, p, n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return 0;
        p += r, n -= (size_t)r;
    }
    return 1;
}
#endif

static void pipe_path(char *out, size_t cap) {
    const char *env = getenv("HOS_CONTROL");
#ifdef _WIN32
    const char *name = env && *env ? env : HOS_CONTROL_AI_PIPE;
    snprintf(out, cap, "%s%s", !strncmp(name, "\\\\.\\pipe\\", 9) ? "" : "\\\\.\\pipe\\", name);
#else
    if (env && *env) {
        snprintf(out, cap, "%s", env);
        return;
    }
    const char *run = getenv("XDG_RUNTIME_DIR");   // Matches hos_control_ai_path in control.c
    if (run && *run) snprintf(out, cap, "%s/" HOS_CONTROL_AI_PIPE "/control.sock", run);
    else snprintf(out, cap, "/tmp/" HOS_CONTROL_AI_PIPE "-%u/control.sock", (unsigned)getuid());
#endif
}

static int game_alive(void) {   // 1: the game's AI pipe is there
    char path[600];
    pipe_path(path, sizeof path);
#ifdef _WIN32
    if (WaitNamedPipeA(path, 1)) return 1;
    return GetLastError() != ERROR_FILE_NOT_FOUND;
#else
    return access(path, F_OK) == 0;
#endif
}
static int game_closed(void) {   // 1: the game ran since this program started and has closed
    static int seen, misses;
    if (game_alive()) seen = 1, misses = 0;
    else if (seen && ++misses >= 3) return 1;
    return 0;
}

// One request line to the game and its reply line (malloc'd, no newline). NULL: why says what went wrong
static char *game_ask(const char *line, size_t len, double wait_ms, char *why, size_t whyn) {
    char path[400];
    pipe_path(path, sizeof path);
    Text reply = {0};
#ifdef _WIN32
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 50 && h == INVALID_HANDLE_VALUE; i++) {
        h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_PIPE_BUSY) break;
        WaitNamedPipeA(path, 100);
    }
    if (h == INVALID_HANDLE_VALUE) {
        snprintf(why, whyn, "The game does not answer on %s. Start Triforce and open the level editor.", path);
        return NULL;
    }
    DWORD put = 0;
    int ok = WriteFile(h, line, (DWORD)len, &put, NULL) && put == len;
    const ULONGLONG until = GetTickCount64() + (ULONGLONG)wait_ms;
    while (ok && !(reply.n && memchr(reply.p, '\n', reply.n))) {
        DWORD ready = 0;
        if (!PeekNamedPipe(h, NULL, 0, NULL, &ready, NULL)) { ok = 0; break; }
        if (!ready) {
            if (GetTickCount64() > until) break;
            Sleep(2);
            continue;
        }
        char buf[65536];
        DWORD got = 0;
        if (!ReadFile(h, buf, ready < sizeof buf ? ready : (DWORD)sizeof buf, &got, NULL) || !got) { ok = 0; break; }
        text_put(&reply, buf, got);
    }
    CloseHandle(h);
#else
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    int fd = strlen(path) < sizeof a.sun_path ? socket(AF_UNIX, SOCK_STREAM, 0) : -1;
    if (fd >= 0) strcpy(a.sun_path, path);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a)) {
        if (fd >= 0) close(fd);
        snprintf(why, whyn, "The game does not answer on %s. Start Triforce and open the level editor.", path);
        return NULL;
    }
    int ok = 1;
    for (size_t sent = 0; ok && sent < len;) {
        const ssize_t r = send(fd, line + sent, len - sent, MSG_NOSIGNAL);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) ok = 0;
        else sent += (size_t)r;
    }
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    while (ok && !(reply.n && memchr(reply.p, '\n', reply.n))) {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        const double left = wait_ms - ((double)(t.tv_sec - t0.tv_sec) * 1e3 + (double)(t.tv_nsec - t0.tv_nsec) / 1e6);
        if (left <= 0) break;
        struct pollfd pf = {fd, POLLIN, 0};
        const int pr = poll(&pf, 1, left > 200 ? 200 : (int)left + 1);
        if (pr < 0 && errno != EINTR) ok = 0;
        if (pr <= 0) continue;
        char buf[65536];
        const ssize_t r = recv(fd, buf, sizeof buf, 0);
        if (r <= 0) ok = 0;
        else text_put(&reply, buf, (size_t)r);
    }
    close(fd);
#endif
    char *nl = reply.n ? (char *)memchr(reply.p, '\n', reply.n) : NULL;
    if (!nl || reply.failed) {
        snprintf(why, whyn, ok ? "The game did not answer in time." : "The game closed the link before it answered.");
        text_free(&reply);
        return NULL;
    }
    *nl = 0;
    return reply.p;
}

static const struct { const char *name, *about, *props; } tools[] = {
    {"status", "Read the level editor's state: is it open, the level and its zone, the level's box in metres, the number "
               "of models against the limit. Call this first.", ""},
    {"guide", "Read the guides: the general guide (the three steps Shape, Dress, Fix; every command's arguments; the limits), "
              "the zone's guide, and the zone's kit of models with each model's size. Call this before the first layout.", ""},
    {"layout", "Shape step. Send the whole layout, or a change to it, in one call: floors, paths, ramps, drops, landmarks, timed gates. "
               "The game makes the ground, the ground paint and the cliff and wall models for it. One undo step. Returns "
               "the check report. The guide gives the argument format.", "\"layout\":{\"type\":\"object\",\"description\":\"The whole layout: seed, start [x, z], features. The guide gives the format.\"},\"change\":{\"type\":\"array\",\"items\":{\"type\":\"object\"},\"description\":\"Features to replace or add, by name, in the kept layout.\"},\"remove\":{\"type\":\"array\",\"items\":{\"type\":\"string\"},\"description\":\"Names of features to remove from the kept layout.\"},"},
    {"dress", "Dress step. Add the detail (blocks, rocks, props, trees, grass, stones) to the whole level or to one area, "
              "or clear the detail it made. One undo step. Returns the check report. The guide gives the argument format.", "\"box\":{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"description\":\"[x0, z0, x1, z1] in metres: dress only this area. The whole level when left out.\"},\"clear\":{\"type\":\"boolean\",\"description\":\"true: remove the detail in the box and add none.\"},\"density\":{\"type\":\"number\",\"description\":\"0.25 to 12: times the zone's usual number of detail models. 1 when left out.\"},"},
    {"look", "Take pictures of the level from the Survivors game camera (18 m up, 9 m back, 63.4 degrees down). Returns "
             "the pictures as images. Use it at set stops, after the check report has no faults. The guide gives the "
             "argument format.", "\"standard\":{\"type\":\"boolean\",\"description\":\"true: one wide picture and five along the first path.\"},\"views\":{\"type\":\"array\",\"items\":{\"type\":\"object\",\"properties\":{\"at\":{\"type\":\"array\",\"items\":{\"type\":\"number\"}},\"zoom\":{\"type\":\"number\"}}},\"description\":\"Pictures to take: each at [x, z] with zoom (1 is the game's camera, 4 is wide).\"},"},
    {"read", "Read numbers from the level: ground heights on a line or a coarse grid, the models in a box, the layout as "
             "the game holds it, the last check report. This also shows the player's hand edits. The guide gives the "
             "argument format.", "\"line\":{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"description\":\"[x0, z0, x1, z1, n]: n ground heights on a line.\"},\"grid\":{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"description\":\"[x0, z0, x1, z1, n]: n by n ground heights in a box.\"},\"models\":{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"description\":\"[x0, z0, x1, z1]: the models in a box.\"},\"layout\":{\"type\":\"boolean\",\"description\":\"true: the layout as the game holds it.\"},\"report\":{\"type\":\"boolean\",\"description\":\"true: the last check report.\"},"},
    {"models", "Fix step for models. Find models in the zone's catalogue by name, or place, move, turn, size or remove "
               "single models. The guide gives the argument format.", "\"find\":{\"type\":\"string\",\"description\":\"Text to find in model names.\"},\"limit\":{\"type\":\"number\"},\"place\":{\"type\":\"array\",\"items\":{\"type\":\"object\"},\"description\":\"Models to add: each name, at [x, z], and optional y, yaw in degrees, scale.\"},\"move\":{\"type\":\"array\",\"items\":{\"type\":\"object\"},\"description\":\"Models to change: each index, and at, y, yaw or scale.\"},\"remove\":{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"description\":\"Indexes of models to remove, from read. A remove changes the later indexes: read again before the next call.\"},"},
    {"ground", "Fix step for the ground. Raise, lower, flatten or smooth the ground in a circle or along a line, paint "
               "it, or paint grass, moss, stones or undergrowth on it. The guide gives the argument format.", "\"at\":{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"description\":\"[x, z]: the middle of a circle.\"},\"along\":{\"type\":\"array\",\"items\":{\"type\":\"array\",\"items\":{\"type\":\"number\"}},\"description\":\"[[x, z], ...]: a line in place of at.\"},\"radius\":{\"type\":\"number\",\"description\":\"Metres.\"},\"hardness\":{\"type\":\"number\",\"description\":\"0 .. 1: the part of the radius changed fully; the rest fades out. 1 lifts the whole circle evenly, keeping its shape. 0 when left out.\"},\"raise\":{\"type\":\"number\",\"description\":\"Metres up; under 0 lowers.\"},\"flatten\":{\"type\":\"number\",\"description\":\"The height to flatten to, in metres.\"},\"smooth\":{\"type\":\"boolean\"},\"paint\":{\"type\":\"number\",\"description\":\"A ground id to paint.\"},\"foliage\":{\"type\":\"string\",\"description\":\"Grass, Moss, Stone or Undergrowth: paint it.\"},\"density\":{\"type\":\"number\",\"description\":\"With foliage: 0 clears, 1 is full. 1 when left out.\"},"},
    {"request", "Read the change the player asked for in the editor's Design view: the area they boxed in the game view, "
                "what they wrote, and two pictures (the area with their drawing on it, and the whole view with the box). "
                "The drawing is a rough sketch, never exact positions or sizes. The corners say where the picture is: the "
                "ground under its four corners as [x, z, height]. Also the camera, a ground height grid and the models "
                "inside the box. Make the change it asks for with the other tools. A message asks you to call this when "
                "the player presses Send to AI.", ""},
    {"undo", "Take back the editor's last step (one layout, one dress, or one hand edit).", ""},
    {"redo", "Do again the step that the last undo took back.", ""},
};
#define TOOLS (sizeof tools / sizeof *tools)

static void tools_json(Text *t) {
    text_puts(t, "{\"tools\":[");
    for (size_t i = 0; i < TOOLS; i++) {
        text_printf(t, "%s{\"name\":\"%s\",\"description\":", i ? "," : "", tools[i].name);
        text_json(t, tools[i].about, strlen(tools[i].about));
        text_puts(t, ",\"inputSchema\":{\"type\":\"object\",\"properties\":{");
        text_puts(t, tools[i].props);
        text_puts(t, "\"deadline_ms\":{\"type\":\"number\","
                     "\"minimum\":0,\"maximum\":3600000,\"description\":\"How long to wait for the game's answer, in "
                     "milliseconds. 30000 when left out.\"}},\"additionalProperties\":true}}");
    }
    text_puts(t, "]}");
}

static void content_text(Text *t, const char *s, size_t n) {
    text_puts(t, "{\"type\":\"text\",\"text\":");
    text_json(t, s, n);
    text_puts(t, "}");
}
static void result_error(Text *t, const char *fmt, ...) {
    char msg[900];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    text_puts(t, "{\"content\":[");
    content_text(t, msg, strlen(msg));
    text_puts(t, "],\"isError\":true}");
}

#define MCP_PICTURE_PLAIN (256 << 10)   // bytes: a larger picture is sent smaller
#define MCP_PICTURE_WIDE 640            // pixels

static uint32_t be32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8), p[3] = (unsigned char)v; }
static uint32_t png_crc(const unsigned char *p, size_t n) {
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ c >> 1 : c >> 1;
    }
    return ~c;
}
static unsigned char *png_chunk(unsigned char *o, const char *type, const unsigned char *data, size_t n) {
    put32(o, (uint32_t)n), memcpy(o + 4, type, 4);
    if (n) memcpy(o + 8, data, n);
    put32(o + 8 + n, png_crc(o + 4, n + 4));
    return o + 12 + n;
}
// A PNG whose pixels are stored with no compression and no row filter, made smaller. NULL: not such a file
static unsigned char *png_small(const unsigned char *b, size_t n, size_t *out_n) {
    if (n < 33 || memcmp(b, "\x89PNG\r\n\x1a\n", 8) || memcmp(b + 12, "IHDR", 4)) return NULL;
    const uint32_t w = be32(b + 16), h = be32(b + 20);
    const int bpp = b[25] == 2 ? 3 : b[25] == 6 ? 4 : 0;
    if (b[24] != 8 || !bpp || b[28] || !w || !h || w > 16384 || h > 16384) return NULL;
    unsigned char *z = (unsigned char *)malloc(n), *raw = (unsigned char *)malloc((size_t)h * ((size_t)w * (size_t)bpp + 1));
    size_t zn = 0, rn = 0, at = 8;
    const size_t want = (size_t)h * ((size_t)w * (size_t)bpp + 1);
    int ok = z && raw;
    while (ok && at + 12 <= n) {
        const uint32_t len = be32(b + at);
        if (at + 12 + len > n) { ok = 0; break; }
        if (!memcmp(b + at + 4, "IDAT", 4)) memcpy(z + zn, b + at + 8, len), zn += len;
        at += 12 + len;
    }
    for (size_t p = 2; ok && rn < want;) {
        if (p + 5 > zn || (z[p] & 6)) { ok = 0; break; }
        const size_t len = z[p + 1] | (size_t)z[p + 2] << 8;
        if (p + 5 + len > zn || rn + len > want) { ok = 0; break; }
        memcpy(raw + rn, z + p + 5, len), rn += len, p += 5 + len;
    }
    const uint32_t f = (w + MCP_PICTURE_WIDE - 1) / MCP_PICTURE_WIDE, sw = w / (f ? f : 1), sh = h / (f ? f : 1);
    const size_t row = (size_t)w * (size_t)bpp + 1, srow = (size_t)sw * 3 + 1, sraw_n = (size_t)sh * srow;
    if (!ok || rn != want || f < 2 || !sw || !sh) return free(z), free(raw), NULL;
    for (uint32_t y = 0; y < h; y++) if (raw[y * row]) return free(z), free(raw), NULL;
    const size_t blocks = (sraw_n + 65534) / 65535, zcap = 2 + sraw_n + blocks * 5 + 4;
    unsigned char *sraw = (unsigned char *)malloc(sraw_n), *sz = (unsigned char *)malloc(zcap), *out = (unsigned char *)malloc(zcap + 100);
    if (!sraw || !sz || !out) return free(z), free(raw), free(sraw), free(sz), free(out), NULL;
    for (uint32_t y = 0; y < sh; y++) {
        sraw[y * srow] = 0;
        for (uint32_t x = 0; x < sw; x++)
            for (int c = 0; c < 3; c++) {
                uint32_t sum = 0;
                for (uint32_t j = 0; j < f; j++)
                    for (uint32_t i = 0; i < f; i++) sum += raw[(y * f + j) * row + 1 + (x * f + i) * (size_t)bpp + (size_t)c];
                sraw[y * srow + 1 + x * 3 + (size_t)c] = (unsigned char)(sum / (f * f));
            }
    }
    size_t q = 0;
    sz[q++] = 0x78, sz[q++] = 0x01;
    uint32_t a1 = 1, a2 = 0;
    for (size_t p = 0; p < sraw_n; p += 65535) {
        const size_t len = sraw_n - p < 65535 ? sraw_n - p : 65535;
        sz[q++] = p + len == sraw_n, sz[q++] = (unsigned char)len, sz[q++] = (unsigned char)(len >> 8), sz[q++] = (unsigned char)~len, sz[q++] = (unsigned char)(~len >> 8);
        memcpy(sz + q, sraw + p, len), q += len;
    }
    for (size_t p = 0; p < sraw_n; p++) a1 = (a1 + sraw[p]) % 65521, a2 = (a2 + a1) % 65521;
    put32(sz + q, a2 << 16 | a1), q += 4;
    unsigned char head[13], *o = out;
    put32(head, sw), put32(head + 4, sh), head[8] = 8, head[9] = 2, head[10] = head[11] = head[12] = 0;
    memcpy(o, b, 8), o += 8;
    o = png_chunk(o, "IHDR", head, 13), o = png_chunk(o, "IDAT", sz, q), o = png_chunk(o, "IEND", NULL, 0);
    *out_n = (size_t)(o - out);
    free(z), free(raw), free(sraw), free(sz);
    return out;
}

// One picture file as an image block. 0: the file could not be read, why says so
static int content_picture(Text *t, const char *path, char *why, size_t whyn) {
#ifdef _WIN32
    wchar_t wide[1200];
    FILE *f = MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1200) ? _wfopen(wide, L"rb") : NULL;
#else
    FILE *f = fopen(path, "rb");
#endif
    if (!f) return snprintf(why, whyn, "the picture %s could not be opened", path), 0;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = size > 0 && (unsigned long)size <= MCP_PICTURE_MAX ? (unsigned char *)malloc((size_t)size) : NULL;
    const int got = b && fread(b, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    if (!got) return free(b), snprintf(why, whyn, "the picture %s could not be read (%ld bytes)", path, size), 0;
    size_t small_n = 0;
    unsigned char *small = size > MCP_PICTURE_PLAIN ? png_small(b, (size_t)size, &small_n) : NULL;
    if (size > MCP_PICTURE_PLAIN && !small) return free(b), snprintf(why, whyn, "the picture is too large to send: read the file %s", path), 0;
    text_puts(t, ",{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"");
    if (small) text_base64(t, small, small_n);
    else text_base64(t, b, (size_t)size);
    text_puts(t, "\"}");
    free(b), free(small);
    return 1;
}

static void exe_path(char *out, size_t cap);
static void tool_call(Span params, Text *out) {
    Span name_v, args, deadline;
    js_get(params, "name", &name_v);
    char *name = js_text(name_v);
    size_t tool = TOOLS;
    for (size_t i = 0; name && i < TOOLS; i++)
        if (!strcmp(name, tools[i].name)) tool = i;
    free(name);
    if (tool == TOOLS) return result_error(out, "No such tool. The tools are status, guide, layout, dress, look, read, models, ground, request, undo and redo.");
    if (js_get(params, "arguments", &args) && !js_is(args, '{') && !js_is(args, 'n')) return result_error(out, "arguments: an object");
    double wait_ms = 30000;
    if (js_get(args, "deadline_ms", &deadline)) {
        char num[40];
        snprintf(num, sizeof num, "%.*s", (int)(deadline.end - deadline.p < 39 ? deadline.end - deadline.p : 39), deadline.p);
        wait_ms = strtod(num, NULL);
        if (!(wait_ms >= 0)) wait_ms = 0;
        if (wait_ms > 3600000) wait_ms = 3600000;
    }
    Text req = {0};
    text_printf(&req, "{\"id\":1,\"cmd\":\"editor\",\"op\":\"%s\",\"deadline_ms\":%.0f,\"args\":", tools[tool].name, wait_ms);
    if (js_is(args, '{')) {
        for (const char *p = args.p; p < args.end; p++) text_put(&req, *p == '\n' || *p == '\r' ? " " : p, 1);
    } else text_puts(&req, "{}");
    text_puts(&req, "}\n");
    if (req.failed || req.n > MCP_REQUEST_MAX) {
        text_free(&req);
        return result_error(out, "The call is too long: one command holds at most %d bytes. Send the layout in parts (a change to it), or fewer models in one call.", MCP_REQUEST_MAX);
    }
    char why[600];
    char *reply = game_ask(req.p, req.n, wait_ms + 5000, why, sizeof why);
    text_free(&req);
    if (!reply) return result_error(out, "%s", why);
    Span root, ok, result;
    if (!js_whole(reply, strlen(reply), &root) || !js_get(root, "ok", &ok)) {
        free(reply);
        return result_error(out, "The game's answer could not be read.");
    }
    if (!js_is(ok, 't')) {
        Span code_v, msg_v;
        js_get(root, "error", &code_v), js_get(root, "message", &msg_v);
        char *code = js_text(code_v), *msg = js_text(msg_v);
        if (code && !strcmp(code, "editor_closed")) result_error(out, "The level editor is not open. Open it in the game (Survivors, the level editor), then call again.");
        else if (code && !strcmp(code, "ai_link_off")) result_error(out, "The editor's \"AI link\" is off. Turn it on in the level editor, then call again.");
        else result_error(out, "%s: %s", code ? code : "error", msg ? msg : "the game refused the command");
        free(code), free(msg), free(reply);
        return;
    }
    if (!js_get(root, "result", &result)) result.p = "null", result.end = result.p + 4;
    text_puts(out, "{\"content\":[");
    content_text(out, result.p, (size_t)(result.end - result.p));
    Span pictures, one;
    const char *at = NULL;
    Text notes = {0};
    if (js_get(result, "pictures", &pictures)) {
        while (js_next(pictures, &at, &one)) {
            Span path_v = one;
            if (js_is(one, '{')) js_get(one, "path", &path_v);
            char *path = js_text(path_v);
            if (path && !content_picture(out, path, why, sizeof why)) text_printf(&notes, "%s%s", notes.n ? "; " : "", why);
            free(path);
        }
    }
    if (!strcmp(tools[tool].name, "status")) {
        char exe[520], watch[900];
        exe_path(exe, sizeof exe);
        const int n = snprintf(watch, sizeof watch, "Send to AI: if you have not yet, start the Monitor tool with its longest timeout, and again "
                               "each time it expires, on the command: \"%s\" --watch-send. It prints one line each time the player presses "
                               "Send to AI in the editor's Design view: then call request and make the change it asks for with the "
                               "other tools, in as few calls (undo steps) as they allow.", exe);
        text_puts(out, ",");
        content_text(out, watch, (size_t)n);
    }
    if (notes.n) {
        text_puts(out, ",");
        content_text(out, notes.p, notes.n);
    }
    text_free(&notes);
    text_puts(out, "],\"isError\":false}");
    free(reply);
}

static void answer(Span id, const char *result, size_t n) {
    Text t = {0};
    text_puts(&t, "{\"jsonrpc\":\"2.0\",\"id\":");
    text_put(&t, id.p, (size_t)(id.end - id.p));
    text_puts(&t, ",\"result\":");
    text_put(&t, result, n);
    text_puts(&t, "}\n");
    if (!t.failed) std_write(t.p, t.n);
    text_free(&t);
}
static void refuse(Span id, int code, const char *message) {
    Text t = {0};
    text_puts(&t, "{\"jsonrpc\":\"2.0\",\"id\":");
    if (id.p) text_put(&t, id.p, (size_t)(id.end - id.p));
    else text_puts(&t, "null");
    text_printf(&t, ",\"error\":{\"code\":%d,\"message\":", code);
    text_json(&t, message, strlen(message));
    text_puts(&t, "}}\n");
    if (!t.failed) std_write(t.p, t.n);
    text_free(&t);
}

static void exe_path(char *out, size_t cap) {   // forward slashes, so it needs no escape in JSON
    out[0] = 0;
#ifdef _WIN32
    wchar_t w[MAX_PATH];
    const DWORD n = GetModuleFileNameW(NULL, w, MAX_PATH);
    if (!n || n >= MAX_PATH || !WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL)) snprintf(out, cap, "Triforce.exe");
#else
    const ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    if (n <= 0) snprintf(out, cap, "Triforce");
    else out[n] = 0;
#endif
    for (char *c = out; *c; c++)
        if (*c == '\\') *c = '/';
}

static int inbox_take(char *msg, size_t cap) {   // 1: the player pressed Send to AI since the last take
    static const char req[] = "{\"id\":1,\"cmd\":\"editor\",\"op\":\"inbox\",\"deadline_ms\":1500,\"args\":{}}\n";
    char why[600];
    char *reply = game_ask(req, sizeof req - 1, 2000, why, sizeof why);
    if (!reply) return 0;
    int sent_now = 0;
    Span root, ok, result, sent, level;
    if (js_whole(reply, strlen(reply), &root) && js_get(root, "ok", &ok) && js_is(ok, 't') && js_get(root, "result", &result) &&
        js_get(result, "sent", &sent) && js_is(sent, 't')) {
        char *name = js_get(result, "level", &level) ? js_text(level) : NULL;
        snprintf(msg, cap, "The player pressed Send to AI in the level editor's Design view%s%s%s. Call request and make the "
                 "change it asks for with the existing tools, in as few calls (undo steps) as they allow. Do not reply in words.",
                 name && *name ? " (level \"" : "", name && *name ? name : "", name && *name ? "\")" : "");
        free(name);
        sent_now = 1;
    }
    free(reply);
    return sent_now;
}

int hos_watch_main(void) {
    if (!std_open()) return 1;
    for (;;) {
        char msg[600];
        if (game_closed()) return 0;
        if (inbox_take(msg, sizeof msg)) {
            const size_t n = strlen(msg);
            msg[n] = '\n';
            if (!std_write(msg, n + 1)) return 0;
        }
#ifdef _WIN32
        Sleep(1000);
#else
        struct timespec ts = {1, 0};
        nanosleep(&ts, NULL);
#endif
    }
}

static void message(const char *line, size_t len) {
    Span root, id, method_v, params;
    const Span none = {NULL, NULL};
    if (!js_whole(line, len, &root)) return refuse(none, -32700, "Parse error");
    if (!js_is(root, '{')) return refuse(none, -32600, "Invalid Request");
    const int asks = js_get(root, "id", &id) && !js_is(id, 'n');
    js_get(root, "method", &method_v);
    js_get(root, "params", &params);
    char *method = js_text(method_v);
    if (!method) {
        if (asks && !js_get(root, "result", &method_v) && !js_get(root, "error", &method_v)) refuse(id, -32600, "Invalid Request");
        return;
    }
    if (!asks) {
        free(method);
        return;
    }
    if (!strcmp(method, "initialize")) {
        static const char *const known[] = {"2025-06-18", "2025-03-26", "2024-11-05"};
        Span asked;
        const char *version = known[0];
        if (js_get(params, "protocolVersion", &asked))
            for (size_t i = 0; i < sizeof known / sizeof *known; i++)
                if (js_text_is(asked, known[i])) version = known[i];
        char exe[520];
        exe_path(exe, sizeof exe);
        char body[1600];
        const int n = snprintf(body, sizeof body,
                               "{\"protocolVersion\":\"%s\",\"capabilities\":{\"tools\":{\"listChanged\":false}},"
                               "\"serverInfo\":{\"name\":\"triforce-level-editor\",\"version\":\"1\"},"
                               "\"instructions\":\"Builds a Triforce Survivors level in the game's open level editor, live. "
                               "Call status, then guide. Then layout (Shape), dress (Dress), and models or ground (Fix). "
                               "Read the check report after each call. Call look at set stops. At the start of the session, start the "
                               "Monitor tool with its longest timeout, and again each time it expires, on the command: \\\"%s\\\" --watch-send. It prints one line each time "
                               "the player presses Send to AI in the editor's Design view: then call request and make the change it asks for.\"}", version, exe);
        answer(id, body, (size_t)n);
    } else if (!strcmp(method, "ping")) answer(id, "{}", 2);
    else if (!strcmp(method, "tools/list")) {
        Text t = {0};
        tools_json(&t);
        if (t.failed) refuse(id, -32603, "Internal error");
        else answer(id, t.p, t.n);
        text_free(&t);
    } else if (!strcmp(method, "tools/call")) {
        Text t = {0};
        tool_call(params, &t);
        if (t.failed) refuse(id, -32603, "Internal error");
        else answer(id, t.p, t.n);
        text_free(&t);
    } else refuse(id, -32601, "Method not found");
    free(method);
}

int hos_mcp_main(void) {
    if (!std_open()) return 1;
    Text in = {0};
    char buf[65536];
    for (;;) {
        if (!std_wait(1000)) {
            if (game_closed()) break;
            continue;
        }
        const long r = std_read(buf, sizeof buf);
        if (r <= 0) break;
        text_put(&in, buf, (size_t)r);
        if (in.failed) return 1;
        size_t from = 0;
        for (char *nl; (nl = (char *)memchr(in.p + from, '\n', in.n - from)) != NULL; from = (size_t)(nl - in.p) + 1) {
            size_t len = (size_t)(nl - (in.p + from));
            while (len && (in.p[from + len - 1] == '\r' || in.p[from + len - 1] == ' ')) len--;
            if (len) message(in.p + from, len);
        }
        memmove(in.p, in.p + from, in.n - from);
        in.n -= from;
    }
    text_free(&in);
    return 0;
}
