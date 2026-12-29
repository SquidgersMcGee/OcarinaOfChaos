#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hos.h"
#include "menu_sound.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

uint8_t *hos_fs_rom_file(const char *rel, uint64_t most, uint64_t *size);   // nn_fs.c
extern volatile int survivors_hub_live;   // survivors_hub.c
int survivors_level_portal_count(void);   // survivors_level_portals.c
const char *survivors_level_portal_music(int i, int *layers);
float survivors_level_portal_music_want(int i);

#define RATE 48000   // Matches MODS_MUSIC_RATE
#define FILE_MOST (32u << 20)
#define SECONDS_MOST 600
#define TUNES_MOST 8
#define RAMP (RATE / 2)   // samples for a level change from 0 to 1

typedef struct {
    float *pcm;   // interleaved stereo at RATE
    uint32_t frames, loop_start, loop_end, pos;
    float level;
} Tune;

static Tune tunes[TUNES_MOST];
static atomic_int ready[TUNES_MOST];
static atomic_int loading;

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static float *read_tune(const char *name, uint32_t *frames, uint32_t *loop_start, uint32_t *loop_end) {
    char rel[128];
    snprintf(rel, sizeof rel, "Sound/Resource/Stream/%s.bwav", name);
    uint64_t size = 0;
    uint8_t *b = hos_fs_rom_file(rel, FILE_MOST, &size);
    if (!b) return NULL;
    float *pcm = hos_menu_sound_decode_long(b, size, frames, SECONDS_MOST);
    uint32_t rate = 0, end = 0, start = 0;
    if (pcm && size >= 0x10 + 0x4c) rate = u32(b + 0x14), end = u32(b + 0x10 + 0x3c), start = u32(b + 0x10 + 0x40);
    free(b);
    if (!pcm) return NULL;
    if (end == 0xffffffffu || !rate) end = start = 0;
    else end = (uint32_t)((uint64_t)end * RATE / rate), start = (uint32_t)((uint64_t)start * RATE / rate);
    if (end > *frames) end = *frames;
    if (end <= start + RATE / 10) end = start = 0;
    *loop_start = start, *loop_end = end;
    return pcm;
}

static float peak(const float *pcm, uint32_t frames) {
    float m = 0.0f;
    for (size_t j = 0; j < (size_t)frames * 2; j++) m = fmaxf(m, fabsf(pcm[j]));
    return m;
}

static void load_one(int i) {
    int layers = 0;
    const char *name = survivors_level_portal_music(i, &layers);
    Tune t = {0};
    if (!name) return;
    if (layers <= 0) t.pcm = read_tune(name, &t.frames, &t.loop_start, &t.loop_end);
    else {
        float layer_peak = 0.0f;
        for (int k = 0; k < layers; k++) {
            char layer[96];
            snprintf(layer, sizeof layer, "%s_%d", name, k);
            uint32_t frames = 0, ls = 0, le = 0;
            float *pcm = read_tune(layer, &frames, &ls, &le);
            if (!pcm) continue;
            layer_peak = fmaxf(layer_peak, peak(pcm, frames));
            if (!t.pcm) {
                t.pcm = pcm, t.frames = frames, t.loop_start = ls, t.loop_end = le;
                continue;
            }
            const uint32_t n = frames < t.frames ? frames : t.frames;
            for (size_t j = 0; j < (size_t)n * 2; j++) t.pcm[j] += pcm[j];
            free(pcm);
        }
        const float sum_peak = t.pcm ? peak(t.pcm, t.frames) : 0.0f;
        if (sum_peak > layer_peak && sum_peak > 0.0f)
            for (size_t j = 0; j < (size_t)t.frames * 2; j++) t.pcm[j] *= layer_peak / sum_peak;
    }
    if (!t.pcm) {
        hos_log("survivors: portal music %d: %s%s not in the game's files or not a BWAV it plays: no music", i, name, layers ? "_<n>" : "");
        return;
    }
    tunes[i] = t;
    hos_log("survivors: portal music %d: %s%s, %.1f s%s", i, name, layers ? " (layers mixed)" : "", (double)t.frames / RATE, t.loop_end > t.loop_start ? ", looping" : ", from the top again at its end");
    atomic_store_explicit(&ready[i], 1, memory_order_release);
}

static DWORD WINAPI load_main(void *arg) {
    (void)arg;
    const int n = survivors_level_portal_count();
    for (int i = 0; i < n && i < TUNES_MOST; i++) load_one(i);
    return 0;
}

void survivors_portal_music_frame(float *const *channels, int nch, uint32_t frames) {
    if (nch < 1) return;
    if (survivors_hub_live && !atomic_load_explicit(&loading, memory_order_relaxed) && !atomic_exchange(&loading, 1)) {
        const HANDLE h = CreateThread(NULL, 0, load_main, NULL, 0, NULL);
        if (h) CloseHandle(h);
        else hos_log("survivors: portal music: no thread to read the tunes: no music");
    }
    const int n = survivors_level_portal_count();
    float *left = channels[0], *right = channels[nch > 1 ? 1 : 0];
    const float side = nch > 1 ? 1.0f : 0.5f, step = 1.0f / (float)RAMP;
    for (int i = 0; i < n && i < TUNES_MOST; i++) {
        if (!atomic_load_explicit(&ready[i], memory_order_acquire)) continue;
        Tune *t = &tunes[i];
        const float want = survivors_level_portal_music_want(i);
        if (want <= 0.0f && t->level <= 0.0f) continue;
        for (uint32_t s = 0; s < frames; s++) {
            t->level = t->level < want ? fminf(want, t->level + step) : fmaxf(want, t->level - step);
            if (t->level <= 0.0f) continue;
            const float g = t->level * side;
            left[s] += t->pcm[2 * (size_t)t->pos] * g;
            right[s] += t->pcm[2 * (size_t)t->pos + 1] * g;
            t->pos++;
            if (t->loop_end > t->loop_start && t->pos >= t->loop_end) t->pos = t->loop_start;
            else if (t->pos >= t->frames) t->pos = 0;
        }
    }
}
