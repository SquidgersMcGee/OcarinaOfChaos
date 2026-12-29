// Driven by tests/test_hos_mcp.py: "mcp" runs host/hos_mcp.c, "serve <pipe> <picture>" a bridge with a fake editor
#include "control.h"
#include "hos_mcp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static void sleep_ms(int ms) { Sleep((DWORD)ms); }
static int64_t now_ms(void) { return (int64_t)GetTickCount64(); }
#else
#include <time.h>
static void sleep_ms(int ms) {
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}
static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
#endif

static const char *picture_path;
static int ticket;
static char answer[2000];
static int answer_ok;

static int64_t fake_frame(void) { return now_ms() / 16; }
static int fake_editor(const char *op, const char *args_json) {
    answer_ok = 1;
    if (!strcmp(op, "look")) {
        static const unsigned char png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        FILE *f = fopen(picture_path, "wb");
        if (f) fwrite(png, 1, sizeof png, f), fclose(f);
        snprintf(answer, sizeof answer, "{\"pictures\":[{\"path\":\"%s\",\"x\":0,\"z\":0},\"%s.missing\"]}", picture_path, picture_path);
    } else if (!strcmp(op, "dress")) {
        answer_ok = 0;
        snprintf(answer, sizeof answer, "{\"error\":\"no_layout\",\"message\":\"send a layout first\"}");
    } else if (!strcmp(op, "undo")) return 0;
    else snprintf(answer, sizeof answer, "{\"op\":\"%s\",\"args\":%s}", op, args_json);
    return ++ticket;
}
static int fake_editor_result(int t, char **out_json, int *ok) {
    if (t != ticket) return 0;
    *out_json = (char *)malloc(strlen(answer) + 1);
    strcpy(*out_json, answer);
    *ok = answer_ok;
    return 1;
}
static void fake_editor_cancel(int t) { (void)t; }
static HosControlGame game = {.frame = fake_frame, .version = "test", .editor = fake_editor,
                              .editor_result = fake_editor_result, .editor_cancel = fake_editor_cancel};

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "mcp")) return hos_mcp_main();
    if (argc > 3 && !strcmp(argv[1], "serve")) {
        picture_path = argv[3];
        if (!hos_control_serve(argv[2], &game)) return 3;
        if (argc > 4 && !strcmp(argv[4], "off")) hos_control_ai_link_with(0, &game);
        puts("serving");
        fflush(stdout);
        for (;;) sleep_ms(1000);
    }
    return 2;
}
