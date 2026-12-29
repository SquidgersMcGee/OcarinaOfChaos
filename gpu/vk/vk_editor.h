#pragma once
// ((Survivors) The level editor's panels: host/survivors_editor.c lays them out each frame (boxes and text in 0..1 of the
// window), this draws them over everything, through MkwVkHost.survivors_editor (API 45). Included by vk_menu.cpp.

#include <atomic>
#include <deque>
#include "imgui_internal.h"   // (RegisterUserTexture)
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
// (a PNG reader private to this file, as vk_mods.cpp's and vk_texture.cpp's copies are to theirs)
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 4096
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../third_party/stb_image/stb_image.h"
#pragma GCC diagnostic pop

// The panel's pictures (kind 3): <pic_dir>\<name>.png, read and decoded on a thread of their own, made textures on the
// render thread a few a frame (no hitch while a list scrolls); past 320 the least lately drawn is let go and its slot
// used again. A missing file is remembered as missing (an empty box)
namespace ed_pics {
struct Pic {
    std::string name;
    int state = 0;   // 0 to read, 1 being read, 2 read (rgba), 3 a texture, 4 missing
    unsigned char* rgba = nullptr;
    int w = 0, h = 0;
    ImTextureData* t = nullptr;
    int64_t used = 0;
};
inline std::deque<Pic> pics;   // (a deque: each stays where it is; slots are used again, never removed)
inline std::mutex mu;          // (pics' names, states and pixels: the worker and the render thread)
inline std::atomic<bool> working{false};
inline std::string dir;
inline std::vector<ImTextureData*> retiring;
inline int64_t frame;
inline void work() {
    for (;;) {
        std::string name, folder;
        Pic* p = nullptr;
        {
            std::lock_guard<std::mutex> lk(mu);
            for (Pic& q : pics)
                if (q.state == 0) { p = &q; break; }
            if (!p) { working.store(false); return; }
            p->state = 1, name = p->name, folder = dir;
        }
        std::vector<char> bytes;
        std::ifstream f(folder + "/" + name + ".png", std::ios::binary);   // (UTF-8: the process's code page, the exe's manifest)
        if (f) bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        int w = 0, h = 0, n = 0;
        unsigned char* px = bytes.empty() ? nullptr : stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
        std::lock_guard<std::mutex> lk(mu);
        if (p->state != 1 || p->name != name) { if (px) stbi_image_free(px); continue; }   // (its slot was used again meanwhile)
        if (px) p->rgba = px, p->w = w, p->h = h, p->state = 2;
        else p->state = 4;
    }
}
inline void retire(ImTextureData* t) {
    if (!t) return;
    t->WantDestroyNextFrame = true;
    t->SetStatus(ImTextureStatus_WantDestroy);
    retiring.push_back(t);
}
inline void reap() {
    for (size_t i = 0; i < retiring.size();) {
        ImTextureData* t = retiring[i];
        if (t->Status != ImTextureStatus_Destroyed) { i++; continue; }
        ImGui::UnregisterUserTexture(t);
        IM_DELETE(t);
        retiring[i] = retiring.back(), retiring.pop_back();
    }
}
inline ImTextureData* get(const char* name, int* made) {
    Pic* found = nullptr;
    std::lock_guard<std::mutex> lk(mu);
    for (Pic& q : pics)
        if (q.name == name) { found = &q; break; }
    if (!found) {
        if (pics.size() < 320) found = &pics.emplace_back();
        else {   // (the least lately drawn that is not being read)
            for (Pic& q : pics)
                if (q.state != 1 && (!found || q.used < found->used)) found = &q;
            if (!found || found->used >= frame - 1) return nullptr;   // (all of them on screen now)
            retire(found->t), found->t = nullptr;
            if (found->rgba) stbi_image_free(found->rgba), found->rgba = nullptr;
        }
        found->name = name, found->state = 0;
        bool idle = false;
        if (working.compare_exchange_strong(idle, true)) std::thread(work).detach();
    }
    found->used = frame;
    if (found->state == 2 && *made < 4) {
        ImTextureData* t = IM_NEW(ImTextureData)();
        t->Create(ImTextureFormat_RGBA32, found->w, found->h);
        memcpy(t->GetPixels(), found->rgba, (size_t)found->w * found->h * 4);
        t->UseColors = true;
        ImGui::RegisterUserTexture(t);
        stbi_image_free(found->rgba), found->rgba = nullptr;
        found->t = t, found->state = 3, ++*made;
    }
    return found->state == 3 ? found->t : nullptr;
}
}   // namespace ed_pics

static MkwVkEditor survivors_editor_now;
static bool survivors_editor_on;
// called once a present by showing_now (vk_menu.cpp)
inline bool survivors_editor_take() {
    using mkwvk::host;
    MkwVkEditor& ed = survivors_editor_now;
    survivors_editor_on = host && host->version >= 45 && host->survivors_editor && host->survivors_editor(&ed);
    if (!survivors_editor_on) mkwvk::aa_brush(nullptr, 0.0f, 0.0f, 0);
    else mkwvk::aa_brush(ed.brush_radius > 0.0f ? ed.brush_at : nullptr, ed.brush_radius, ed.brush_hardness, 0x66ccff);
    return survivors_editor_on;
}

inline void draw_survivors_editor(ImDrawList* d, uint32_t w, uint32_t h, ImFont* font) {
    if (!survivors_editor_on) return;
    const MkwVkEditor& ed = survivors_editor_now;
    const int n = ed.n < 0 ? 0 : ed.n > MKWVK_EDIT_ITEMS ? MKWVK_EDIT_ITEMS : ed.n;
    ed_pics::frame++, ed_pics::reap();
    {
        char folder[sizeof ed.pic_dir + 1];
        memcpy(folder, ed.pic_dir, sizeof ed.pic_dir), folder[sizeof ed.pic_dir] = 0;
        std::lock_guard<std::mutex> lk(ed_pics::mu);
        if (ed_pics::dir != folder) {   // (another folder: what was read from the last is read again)
            ed_pics::dir = folder;
            for (ed_pics::Pic& q : ed_pics::pics)
                if (q.state == 4) q.state = 0;
        }
    }
    int made = 0, clips = 0;
    for (int i = 0; i < n; i++) {
        const MkwVkEditItem& e = ed.item[i];
        const ImVec2 a(e.x0 * (float)w, e.y0 * (float)h), b(e.x1 * (float)w, e.y1 * (float)h);
        if (e.kind == 0) d->AddRectFilled(a, b, e.color);
        else if (e.kind == 7) d->PushClipRect(a, b, true), clips++;
        else if (e.kind == 8 && clips) d->PopClipRect(), clips--;
        else if (e.kind == 9) {   // (text: the width in the window's heights)
            char t[sizeof e.text + 1];
            memcpy(t, e.text, sizeof e.text);
            t[sizeof e.text] = 0;
            const float lw = fmaxf(1.0f, strtof(t, nullptr) * (float)h);
            d->AddLine(a, b, e.color, lw);
            if (lw > 3.0f) d->AddCircleFilled(a, lw * 0.5f, e.color), d->AddCircleFilled(b, lw * 0.5f, e.color);
        }
        else if (e.kind == 10) d->AddCircle(a, e.x1 * (float)h, e.color, 0, 2.0f);
        else if (e.kind == 1) d->AddRect(a, b, e.color, 0.0f, 0, 1.5f);
        else if (e.kind == 4) d->AddLine(a, b, e.color, 3.0f);   // (the Select widget's arrows and ring)
        else if (e.kind == 5) d->AddCircleFilled(a, e.x1 * (float)h, e.color);   // (a dot at x0 y0, x1 its radius in heights)
        else if (e.kind == 3 && e.text[0]) {
            char t[sizeof e.text + 1];
            memcpy(t, e.text, sizeof e.text);
            t[sizeof e.text] = 0;
            if (ImTextureData* tex = ed_pics::get(t, &made)) d->AddImage(tex->GetTexRef(), a, b, ImVec2(0, 0), ImVec2(1, 1), e.color);
        }
        else if (e.kind == 2 && e.text[0]) {
            char t[sizeof e.text + 1];
            memcpy(t, e.text, sizeof e.text);
            t[sizeof e.text] = 0;
            d->AddText(font, b.y - a.y, a, e.color, t);
        }
        else if (e.kind == 6 && e.text[0]) {
            char t[sizeof e.text + 1];
            memcpy(t, e.text, sizeof e.text);
            t[sizeof e.text] = 0;
            const float room = b.x - a.x - 0.004f * (float)h, full = b.y - a.y;
            const float tw = font->CalcTextSizeA(full, FLT_MAX, 0.0f, t).x;
            const float size = tw > room && tw > 0.0f ? fmaxf(full * 0.45f, full * room / tw) : full;
            const float w2 = font->CalcTextSizeA(size, FLT_MAX, 0.0f, t).x;
            const ImVec2 at(w2 > room ? a.x + 0.002f * (float)h : (a.x + b.x - w2) * 0.5f, (a.y + b.y - size) * 0.5f);
            d->PushClipRect(ImVec2(a.x, a.y - full), ImVec2(b.x, b.y + full), true);
            d->AddText(font, size, at, e.color, t);
            d->PopClipRect();
        }
    }
    while (clips--) d->PopClipRect();
}
