// gui.cpp - Diff++ : raylib front end (diff view, animated edit graph and LCS table, benchmark).
// The algorithms are in diff.hpp and algorithms.hpp. The native file dialog lives in filedialog.cpp.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <cctype>
#include <new>
#include <vector>
#include "raylib.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "external/stb_truetype.h"   // from raylib's src folder: which font has a glyph, and its width
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include "diff.hpp"
#include "editor.hpp"
#include "algorithms.hpp"
#include "logo_png.h"      // 256px logo rendered from assets/diffpp.svg

std::string pickFile(const char* title);                    // filedialog.cpp
std::vector<std::string> utf8Args(int argc, char** argv);   // args.cpp

// ======================= UI scale =======================
// All layout is written in "logical" pixels. These wrappers multiply every draw call,
// mouse position and screen size by K, so the whole UI scales uniformly (default 1.5x).
static float K = 1.5f;
static Rectangle wScale(Rectangle r) { return Rectangle{r.x * K, r.y * K, r.width * K, r.height * K}; }
static void wDrawRectangle(float x, float y, float w, float h, Color c) { DrawRectangleRec(wScale(Rectangle{x, y, w, h}), c); }
static void wDrawRectangleRec(Rectangle r, Color c) { DrawRectangleRec(wScale(r), c); }
static void wDrawRectangleRounded(Rectangle r, float rn, int seg, Color c) { DrawRectangleRounded(wScale(r), rn, seg, c); }
static void wDrawLineEx(Vector2 a, Vector2 b, float t, Color c) { DrawLineEx(Vector2{a.x * K, a.y * K}, Vector2{b.x * K, b.y * K}, t * K, c); }
static void wDrawCircle(float x, float y, float r, Color c) { DrawCircle((int)(x * K), (int)(y * K), r * K, c); }
static void wDrawDot(float x, float y, float r, Color c) {             // cheap circle for small dots
    DrawCircleSector(Vector2{x * K, y * K}, r * K, 0, 360, r * K < 5 ? 8 : 24, c);
}
static void wBeginScissorMode(float x, float y, float w, float h) { BeginScissorMode((int)(x * K), (int)(y * K), (int)(w * K), (int)(h * K)); }
static Vector2 wGetMousePosition() { Vector2 v = GetMousePosition(); return Vector2{v.x / K, v.y / K}; }
static float wGetScreenWidth() { return GetScreenWidth() / K; }
static float wGetScreenHeight() { return GetScreenHeight() / K; }
#define DrawRectangle wDrawRectangle
#define DrawRectangleRec wDrawRectangleRec
#define DrawRectangleRounded wDrawRectangleRounded
#define DrawLineEx wDrawLineEx
#define DrawCircle wDrawCircle
#define BeginScissorMode wBeginScissorMode
#define GetMousePosition wGetMousePosition
#define GetScreenWidth wGetScreenWidth
#define GetScreenHeight wGetScreenHeight

// ======================= theme =======================
struct Theme {
    Color bg, bar, panel, gutter, text, dim, border, accent, onAccent, btn, btnHot,
          delBg, delFg, delHi, addBg, addFg, addHi, empty, hatch, grid, match, warn,
          moveBg, moveFg, moveHi,
          synKw, synStr, synCmt, synNum, synPre, synFn;
};
// Dark theme: every surface is a shade of #141414 (20,20,20). Accent/add/delete tints come from the icon.
static const Theme DARK_THEME{
    {20, 20, 20, 255},   {15, 15, 15, 255},   {28, 28, 28, 255},   {25, 25, 25, 255},
    {226, 226, 226, 255},{136, 136, 136, 255},{50, 50, 50, 255},   {23, 180, 127, 255},
    {8, 24, 17, 255},    {38, 38, 38, 255},   {56, 56, 56, 255},
    {56, 26, 28, 255},   {255, 140, 140, 255},{132, 40, 46, 255},
    {18, 50, 40, 255},   {120, 232, 184, 255},{22, 108, 80, 255},
    {17, 17, 17, 255},   {36, 36, 36, 255},   {40, 40, 40, 255},   {104, 104, 104, 255},
    {230, 170, 60, 255},
    {30, 34, 58, 255},   {160, 178, 255, 255},{62, 74, 140, 255},
    {190, 140, 255, 255},{240, 170, 100, 255},{110, 126, 110, 255},{110, 205, 205, 255},
    {235, 125, 115, 255},{110, 170, 255, 255}};
static const Theme LIGHT_THEME{
    {246, 248, 251, 255},{255, 255, 255, 255},{255, 255, 255, 255},{236, 240, 245, 255},
    {32, 36, 46, 255},   {110, 118, 132, 255},{216, 222, 232, 255},{18, 166, 118, 255},
    {255, 255, 255, 255},{238, 241, 246, 255},{224, 229, 238, 255},
    {250, 226, 228, 255},{170, 40, 48, 255},  {244, 168, 174, 255},
    {219, 242, 232, 255},{16, 120, 84, 255},  {150, 222, 194, 255},
    {240, 243, 247, 255},{214, 220, 230, 255},{226, 230, 238, 255},{150, 156, 172, 255},
    {200, 130, 20, 255},
    {226, 231, 252, 255},{52, 70, 170, 255},  {178, 190, 244, 255},
    {120, 60, 200, 255}, {190, 90, 20, 255},  {110, 122, 134, 255},{0, 130, 140, 255},
    {185, 60, 50, 255},  {30, 100, 200, 255}};
static const Theme* TH = &DARK_THEME;

// ======================= globals and text helpers =======================
static const float UI = 15;                       // chrome font size (logical px)
static float fs = 18;                             // code font size (zoomable)
static bool gHot = false;                         // a control is hovered -> hand cursor
static bool gResize = false;                      // over a divider -> sideways arrows
static bool gBeam = false;                        // over editable text -> I-beam cursor
static bool gBlock = false;                       // help overlay open: ignore other input
static std::string gTip;                          // tooltip of the hovered icon button
static Vector2 gTipAt{0, 0};
static const float HEAD_H = 48, TOOL_H = 44, STATUS_H = 30, PANE_H = 38;
static const int GRAPH_MAX = 1000;                // edit graph is drawn up to 1000 x 1000 lines
static const float MIN_W = 800, MIN_H = 440;      // smallest window, in logical pixels
static void applyMinSize() { SetWindowMinSize((int)(MIN_W * K), (int)(MIN_H * K)); }
static float maxScale() {                         // largest UI scale whose smallest window still fits the monitor
    const int mon = GetCurrentMonitor(), mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
    if (mw <= 0 || mh <= 0) return 3.0f;
    return std::clamp(std::floor(std::min(mw / MIN_W, mh / MIN_H) * 4) / 4, 1.0f, 3.0f);
}

// ---- fonts ----
// Text looks rough when one large glyph atlas is shrunk to the size on screen. So every size that is
// used gets its own atlas, rendered at exactly that many pixels, and glyphs sit on whole pixels.
// Each face is a chain of font files: its own file first, then Windows fonts for other scripts
// (symbols, emoji, Japanese, Chinese, Korean, Indic...). A character is drawn from the first file that
// has it. Atlases start with ASCII + Latin-1; any other character met while drawing is queued, and at the
// start of the next frame it is added and the atlases are rebuilt, so new text shows correctly one frame later.
struct FontFile {
    std::vector<unsigned char> data;              // a single font, even when the file is a collection (.ttc)
    stbtt_fontinfo info{};
    bool ok = false;
};
struct Sized {
    Font font{};
    std::unordered_map<int, int> at;              // codepoint -> glyph index (raylib's own lookup is a linear scan)
};
struct Face {
    std::vector<std::string> chain;               // font files, best first; "file.ttc#1" picks a font in a collection
    std::map<int, Sized> sizes;                   // by pixel size
    std::unordered_map<int, float> advance;       // per codepoint it can show, as a fraction of the font size
    std::unordered_map<int, int> source;          // per codepoint it can show, its file in the chain
};
static const char* FALLBACK_FONTS[] = {
    "C:/Windows/Fonts/segoeui.ttf",               // Latin, Greek, Cyrillic, Arabic (Urdu), Hebrew
    "C:/Windows/Fonts/seguisym.ttf",              // maths, arrows, symbols
    "C:/Windows/Fonts/seguiemj.ttf",              // emoji (drawn in one colour)
    "C:/Windows/Fonts/YuGothM.ttc",               // Japanese
    "C:/Windows/Fonts/msyh.ttc",                  // Chinese
    "C:/Windows/Fonts/malgun.ttf",                // Korean
    "C:/Windows/Fonts/Nirmala.ttf",               // Indic scripts
    "C:/Windows/Fonts/arial.ttf",
    "C:/Windows/Fonts/tahoma.ttf",
    "C:/Windows/Fonts/cambria.ttc#1",             // Cambria Math
    "C:/Windows/Fonts/seguihis.ttf",              // historic scripts
};
static Face gUI, gUIB, gCode;                     // chrome, chrome bold, monospace
static std::vector<int> gGlyphs;                  // every codepoint in the atlases
static std::unordered_set<int> gSeen;             // every codepoint asked for, shown or not
static std::vector<int> gPending;                 // seen but not yet added
static std::map<std::string, FontFile> gFiles;

static uint32_t be32(const std::vector<unsigned char>& d, size_t o) {
    return o + 4 <= d.size() ? (uint32_t)d[o] << 24 | (uint32_t)d[o + 1] << 16 | (uint32_t)d[o + 2] << 8 | d[o + 3] : 0;
}
// raylib reads only the first font of a file, so a font in a collection is copied out as a file of its own.
static std::vector<unsigned char> fromCollection(const std::vector<unsigned char>& raw, uint32_t index) {
    if (index >= be32(raw, 8)) return {};
    const uint32_t off = be32(raw, 12 + 4 * (size_t)index);
    const size_t tables = be32(raw, off + 4) >> 16, dirEnd = off + 12 + 16 * tables;
    if (dirEnd > raw.size()) return {};
    std::vector<unsigned char> out(raw.begin() + off, raw.begin() + dirEnd);   // header and table records
    for (size_t t = 0; t < tables; t++) {
        const size_t rec = off + 12 + 16 * t;
        const uint32_t at = be32(raw, rec + 8), len = be32(raw, rec + 12);
        if ((size_t)at + len > raw.size()) return {};
        while (out.size() % 4) out.push_back(0);
        const uint32_t now = (uint32_t)out.size();
        for (int b = 0; b < 4; b++) out[12 + 16 * t + 8 + b] = (unsigned char)(now >> (24 - 8 * b));
        out.insert(out.end(), raw.begin() + at, raw.begin() + at + len);
    }
    return out;
}
static FontFile& fontFile(const std::string& spec) {
    auto it = gFiles.find(spec);
    if (it != gFiles.end()) return it->second;
    FontFile& f = gFiles[spec];
    const size_t hash = spec.rfind('#');
    const std::string path = spec.substr(0, hash);
    int n = 0;
    if (FileExists(path.c_str())) {
        if (unsigned char* d = LoadFileData(path.c_str(), &n)) {
            f.data.assign(d, d + n);
            UnloadFileData(d);
        }
    }
    if (f.data.size() >= 12 && std::equal(f.data.begin(), f.data.begin() + 4, "ttcf"))
        f.data = fromCollection(f.data, hash == std::string::npos ? 0 : (uint32_t)std::atoi(spec.c_str() + hash + 1));
    f.ok = !f.data.empty() && stbtt_InitFont(&f.info, f.data.data(), 0);
    return f;
}
// Finds which file of each face has each codepoint, and how wide it is.
static void addGlyphs(const std::vector<int>& cps) {
    for (Face* f : {&gUI, &gUIB, &gCode}) {
        for (int cp : cps) {
            for (size_t k = 0; k < f->chain.size(); k++) {
                FontFile& file = fontFile(f->chain[k]);
                if (!file.ok || stbtt_FindGlyphIndex(&file.info, cp) <= 0) continue;
                int adv = 0;
                stbtt_GetCodepointHMetrics(&file.info, cp, &adv, nullptr);
                const float s = stbtt_ScaleForPixelHeight(&file.info, 128);    // as raylib measures, at a large size
                f->advance[cp] = adv > 0 ? ((int)(adv * s) + 0.5f) / 128 : 0;
                f->source[cp] = (int)k;
                break;
            }
        }
        for (auto& z : f->sizes) UnloadFont(z.second.font);
        f->sizes.clear();
    }
    gGlyphs.insert(gGlyphs.end(), cps.begin(), cps.end());
}
static void initFaces() {
    gUI.chain = {"C:/Windows/Fonts/segoeui.ttf"};
    gUIB.chain = {"C:/Windows/Fonts/segoeuib.ttf"};
    gCode.chain = {"C:/Windows/Fonts/consola.ttf"};
    for (Face* f : {&gUI, &gUIB, &gCode}) f->chain.insert(f->chain.end(), std::begin(FALLBACK_FONTS), std::end(FALLBACK_FONTS));
    std::vector<int> first;
    for (int c = 32; c < 127; c++) first.push_back(c);
    for (int c = 160; c < 256; c++) first.push_back(c);
    gSeen.insert(first.begin(), first.end());
    addGlyphs(first);
}
static void refreshGlyphs() {                     // call between frames: it may unload textures
    if (gPending.empty()) return;
    std::vector<int> add;
    add.swap(gPending);
    addGlyphs(add);
}
static bool invisible(int cp) {                   // joiners, direction marks, variation selectors, BOM
    return (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x2064) ||
           (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0xFEFF || (cp >= 0xE0000 && cp <= 0xE01EF);
}
static float advanceOf(const Face& f, int cp) {
    if (invisible(cp)) return 0;
    auto it = f.advance.find(cp);
    if (it != f.advance.end()) return it->second;
    if (gSeen.insert(cp).second) gPending.push_back(cp);
    it = f.advance.find('?');
    return it != f.advance.end() ? it->second : 0.5f;
}
static Sized buildSize(const Face& f, int px) {
    std::vector<std::vector<int>> byFile(f.chain.size());
    for (int cp : gGlyphs) {
        auto it = f.source.find(cp);
        if (it != f.source.end()) byFile[it->second].push_back(cp);
    }
    std::vector<GlyphInfo> glyphs;
    for (size_t k = 0; k < byFile.size(); k++) {
        if (byFile[k].empty()) continue;
        const FontFile& file = fontFile(f.chain[k]);
        int n = 0;
        GlyphInfo* g = LoadFontData(file.data.data(), (int)file.data.size(), px, byFile[k].data(), (int)byFile[k].size(), FONT_DEFAULT, &n);
        if (!g) continue;
        glyphs.insert(glyphs.end(), g, g + n);    // the glyph images now belong to `glyphs`
        MemFree(g);
    }
    Sized s;
    if (glyphs.empty()) { s.font = GetFontDefault(); return s; }   // no font files at all
    Font& font = s.font;
    font.baseSize = px;
    font.glyphPadding = 4;
    font.glyphCount = (int)glyphs.size();
    font.glyphs = (GlyphInfo*)MemAlloc((unsigned int)(glyphs.size() * sizeof(GlyphInfo)));
    std::copy(glyphs.begin(), glyphs.end(), font.glyphs);
    Image atlas = GenImageFontAtlas(font.glyphs, &font.recs, font.glyphCount, px, font.glyphPadding, 0);
    font.texture = LoadTextureFromImage(atlas);
    UnloadImage(atlas);
    for (int i = 0; i < font.glyphCount; i++) {
        UnloadImage(font.glyphs[i].image);        // only the atlas is needed for drawing
        font.glyphs[i].image = Image{};
        s.at[font.glyphs[i].value] = i;
    }
    return s;
}
static const Sized& fontAt(Face& f, int px) {
    auto it = f.sizes.find(px);
    if (it == f.sizes.end()) it = f.sizes.emplace(px, buildSize(f, px)).first;
    return it->second;
}
static void unloadFaces() {
    for (Face* f : {&gUI, &gUIB, &gCode}) {
        for (auto& z : f->sizes) if (!z.second.at.empty()) UnloadFont(z.second.font);
        f->sizes.clear();
    }
}
static void drawGlyph(const Sized& s, int cp, float x, float y, Color c) {
    if (s.at.empty()) { DrawTextCodepoint(s.font, cp, Vector2{x, y}, (float)s.font.baseSize, c); return; }
    auto it = s.at.find(cp);
    if (it == s.at.end()) it = s.at.find('?');
    if (it == s.at.end()) return;
    const Font& font = s.font;
    const GlyphInfo& g = font.glyphs[it->second];
    const Rectangle r = font.recs[it->second];
    const float pad = (float)font.glyphPadding;
    DrawTexturePro(font.texture, Rectangle{r.x - pad, r.y - pad, r.width + 2 * pad, r.height + 2 * pad},
                   Rectangle{x + g.offsetX - pad, y + g.offsetY - pad, r.width + 2 * pad, r.height + 2 * pad},
                   Vector2{0, 0}, 0, c);
}
static int pixelSize(float size) { return std::max(6, (int)std::lround(size * K)); }
static void drawRun(Face& f, const std::string& s, float x, float y, float size, Color c) {
    const int px = pixelSize(size);
    const Sized& font = fontAt(f, px);
    float X = x * K;
    const float Y = std::round(y * K);
    for (size_t i = 0; i < s.size();) {
        int n = 1;
        const int cp = GetCodepointNext(s.c_str() + i, &n);
        if (cp != ' ' && !invisible(cp)) drawGlyph(font, cp, std::round(X), Y, c);
        X += advanceOf(f, cp) * px;
        i += std::max(1, n);
    }
}
static float runWidth(const Face& f, const std::string& s, float size) {
    float w = 0;
    for (size_t i = 0; i < s.size();) {
        int n = 1;
        w += advanceOf(f, GetCodepointNext(s.c_str() + i, &n));
        i += std::max(1, n);
    }
    return w * pixelSize(size) / K;
}

static float rowH() { return std::floor(fs * 1.55f); }
static void txt(const std::string& s, float x, float y, Color c, float size = UI, bool bold = false) {
    drawRun(bold ? gUIB : gUI, s, x, y, size, c);
}
static float txtW(const std::string& s, float size = UI, bool bold = false) {
    return runWidth(bold ? gUIB : gUI, s, size);
}
static void ctxt(const std::string& s, float x, float y, Color c, float size) {
    drawRun(gCode, s, x, y, size, c);
}
static float ctxtW(const std::string& s, float size) { return runWidth(gCode, s, size); }
static std::string fitText(std::string s, float maxW, float size = UI) {
    if (txtW(s, size) <= maxW) return s;
    while (s.size() > 1 && txtW(s + "...", size) > maxW) s.pop_back();
    return s + "...";
}
static std::string fitTail(std::string s, float maxW, float size = UI) {     // keep the end of a path
    if (txtW(s, size) <= maxW) return s;
    while (s.size() > 4 && txtW("..." + s, size) > maxW) s.erase(0, 1);
    return "..." + s;
}
static bool keyP(int k) { return !gBlock && IsKeyPressed(k); }
static bool keyD(int k) { return !gBlock && IsKeyDown(k); }
static bool altDown()   { return IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT); }
static bool shiftDown() { return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT); }
static bool ctrlDown()  { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL); }

static Color mix(Color a, Color b, float t) {
    return Color{(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                 (unsigned char)(a.b + (b.b - a.b) * t), 255};
}
static Color blend(Color a, Color b, float t) { Color c = mix(a, b, t); c.a = (unsigned char)(a.a + (b.a - a.a) * t); return c; }
static float approach(float v, float target, float seconds) {       // linear step, for animations
    const float d = std::min(GetFrameTime(), 1 / 30.0f) / seconds;    // one slow frame must not skip the motion
    return v < target ? std::min(target, v + d) : std::max(target, v - d);
}
static float ease(float t) { return t * t * (3 - 2 * t); }
static Rectangle inset(Rectangle r, float d) { return Rectangle{r.x + d, r.y + d, r.width - 2 * d, r.height - 2 * d}; }
static void roundedBox(Rectangle r, float rn, Color fill, Color line) {      // 1px outline via two fills
    DrawRectangleRounded(r, rn, 8, line);
    DrawRectangleRounded(inset(r, 1), rn, 8, fill);
}

// ---- vector icons (the UI font has no icon glyphs) ----
static void drawFolder(Rectangle r, Color c) {
    DrawRectangleRounded(Rectangle{r.x + r.width * 0.10f, r.y + r.height * 0.20f, r.width * 0.34f, r.height * 0.22f}, 0.35f, 4, c);
    DrawRectangleRounded(Rectangle{r.x + r.width * 0.10f, r.y + r.height * 0.32f, r.width * 0.80f, r.height * 0.48f}, 0.18f, 6, c);
}
static void drawSun(float cx, float cy, float r, Color c) {
    DrawCircle(cx, cy, r, c);
    for (int i = 0; i < 8; i++) {
        float a = i * 3.14159265f / 4;
        DrawLineEx(Vector2{cx + std::cos(a) * r * 1.6f, cy + std::sin(a) * r * 1.6f},
                   Vector2{cx + std::cos(a) * r * 2.2f, cy + std::sin(a) * r * 2.2f}, 1.5f, c);
    }
}
static void drawMoon(float cx, float cy, float r, Color c) {                    // crescent between two arcs
    const float R = r * 1.4f, q = r * 1.2f;                                    // disc, and the disc cut out of it
    const float ox = r * 0.7f, oy = -r * 0.5f, d = std::sqrt(ox * ox + oy * oy), dir = std::atan2(oy, ox);
    const float a = std::acos((R * R + d * d - q * q) / (2 * R * d));          // half angles of the shared points
    const float b = std::acos((q * q + d * d - R * R) / (2 * q * d));
    const float pi = 3.14159265f;
    Vector2 o0{}, i0{};
    for (int k = 0; k <= 24; k++) {
        const float t = k / 24.0f, u = dir + a + (2 * pi - 2 * a) * t, v = dir + (pi - b) + 2 * b * t;
        const Vector2 o{(cx + std::cos(u) * R) * K, (cy + std::sin(u) * R) * K};
        const Vector2 in{(cx + ox + std::cos(v) * q) * K, (cy + oy + std::sin(v) * q) * K};
        if (k) { DrawTriangle(o0, i0, o, c); DrawTriangle(i0, in, o, c); }
        o0 = o; i0 = in;
    }
}
static void drawDownload(Rectangle r, Color c) {
    float x = r.x, y = r.y, w = r.width, h = r.height;
    DrawLineEx(Vector2{x + w * 0.5f, y + h * 0.10f}, Vector2{x + w * 0.5f, y + h * 0.62f}, 1.8f, c);
    DrawLineEx(Vector2{x + w * 0.28f, y + h * 0.42f}, Vector2{x + w * 0.5f, y + h * 0.64f}, 1.8f, c);
    DrawLineEx(Vector2{x + w * 0.72f, y + h * 0.42f}, Vector2{x + w * 0.5f, y + h * 0.64f}, 1.8f, c);
    DrawLineEx(Vector2{x + w * 0.18f, y + h * 0.88f}, Vector2{x + w * 0.82f, y + h * 0.88f}, 1.8f, c);
}
static void drawSidePanel(Rectangle r, Color c) {                              // a window with its right column filled
    const float x = r.x, y = r.y + r.height * 0.12f, w = r.width, h = r.height * 0.76f, t = 1.5f;
    DrawRectangle(x, y, w, t, c); DrawRectangle(x, y + h - t, w, t, c);
    DrawRectangle(x, y, t, h, c); DrawRectangle(x + w - t, y, t, h, c);
    DrawRectangle(x + w * 0.60f, y, w * 0.40f, h, c);
}
// Button icons, laid out on a 24 x 24 grid like the Lucide SVG set.
static Vector2 iconPt(Rectangle r, float u, float v) { return Vector2{r.x + r.width * u / 24, r.y + r.height * v / 24}; }
static void iconPath(Rectangle r, const std::vector<Vector2>& pts, Color c) {   // a stroke with round joints and ends
    const float t = 1.7f;
    for (size_t i = 0; i < pts.size(); i++) {
        const Vector2 a = iconPt(r, pts[i].x, pts[i].y);
        wDrawDot(a.x, a.y, t / 2, c);
        if (i) DrawLineEx(iconPt(r, pts[i - 1].x, pts[i - 1].y), a, t, c);
    }
}
static void iconTri(Rectangle r, Vector2 a, Vector2 b, Vector2 d, Color c) {    // counter-clockwise; DrawTriangle has no scaling wrapper
    auto P = [&](Vector2 v) { const Vector2 q = iconPt(r, v.x, v.y); return Vector2{q.x * K, q.y * K}; };
    DrawTriangle(P(a), P(b), P(d), c);
}
static std::vector<Vector2> iconArc(float from, float to) {                     // radius 9 about the centre, in degrees
    std::vector<Vector2> pts;
    for (int i = 0; i <= 28; i++) {
        const float a = (from + (to - from) * i / 28) * 3.14159265f / 180;
        pts.push_back(Vector2{12 + 9 * std::cos(a), 12 + 9 * std::sin(a)});
    }
    return pts;
}
static void drawBack(Rectangle r, Color c) {
    iconTri(r, {20, 4}, {9, 12}, {20, 20}, c);
    iconPath(r, {{5, 5}, {5, 19}}, c);
}
static void drawStep(Rectangle r, Color c) {
    iconTri(r, {4, 4}, {4, 20}, {15, 12}, c);
    iconPath(r, {{19, 5}, {19, 19}}, c);
}
static void drawPlay(Rectangle r, Color c) { iconTri(r, {6, 3}, {6, 21}, {21, 12}, c); }
static void drawPause(Rectangle r, Color c) {
    for (float u : {5.0f, 14.0f}) {
        const Vector2 a = iconPt(r, u, 4);
        DrawRectangleRounded(Rectangle{a.x, a.y, r.width * 5 / 24, r.height * 16 / 24}, 0.3f, 4, c);
    }
}
static void drawReset(Rectangle r, Color c) {                                   // counter-clockwise arrow
    std::vector<Vector2> arc = iconArc(180, -137);
    arc.push_back(Vector2{3, 8});
    iconPath(r, arc, c);
    iconPath(r, {{3, 3}, {3, 8}, {8, 8}}, c);
}
static void drawEnd(Rectangle r, Color c) {                                     // two triangles, unlike Step
    iconTri(r, {2, 5}, {2, 19}, {10, 12}, c);
    iconTri(r, {10, 5}, {10, 19}, {18, 12}, c);
    iconPath(r, {{21, 5}, {21, 19}}, c);
}
static void drawSwap(Rectangle r, Color c) {
    iconPath(r, {{8, 3}, {4, 7}, {8, 11}}, c);
    iconPath(r, {{4, 7}, {20, 7}}, c);
    iconPath(r, {{16, 13}, {20, 17}, {16, 21}}, c);
    iconPath(r, {{20, 17}, {4, 17}}, c);
}
static void drawReload(Rectangle r, Color c) {                                  // two clockwise arrows, unlike Reset
    std::vector<Vector2> top = iconArc(180, 317), bottom = iconArc(0, 137);
    top.push_back(Vector2{21, 8});
    bottom.push_back(Vector2{3, 16});
    iconPath(r, top, c);
    iconPath(r, {{21, 3}, {21, 8}, {16, 8}}, c);
    iconPath(r, bottom, c);
    iconPath(r, {{8, 16}, {3, 16}, {3, 21}}, c);
}
static void drawRunAgain(Rectangle r, Color c) {                                // clockwise arrow around a play triangle
    std::vector<Vector2> arc = iconArc(0, 317);                                 // the mirror image of Reset
    arc.push_back(Vector2{21, 8});
    iconPath(r, arc, c);
    iconPath(r, {{21, 3}, {21, 8}, {16, 8}}, c);
    iconTri(r, {9.5f, 8}, {9.5f, 16}, {16, 12}, c);
}
static void drawHourglass(Rectangle r, Color c) {                               // busy
    iconPath(r, {{5, 2.5f}, {19, 2.5f}}, c);
    iconPath(r, {{5, 21.5f}, {19, 21.5f}}, c);
    iconPath(r, {{7, 2.5f}, {7, 7}, {17, 17}, {17, 21.5f}}, c);
    iconPath(r, {{17, 2.5f}, {17, 7}, {7, 17}, {7, 21.5f}}, c);
}
static void drawSave(Rectangle r, Color c) {                                    // floppy disk
    iconPath(r, {{4, 3}, {16, 3}, {21, 8}, {21, 20}, {20, 21}, {4, 21}, {3, 20}, {3, 4}, {4, 3}}, c);
    iconPath(r, {{7, 21}, {7, 13}, {17, 13}, {17, 21}}, c);
    iconPath(r, {{7, 3}, {7, 8}, {15, 8}}, c);
}
static Texture2D gLogo;                                                       // loaded from the embedded PNG
static void drawLogo(Rectangle r) {
    DrawTexturePro(gLogo, Rectangle{0, 0, (float)gLogo.width, (float)gLogo.height}, wScale(r),
                   Vector2{0, 0}, 0, Color{255, 255, 255, 255});
}

// ---- controls ----
static bool hovered(Rectangle r, bool enabled = true) {
    bool hot = enabled && !gBlock && CheckCollisionPointRec(GetMousePosition(), r);
    if (hot) gHot = true;
    return hot;
}
static bool button(Rectangle r, const std::string& label, bool active = false, bool enabled = true) {
    bool hot = hovered(r, enabled);
    Color bg = active ? TH->accent : (hot ? TH->btnHot : TH->btn);
    roundedBox(r, 0.25f, bg, active ? bg : TH->border);
    Color fg = active ? TH->onAccent : (enabled ? TH->text : TH->dim);
    txt(label, r.x + (r.width - txtW(label)) / 2, r.y + (r.height - UI) / 2, fg);
    return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
static bool iconButton(Rectangle r, void (*icon)(Rectangle, Color), const char* tip) {
    bool hot = hovered(r);
    if (hot) { gTip = tip; gTipAt = GetMousePosition(); roundedBox(r, 0.25f, TH->btnHot, TH->border); }
    icon(inset(r, r.width * 0.15f), hot ? TH->text : TH->dim);
    return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
// Like button, with an icon instead of words; the name shows on hover, also while it is disabled.
static const float ICON_BTN_W = 40;
static bool iconBtn(Rectangle r, void (*icon)(Rectangle, Color), const char* tip, bool active = false, bool enabled = true) {
    const bool hot = hovered(r, enabled);
    const Color bg = active ? TH->accent : (hot ? TH->btnHot : TH->btn);
    roundedBox(r, 0.25f, bg, active ? bg : TH->border);
    const Color fg = active ? TH->onAccent : !enabled ? TH->dim : TH == &DARK_THEME ? WHITE : TH->text;
    icon(Rectangle{r.x + (r.width - 18) / 2, r.y + (r.height - 18) / 2, 18, 18}, fg);
    if (!gBlock && CheckCollisionPointRec(GetMousePosition(), r)) { gTip = tip; gTipAt = GetMousePosition(); }
    return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
static float checkboxW(const std::string& label) { return 16 + 8 + txtW(label); }
static bool checkbox(float x, float y, const std::string& label, bool v, bool enabled = true) {
    Rectangle hit{x - 4, y - 6, checkboxW(label) + 8, 28};
    bool hot = hovered(hit, enabled);
    Rectangle box{x, y, 16, 16};
    roundedBox(box, 0.25f, v ? TH->accent : (hot ? TH->btnHot : TH->btn), v ? TH->accent : TH->border);
    if (v) {
        DrawLineEx(Vector2{x + 3.5f, y + 8.5f}, Vector2{x + 6.5f, y + 11.5f}, 2, TH->onAccent);
        DrawLineEx(Vector2{x + 6.5f, y + 11.5f}, Vector2{x + 12.5f, y + 4.5f}, 2, TH->onAccent);
    }
    txt(label, x + 24, y + (16 - UI) / 2 - 1, enabled ? TH->text : TH->dim);
    return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

// A row of choices in one box. Returns the clicked one, or -1.
static float segmentedW(const std::vector<std::string>& labels, float pad) {
    float w = 8;
    for (auto& l : labels) w += txtW(l, UI, true) + 2 * pad;
    return w;
}
static int segmented(float x, float y, const std::vector<std::string>& labels, int current, float pad = 16) {
    roundedBox(Rectangle{x, y, segmentedW(labels, pad), 34}, 0.3f, TH->btn, TH->border);
    int clicked = -1;
    x += 4;
    for (int i = 0; i < (int)labels.size(); i++) {
        const float w = txtW(labels[i], UI, true) + 2 * pad;
        const Rectangle r{x, y + 4, w, 26};
        const bool on = i == current, hot = hovered(r);
        if (on) roundedBox(r, 0.3f, TH->accent, TH->accent);
        txt(labels[i], x + pad, r.y + (26 - UI) / 2, on ? TH->onAccent : (hot ? TH->text : TH->dim), UI, true);
        if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
        x += w;
    }
    return clicked;
}

// Icons for the algorithm switch.
static void drawMyersIcon(Rectangle r, Color c, Color) {                      // a path through the edit graph: right, diagonal, down, diagonal
    const float x = r.x, y = r.y, w = r.width, h = r.height;
    const Vector2 pt[] = {{x + w * 0.10f, y + h * 0.12f}, {x + w * 0.38f, y + h * 0.12f}, {x + w * 0.62f, y + h * 0.40f},
                          {x + w * 0.62f, y + h * 0.62f}, {x + w * 0.90f, y + h * 0.90f}};
    for (int i = 0; i + 1 < 5; i++) DrawLineEx(pt[i], pt[i + 1], 1.8f, c);
    wDrawDot(pt[0].x, pt[0].y, 2.4f, c);
    wDrawDot(pt[4].x, pt[4].y, 2.4f, c);
}
static void drawPatienceIcon(Rectangle r, Color c, Color bg) {               // a small stack of cards
    const float w = r.width * 0.56f, h = r.height * 0.74f;
    roundedBox(Rectangle{r.x + r.width * 0.06f, r.y + r.height * 0.06f, w, h}, 0.25f, bg, c);
    roundedBox(Rectangle{r.x + r.width * 0.22f, r.y + r.height * 0.14f, w, h}, 0.25f, bg, c);
    roundedBox(Rectangle{r.x + r.width * 0.38f, r.y + r.height * 0.22f, w, h}, 0.25f, bg, c);
}
// Like segmented, with icons instead of words; each one shows its name on hover.
using SegIcon = void (*)(Rectangle, Color, Color);
static const float ICON_SEG_W = 44;
static float iconSegmentedW(int n) { return 8 + n * ICON_SEG_W; }
static int iconSegmented(float x, float y, const std::vector<SegIcon>& icons, const std::vector<const char*>& tips, int current) {
    roundedBox(Rectangle{x, y, iconSegmentedW((int)icons.size()), 34}, 0.3f, TH->btn, TH->border);
    int clicked = -1;
    x += 4;
    for (int i = 0; i < (int)icons.size(); i++) {
        const Rectangle r{x, y + 4, ICON_SEG_W, 26};
        const bool on = i == current, hot = hovered(r);
        if (on) roundedBox(r, 0.3f, TH->accent, TH->accent);
        const Color fg = on ? TH->onAccent : (hot ? TH->text : TH->dim);
        icons[i](Rectangle{r.x + (ICON_SEG_W - 18) / 2, r.y + 4, 18, 18}, fg, on ? TH->accent : TH->btn);
        if (hot) { gTip = tips[i]; gTipAt = GetMousePosition(); }
        if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
        x += ICON_SEG_W;
    }
    return clicked;
}

// ---- animation controls, shared by the edit graph and the LCS table ----
struct Playback {
    int shown = 0;                                      // steps done so far
    bool playing = false;
    double acc = 0;
    float speed = 30;                                   // steps per second
};
static const float CTRL_H = 48, SCRUB_H = 26, STRIP_H = CTRL_H + SCRUB_H, BTN_H = 30;
// Draws the strip (buttons, speed, timeline) and advances the animation. rightW is kept free for
// other buttons, scrubRight beside the timeline; maxExp is the top speed as a power of ten; ticks are marks on the timeline.
static void playStrip(Playback& p, int total, Rectangle area, float rightW, float maxExp, const char* unit, const std::vector<int>& ticks, float scrubRight = 0) {
    const Vector2 mp = GetMousePosition();
    const float bh = BTN_H, bw = ICON_BTN_W;
    DrawRectangle(area.x, area.y, area.width, STRIP_H, TH->bar);
    DrawRectangle(area.x, area.y + STRIP_H - 1, area.width, 1, TH->border);
    const int big = shiftDown() ? 25 : 1;
    float x = area.x + 14, y = area.y + (CTRL_H - bh) / 2;
    if (iconBtn(Rectangle{x, y, bw, bh}, drawBack, "Back (Left arrow)", false, p.shown > 0) || keyP(KEY_LEFT)) {
        p.playing = false; p.shown = std::clamp(p.shown - big, 0, total);
    }
    x += bw + 6;
    if (iconBtn(Rectangle{x, y, bw, bh}, drawStep, "Step (Right arrow)", false, p.shown < total) || keyP(KEY_RIGHT)) {
        p.playing = false; p.shown = std::clamp(p.shown + big, 0, total);
    }
    x += bw + 6;
    if (iconBtn(Rectangle{x, y, bw, bh}, p.playing ? drawPause : drawPlay, p.playing ? "Pause (Space)" : "Play (Space)", p.playing) || keyP(KEY_SPACE)) {
        if (p.shown >= total) p.shown = 0;
        p.playing = !p.playing;
    }
    x += bw + 6;
    if (iconBtn(Rectangle{x, y, bw, bh}, drawReset, "Reset (R)") || keyP(KEY_R)) { p.shown = 0; p.playing = false; p.acc = 0; }
    x += bw + 6;
    if (iconBtn(Rectangle{x, y, bw, bh}, drawEnd, "Go to end")) { p.shown = total; p.playing = false; }
    x += bw + 14;

    const float space = area.x + area.width - rightW - 12 - x;       // what is left for the speed slider
    const bool speedLabel = space >= 46 + 60, speedValue = space >= 46 + 100 + 14 + 84;
    if (speedLabel) { txt("Speed", x, y + (bh - UI) / 2, TH->dim); x += 46; }
    const float sliderW = std::clamp(space - (speedLabel ? 46 : 0) - (speedValue ? 98 : 0), 40.0f, 100.0f);
    Rectangle tr{x, y + (bh - 14) / 2, sliderW, 14};
    static bool dragSpeed = false, dragSc = false;                   // only one strip is on screen at a time
    if (!gBlock && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(mp, Rectangle{tr.x - 8, tr.y - 8, tr.width + 16, tr.height + 16})) dragSpeed = true;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragSpeed = false;
    if (dragSpeed) p.speed = std::pow(10.0f, std::clamp((mp.x - tr.x) / tr.width, 0.0f, 1.0f) * maxExp);
    float t = std::clamp(std::log10(std::max(1.0f, p.speed)) / maxExp, 0.0f, 1.0f);
    DrawRectangleRounded(tr, 0.5f, 4, TH->btn);
    DrawRectangleRounded(Rectangle{tr.x, tr.y, std::max(tr.height, tr.width * t), tr.height}, 0.5f, 4, TH->accent);
    DrawCircle(tr.x + tr.width * t, tr.y + tr.height / 2, 8, TH->text);
    char buf[64];
    snprintf(buf, sizeof buf, "%.0f %s", p.speed, unit);
    if (speedValue) txt(buf, tr.x + tr.width + 14, y + (bh - UI) / 2, TH->text);
    else if (!gBlock && (dragSpeed || CheckCollisionPointRec(mp, tr))) { gTip = std::string("Speed: ") + buf; gTipAt = mp; }

    // timeline
    Rectangle sc{area.x + 14, area.y + CTRL_H + (SCRUB_H - 10) / 2 - 2, area.width - 28 - scrubRight, 10};
    if (!gBlock && total > 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(mp, Rectangle{sc.x - 4, sc.y - 8, sc.width + 8, sc.height + 16})) dragSc = true;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragSc = false;
    if (dragSc) {
        p.shown = (int)std::lround(std::clamp((mp.x - sc.x) / sc.width, 0.0f, 1.0f) * (double)total);
        p.playing = false;
    }
    if (p.playing) {
        p.acc += GetFrameTime() * p.speed;
        const int steps = (int)std::min(p.acc, (double)(total - p.shown));
        p.shown += steps; p.acc -= steps;
        if (p.shown >= total) p.playing = false;
    }
    DrawRectangleRounded(sc, 0.5f, 4, TH->btn);
    if (total > 0) {
        DrawRectangleRounded(Rectangle{sc.x, sc.y, std::max(sc.height, sc.width * p.shown / total), sc.height}, 0.5f, 4, TH->accent);
        if (ticks.size() < (size_t)(sc.width / 4))
            for (int at : ticks) DrawRectangle(sc.x + sc.width * at / total, sc.y, 1, sc.height, Fade(TH->text, 0.35f));
    }
}

// ======================= state =======================
struct ViewRow { int a, b; bool changed; bool gap; int src; };   // gap: unchanged lines are hidden just above; src: index in rows
struct Hit { int row, side, line, col, len; };          // a search result: index in rows, 0 = Old / 1 = New, columns on screen
struct BenchRow { int lines, edits, D; double ms[3]; };  // Myers, patience, LCS
struct Bench {
    std::vector<BenchRow> rows[2];                      // by file size, by number of edits
    int which = 0;                                      // the experiment on screen
    int running = -1, step = 0;                         // experiment being measured, and its next measurement
    bool logScale = false;
    bool hidden[3] = {false, false, false};             // lines switched off in the legend
    std::vector<int> a, b;                              // current input
};
struct Block { int start, len, kind; };                 // kind 0 delete-only, 1 insert-only, 2 mixed
static const int CONTEXT = 3;                           // unchanged lines kept around a change when hiding the rest
enum class Act { None, OpenNew, Swap, Reload, Drop, Quit };   // things that would throw away unsaved edits

struct App {
    std::string pathA, pathB;                           // A = Old, B = New
    diff::TextFile fa, fb;
    std::vector<std::string> dispA, dispB;
    std::vector<uint8_t> cmtA, cmtB;                    // 1 = line starts inside a /* */ comment
    int langA = 0, langB = 0;
    diff::Interned ids;
    diff::Result res;                                   // the script on screen
    diff::Result search;                                // Myers with its explored points, for the edit graph
    int algo = 0;                                       // 0 Myers, 1 patience
    std::vector<diff::Move> moves;
    std::vector<int> moveA, moveB;                      // index into moves per line, -1 = not moved
    std::map<std::pair<int, int>, diff::WordDiff> words; // changed words of the rows drawn so far
    std::vector<ViewRow> rows, view;
    std::vector<Block> blocks;
    std::vector<int> rowOfB;                            // view row of each New line, -1 when hidden
    std::vector<std::pair<int, int>> matches;           // edit-graph cells where A[x] == B[y]
    std::vector<int> roundStart;                        // first recorded point of each Myers round
    bool loaded = false, graphOk = false, help = false, guide = false, ignoreWS = false, hideSame = false;
    float panelT = 0, panelHold = 0;                    // graph side panel: 0 hidden .. 1 open, and seconds left to stay
    bool panelPinned = false;
    int cur = -2;                                       // current change (index into blocks), -1 none, -2 not set yet
    int generation = 0;                                 // counts loads, so cached graph textures know when to refresh
    std::string eolA, eolB;                             // shown only when the two files' line endings differ
    double myersMs = -1, patienceMs = -1, dpMs = -1;    // -1 = not run
    int myersD = -1, patienceD = -1, dpD = -1, addCount = 0, delCount = 0, trimPre = 0, trimSuf = 0;
    size_t maxLen = 0;
    int pairs = 0;
    Playback play;
    // LCS table view
    diff::LcsTable table;
    std::vector<diff::Edit> tablePath;
    int tableGen = -1, tableSeen = -1;                  // generation it was built for; step the view last followed
    Playback fill;
    float tabX = 0, tabY = 0, cell = 0;                 // cell: height of a cell, 0 = normal size
    float codeW = 0, codeX = 0;                         // code panel: width (0 = automatic), sideways scroll
    int codeCols = 0;                                   // length of the longest Old line
    bool tabFollow = true;
    Bench bench;
    // find
    bool finding = false, findFocus = false, findAll = false, findCase = false, findGo = false;   // findAll: text is selected
    std::string findText;
    std::vector<Hit> hits;
    int findCur = -1;
    int jumpSide = -1, jumpLine = 0;                    // go to the other end of a moved block
    int tab = 0, nextSlot = 0, pendingOpen = -1;
    float scroll = 0, hscroll = 0;
    float zoom = 1, panX = 0, panY = 0;                 // edit-graph view (zoom 1 = fit)
    bool follow = false;
    // editing the New file
    diff::Editor ed;
    bool editing = false, dragSel = false;
    int viewCaret = -1;                                 // caret line the view was built for
    double diffCost = 0, diffAt = 0, blinkFrom = 0;     // seconds the last diff took; when a delayed one is due (0 = none)
    std::filesystem::file_time_type savedTime{};        // New file's time stamp when it was read or saved
    bool overwrite = false;                             // Save was pressed once for a file changed on disk
    Act confirm = Act::None;                            // question on screen: save the edits first?
    double confirmAt = 0;
    std::string dropA, dropB;
    bool quit = false;
    std::string toast;
    double toastUntil = 0;
};
static void showToast(App& s, const std::string& m) { s.toast = m; s.toastUntil = GetTime() + 3.0; }

// ======================= syntax colouring =======================
enum { SK_KW = 1, SK_STR, SK_CMT, SK_NUM, SK_PRE, SK_FN };
struct Span { int start, len; uint8_t kind; };

static int langOf(const std::string& path) {
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) return 0;
    std::string e;
    for (size_t i = dot + 1; i < path.size(); i++) e += (char)std::tolower((unsigned char)path[i]);
    static const char* c[] = {"c", "cc", "cpp", "cxx", "h", "hpp", "hxx", "java", "js", "ts", "cs", "go", "rs", "kt", "swift", "php"};
    for (auto* x : c) if (e == x) return 1;
    if (e == "py") return 2;
    return 0;
}
static bool isKeyword(const std::string& w, int lang) {
    static const std::unordered_set<std::string> kc = {
        "if","else","for","while","do","switch","case","default","break","continue","return","goto","typedef",
        "struct","class","enum","union","namespace","using","template","typename","const","static","inline",
        "virtual","override","final","public","private","protected","new","delete","this","nullptr","true","false",
        "void","int","char","short","long","float","double","unsigned","signed","bool","auto","sizeof","try",
        "catch","throw","noexcept","constexpr","explicit","operator","friend","extern","volatile","register",
        "function","var","let","import","export","from","async","await","null","undefined","fn","mut","pub",
        "impl","trait","match","interface","extends","implements","package","string","size_t"};
    static const std::unordered_set<std::string> kp = {
        "def","class","return","if","elif","else","for","while","in","not","and","or","is","import","from","as",
        "with","try","except","finally","raise","pass","break","continue","lambda","yield","None","True","False",
        "self","global","nonlocal","assert","del","async","await"};
    return lang == 2 ? kp.count(w) > 0 : kc.count(w) > 0;
}
static void commentStates(const std::vector<std::string>& L, int lang, std::vector<uint8_t>& st) {
    st.assign(L.size(), 0);
    if (lang != 1) return;
    bool in = false;
    for (size_t i = 0; i < L.size(); i++) {
        st[i] = in;
        const std::string& s = L[i];
        size_t j = 0, n = s.size();
        while (j < n) {
            if (in) { size_t e = s.find("*/", j); if (e == std::string::npos) break; in = false; j = e + 2; }
            else if (s[j] == '/' && j + 1 < n && s[j + 1] == '/') break;
            else if (s[j] == '/' && j + 1 < n && s[j + 1] == '*') { in = true; j += 2; }
            else if (s[j] == '"' || s[j] == '\'') {
                char q = s[j++];
                while (j < n && s[j] != q) { if (s[j] == '\\') j++; j++; }
                j++;
            } else j++;
        }
    }
}
static void tokenize(const std::string& s, int lang, bool inBlock, std::vector<Span>& out) {
    out.clear();
    if (lang == 0 || s.size() > 2000) return;
    const size_t n = s.size();
    size_t i = 0;
    auto push = [&](size_t a, size_t b, uint8_t k) { if (b > a) out.push_back({(int)a, (int)(b - a), k}); };
    if (lang == 1 && inBlock) {
        size_t e = s.find("*/");
        if (e == std::string::npos) { push(0, n, SK_CMT); return; }
        push(0, e + 2, SK_CMT);
        i = e + 2;
    }
    bool first = true, afterDef = false;
    while (i < n) {
        unsigned char c = (unsigned char)s[i];
        if (c == ' ' || c == '\t') { i++; continue; }
        bool atStart = first; first = false;
        if (lang == 1 && c == '/' && i + 1 < n && s[i + 1] == '/') { push(i, n, SK_CMT); return; }
        if (lang == 1 && c == '/' && i + 1 < n && s[i + 1] == '*') {
            size_t e = s.find("*/", i + 2);
            if (e == std::string::npos) { push(i, n, SK_CMT); return; }
            push(i, e + 2, SK_CMT); i = e + 2; continue;
        }
        if (lang == 2 && c == '#') { push(i, n, SK_CMT); return; }
        if (lang == 1 && c == '#' && atStart) {
            size_t w0 = i + 1;
            while (w0 < n && (s[w0] == ' ' || s[w0] == '\t')) w0++;
            size_t w1 = w0;
            while (w1 < n && std::isalpha((unsigned char)s[w1])) w1++;
            push(i, w1, SK_PRE);
            i = w1;
            if (s.compare(w0, w1 - w0, "include") == 0) {
                size_t k = i;
                while (k < n && s[k] == ' ') k++;
                if (k < n && s[k] == '<') {
                    size_t e = s.find('>', k);
                    if (e != std::string::npos) { push(k, e + 1, SK_STR); i = e + 1; }
                }
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            size_t j = i + 1;
            while (j < n && (unsigned char)s[j] != c) { if (s[j] == '\\') j++; j++; }
            j = std::min(n, j + 1);
            push(i, j, SK_STR); i = j; continue;
        }
        if (std::isdigit(c)) {
            size_t j = i;
            while (j < n && (std::isalnum((unsigned char)s[j]) || s[j] == '.' || s[j] == '_')) j++;
            push(i, j, SK_NUM); i = j; continue;
        }
        if (std::isalpha(c) || c == '_') {
            size_t j = i;
            while (j < n && (std::isalnum((unsigned char)s[j]) || s[j] == '_')) j++;
            std::string w = s.substr(i, j - i);
            if (afterDef) push(i, j, SK_FN);
            else if (isKeyword(w, lang)) push(i, j, SK_KW);
            else {
                size_t k = j;
                while (k < n && s[k] == ' ') k++;
                if (k < n && s[k] == '(') push(i, j, SK_FN);
            }
            afterDef = (lang == 2 && (w == "def" || w == "class"));
            i = j; continue;
        }
        i++;
    }
}
static int utf8cols(const std::string& s, size_t bytes) {
    int c = 0;
    for (size_t i = 0; i < bytes && i < s.size(); i++) if (((unsigned char)s[i] & 0xC0) != 0x80) c++;
    return c;
}
static Color synColor(uint8_t k) {
    switch (k) {
        case SK_KW: return TH->synKw;   case SK_STR: return TH->synStr; case SK_CMT: return TH->synCmt;
        case SK_NUM: return TH->synNum; case SK_PRE: return TH->synPre; case SK_FN: return TH->synFn;
        default: return TH->text;
    }
}
static void drawCode(const std::string& line, int lang, bool inBlock, float tx, float ty, float charW) {
    static std::vector<Span> spans;
    tokenize(line, lang, inBlock, spans);
    size_t pos = 0;
    int col = 0;
    auto seg = [&](size_t a, size_t b, Color c) {
        if (b <= a) return;
        std::string t = line.substr(a, b - a);
        ctxt(t, tx + col * charW, ty, c, fs);
        col += utf8cols(t, t.size());
    };
    for (auto& sp : spans) {
        seg(pos, (size_t)sp.start, TH->text);
        seg((size_t)sp.start, (size_t)(sp.start + sp.len), synColor(sp.kind));
        pos = (size_t)(sp.start + sp.len);
    }
    seg(pos, line.size(), TH->text);
}

// ======================= loading and view building =======================
static std::string forDisplay(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '\t') o += "    ";
        else if (c >= 32) o += (char)c;
    }
    return o;
}
static std::string normWs(const std::string& s) {      // "ignore whitespace": collapse runs, trim ends
    std::string o;
    bool sp = false;
    for (char ch : s) {
        if (ch == ' ' || ch == '\t') { sp = true; continue; }
        if (sp && !o.empty()) o += ' ';
        sp = false;
        o += ch;
    }
    return o;
}

static void buildRows(App& s) {
    s.rows.clear();
    const auto& sc = s.res.script;
    size_t i = 0;
    while (i < sc.size()) {
        if (sc[i].op == diff::Op::Keep) { s.rows.push_back({sc[i].a, sc[i].b, false, false, (int)s.rows.size()}); i++; continue; }
        std::vector<int> dels, ins;      // pair a run of deletes with the inserts that follow
        while (i < sc.size() && sc[i].op != diff::Op::Keep) {
            if (sc[i].op == diff::Op::Delete) dels.push_back(sc[i].a); else ins.push_back(sc[i].b);
            i++;
        }
        for (size_t k = 0; k < std::max(dels.size(), ins.size()); k++)
            s.rows.push_back({k < dels.size() ? dels[k] : -1, k < ins.size() ? ins[k] : -1, true, false, (int)s.rows.size()});
    }
}

// ---- find ----
static void computeHits(App& s) {
    s.hits.clear();
    if (s.finding && !s.findText.empty()) {
        const diff::Kmp kmp(s.findText, s.findCase);
        const int len = utf8cols(s.findText, s.findText.size());
        for (auto& R : s.rows)
            for (int side = 0; side < 2; side++) {
                const int line = side == 0 ? R.a : R.b;
                if (line < 0) continue;
                const std::string& text = side == 0 ? s.dispA[line] : s.dispB[line];
                int col = 0, seen = 0;                  // columns up to byte `seen`
                kmp.search(text, [&](int at) {
                    for (; seen < at; seen++) col += ((unsigned char)text[seen] & 0xC0) != 0x80;
                    s.hits.push_back({R.src, side, line, col, len});
                });
            }
    }
    s.findCur = s.hits.empty() ? -1 : std::clamp(s.findCur, 0, (int)s.hits.size() - 1);
}
static int viewRowOf(const App& s, int src) {           // first view row at or after a row
    return (int)(std::lower_bound(s.view.begin(), s.view.end(), src, [](const ViewRow& v, int x) { return v.src < x; }) - s.view.begin());
}

// view = every row, or only the changes with a few lines around them (and around the caret and the search result)
static void buildView(App& s) {
    s.cur = -2;
    s.view.clear(); s.blocks.clear();
    const int n = (int)s.rows.size();
    const int caretLine = s.editing ? s.ed.caret.line : -1;
    const int found = s.finding && s.findCur >= 0 ? s.hits[s.findCur].row : -1;
    s.viewCaret = caretLine;
    if (!s.hideSame) s.view = s.rows;
    else {
        int shownTo = 0;                                                       // rows before this one are settled
        auto show = [&](int lo, int hi) {
            lo = std::max(lo, shownTo); hi = std::min(hi, n);
            for (int i = lo; i < hi; i++) {
                s.view.push_back(s.rows[i]);
                s.view.back().gap = i == lo && lo > shownTo && s.view.size() > 1;
            }
            shownTo = std::max(shownTo, hi);
        };
        for (int i = 0; i < n; i++)
            if (s.rows[i].changed || i == found || (caretLine >= 0 && s.rows[i].b == caretLine)) show(i - CONTEXT, i + 1 + CONTEXT);
    }
    s.rowOfB.assign(s.fb.lines.size(), -1);
    for (size_t i = 0; i < s.view.size(); i++) if (s.view[i].b >= 0) s.rowOfB[s.view[i].b] = (int)i;
    for (size_t k = 0; k < s.view.size();) {
        if (!s.view[k].changed) { k++; continue; }
        size_t e = k;
        bool del = false, add = false;
        while (e < s.view.size() && s.view[e].changed && (e == k || !s.view[e].gap)) {
            if (s.view[e].a >= 0) del = true;
            if (s.view[e].b >= 0) add = true;
            e++;
        }
        s.blocks.push_back({(int)k, (int)(e - k), del && add ? 2 : (del ? 0 : 1)});
        k = e;
    }
}

static std::string eolName(const diff::TextFile& f) {
    size_t cr = 0;
    for (char c : f.cr) cr += c != 0;
    const size_t ended = f.lines.size() - (f.finalNewline || f.lines.empty() ? 0 : 1);
    std::string n = ended == 0 ? "" : (cr == 0 ? "LF" : (cr == ended ? "CRLF" : "mixed LF/CRLF"));
    if (!f.finalNewline) n += n.empty() ? "no final newline" : ", no final newline";
    return n;
}

// Everything on screen that follows from the script and the lines of the New file.
static void refreshRows(App& s) {
    s.eolA = eolName(s.fa); s.eolB = eolName(s.fb);
    if (s.eolA == s.eolB || s.fa.lines.empty() || s.fb.lines.empty()) s.eolA = s.eolB = "";
    s.maxLen = 0;
    for (auto& l : s.dispA) s.maxLen = std::max(s.maxLen, l.size());
    for (auto& l : s.dispB) s.maxLen = std::max(s.maxLen, l.size());
    commentStates(s.dispB, s.langB, s.cmtB);
    s.addCount = s.delCount = 0;
    for (auto& e : s.res.script) { s.addCount += e.op == diff::Op::Insert; s.delCount += e.op == diff::Op::Delete; }
    s.moveA.assign(s.fa.lines.size(), -1);
    s.moveB.assign(s.fb.lines.size(), -1);
    for (int i = 0; i < (int)s.moves.size(); i++)
        for (int k = 0; k < s.moves[i].len; k++) s.moveA[s.moves[i].a + k] = s.moveB[s.moves[i].b + k] = i;
    s.words.clear();
    buildRows(s);
    computeHits(s);
    buildView(s);
}

static void computeDiff(App& s) {
    const double begun = GetTime();
    s.diffAt = 0;
    diff::Interned ids;
    if (s.ignoreWS) {
        std::vector<std::string> na, nb;
        for (auto& l : s.fa.lines) na.push_back(normWs(l));
        for (auto& l : s.fb.lines) nb.push_back(normWs(l));
        ids = diff::intern(na, nb);
    } else ids = diff::intern(s.fa.lines, s.fb.lines);

    const int n = (int)s.fa.lines.size(), m = (int)s.fb.lines.size();
    const bool graphOk = n <= GRAPH_MAX && m <= GRAPH_MAX;
    auto timed = [&](const diff::Solver& solve, diff::Result& out) {
        const auto t0 = std::chrono::steady_clock::now();
        out = solve(ids.a, ids.b);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };
    // The chosen algorithm always runs. The other one runs on small files, for comparison.
    diff::Result byMyers, byPatience, search;
    double myersMs = -1, patienceMs = -1;
    if (s.algo == 0 || graphOk) myersMs = timed([](auto& a, auto& b) { return diff::myers(a, b); }, byMyers);
    if (s.algo == 1 || graphOk) patienceMs = timed(diff::patience, byPatience);
    // another, untimed run records the points for the animation, so the time above is Myers alone
    if (graphOk) search = diff::myers(ids.a, ids.b, true);
    const int myersD = myersMs < 0 ? -1 : byMyers.D, patienceD = patienceMs < 0 ? -1 : byPatience.D;
    diff::Result res = std::move(s.algo == 0 ? byMyers : byPatience);

    std::vector<int> weight;
    for (auto& l : s.fa.lines) weight.push_back(diff::lineWeight(l));
    std::vector<diff::Move> moves = diff::findMoves(res.script, ids.a, ids.b, weight);

    double dpMs = -1;                                   // DP baseline only on small inputs
    int dpD = -1;
    if ((double)n * m <= 4e6) {
        diff::Result d;
        dpMs = timed(diff::dp, d);
        dpD = d.D;
    }
    // nothing was changed in s so far: if memory ran out above, the old state is still consistent
    s.ids = std::move(ids); s.res = std::move(res); s.search = std::move(search); s.moves = std::move(moves);
    s.graphOk = graphOk; s.myersMs = myersMs; s.patienceMs = patienceMs; s.myersD = myersD; s.patienceD = patienceD; s.dpMs = dpMs; s.dpD = dpD;

    s.trimPre = 0;                                      // what Myers trims before searching
    while (s.trimPre < n && s.trimPre < m && s.ids.a[s.trimPre] == s.ids.b[s.trimPre]) s.trimPre++;
    s.trimSuf = 0;
    while (s.trimSuf < n - s.trimPre && s.trimSuf < m - s.trimPre &&
           s.ids.a[n - 1 - s.trimSuf] == s.ids.b[m - 1 - s.trimSuf]) s.trimSuf++;
    s.matches.clear();
    if (s.graphOk)
        for (int x = 0; x < n; x++)
            for (int y = 0; y < m; y++)
                if (s.ids.a[x] == s.ids.b[y]) s.matches.push_back({x, y});
    s.pairs = (int)s.search.visited.size() / 2;
    s.roundStart.clear();
    int lastD = -1;
    for (int p = 0; p < s.pairs; p++) {
        int d = s.search.visited[2 * p].d;
        if (d != lastD) { s.roundStart.push_back(p); lastD = d; }
    }
    s.play.shown = 0; s.play.playing = false; s.play.acc = 0;
    s.generation++;
    refreshRows(s);
    s.diffCost = GetTime() - begun;
}

static std::filesystem::file_time_type fileTime(const std::string& path) {
    std::error_code ec;
    auto t = std::filesystem::last_write_time(std::filesystem::u8path(path), ec);
    return ec ? std::filesystem::file_time_type{} : t;
}

// Reads the files and compares them. With keepNew only the Old file is read, so edits survive.
// When a file cannot be read, whatever was open stays open.
static void load(App& s, std::string pa, std::string pb, bool keepNew = false) {
    try {
        diff::TextFile a = diff::readFile(pa), b;
        if (!keepNew) b = diff::readFile(pb);
        s.fa = std::move(a);
        s.pathA = pa; s.pathB = pb;
        s.langA = langOf(pa); s.langB = langOf(pb);
        s.dispA.clear();
        for (auto& l : s.fa.lines) s.dispA.push_back(forDisplay(l));
        commentStates(s.dispA, s.langA, s.cmtA);
        if (!keepNew) {
            s.fb = std::move(b);
            s.dispB.clear();
            for (auto& l : s.fb.lines) s.dispB.push_back(forDisplay(l));
            s.ed.bind(&s.fb);
            s.editing = s.overwrite = false;
            s.savedTime = fileTime(pb);
        }
        s.loaded = false;
        computeDiff(s);
        s.scroll = s.hscroll = 0;
        s.zoom = 1; s.panX = s.panY = 0;
        s.loaded = true;
        if (s.addCount + s.delCount == 0)
            showToast(s, s.eolA == s.eolB ? "The two files are the same." : "The text is the same, but the line endings differ.");
    }
    catch (std::bad_alloc&)   { s.loaded = false; showToast(s, "Not enough memory to compare these files."); }
    catch (std::exception& e) { showToast(s, e.what()); }
}

// ======================= editing the New file =======================
// Runs change() and then scrolls so that the caret's row stays where it was on screen.
template <class F> static void keepCaretStill(App& s, F change) {
    auto row = [&] { const int l = s.ed.caret.line; return l < (int)s.rowOfB.size() ? s.rowOfB[l] : -1; };
    const int before = row();
    const float offset = before >= 0 ? before - s.scroll : 4;
    change();
    const int after = row();
    if (after >= 0) s.scroll = std::max(0.0f, after - offset);
}
static void setEditing(App& s, bool on) {
    if (s.editing == on) return;
    s.editing = on;
    if (on) s.findFocus = false;
    s.dragSel = false;
    s.blinkFrom = GetTime();
    if (s.loaded && s.hideSame) keepCaretStill(s, [&] { buildView(s); });
}
static void tryDiff(App& s) {
    try { computeDiff(s); }
    catch (std::bad_alloc&) {                           // keep the patched script: correct, just not the shortest
        s.graphOk = false; s.myersMs = s.patienceMs = s.dpMs = -1; s.matches.clear(); s.moves.clear(); s.search = {}; s.pairs = s.play.shown = 0;
        refreshRows(s);
        showToast(s, "Not enough memory to update the comparison.");
    }
}
static void afterEdit(App& s) {                         // the editor changed the text: update lines, script and view
    if (s.ed.changes.empty()) return;
    keepCaretStill(s, [&] {
        for (auto& c : s.ed.changes) {
            s.res.script = diff::patchScript(s.res.script, c);
            s.dispB.erase(s.dispB.begin() + c.first, s.dispB.begin() + c.first + c.removed);
            s.dispB.insert(s.dispB.begin() + c.first, c.added, std::string());
        }
        // several changes can overlap, so the text is filled in only now
        int lo = s.ed.changes[0].first, hi = lo + s.ed.changes[0].added;
        if (s.ed.changes.size() > 1) { lo = 0; hi = (int)s.dispB.size(); }
        for (int i = lo; i < hi; i++) s.dispB[i] = forDisplay(s.fb.lines[i]);
        s.ed.changes.clear();
        s.overwrite = false;
        if (s.diffCost < 0.03) tryDiff(s);              // normal files: the real diff on every key
        else { s.moves.clear(); refreshRows(s); s.diffAt = GetTime() + std::max(0.4, s.diffCost); }   // slow ones: when typing pauses
    });
    const int r = s.ed.caret.line < (int)s.rowOfB.size() ? s.rowOfB[s.ed.caret.line] : -1;
    s.cur = -1;                                         // the change at or above the caret is the current one
    for (int i = 0; i < (int)s.blocks.size() && s.blocks[i].start <= r; i++) s.cur = i;
}
static void flushDiff(App& s) {
    if (s.diffAt > 0) keepCaretStill(s, [&] { tryDiff(s); });
}
static bool saveNew(App& s) {
    if (!s.loaded || !s.ed.dirty()) return true;
    if (!s.overwrite && fileTime(s.pathB) != s.savedTime) {
        s.overwrite = true;
        showToast(s, "This file was changed by another program. Save again to overwrite it.");
        return false;
    }
    try { diff::writeFile(s.pathB, diff::fileText(s.fb)); }
    catch (std::exception& e) { showToast(s, std::string("Save failed: ") + e.what()); return false; }
    s.ed.markSaved();
    s.savedTime = fileTime(s.pathB);
    s.overwrite = false;
    showToast(s, std::string("Saved ") + GetFileName(s.pathB.c_str()));
    return true;
}

// ======================= file actions =======================
static void perform(App& s, Act a) {
    switch (a) {
        case Act::OpenNew: s.pendingOpen = 1; break;
        case Act::Swap:    load(s, s.pathB, s.pathA); break;
        case Act::Reload:  load(s, s.pathA, s.pathB); break;
        case Act::Drop:    load(s, s.dropA, s.dropB); break;
        case Act::Quit:    s.quit = true; break;
        case Act::None:    break;
    }
}
static void request(App& s, Act a) {                    // asks first when edits would be lost
    if (s.loaded && s.ed.dirty()) { s.confirm = a; s.confirmAt = GetTime(); }
    else perform(s, a);
}
static void openSlot(App& s, int slot) {
    std::string p = pickFile(slot == 0 ? "Choose the OLD file" : "Choose the NEW file");
    if (p.empty()) return;
    s.nextSlot = slot ^ 1;                              // a file dropped next goes to the other side
    const std::string a = slot == 0 ? p : s.pathA, b = slot == 1 ? p : s.pathB;
    if (!s.loaded) { s.pathA = a; s.pathB = b; }
    if (!a.empty() && !b.empty()) load(s, a, b, slot == 0 && s.loaded);
    else showToast(s, std::string("Got the ") + (slot == 0 ? "old" : "new") + " file. Now choose the other one.");
}
static void dropFiles(App& s, const std::vector<std::string>& files) {
    if (files.size() >= 2) s.nextSlot = 0;              // two files at once: Old, then New
    else if (s.pathA.empty()) s.nextSlot = 0;           // one file: fill the empty side first
    else if (s.pathB.empty()) s.nextSlot = 1;
    std::string a = s.pathA, b = s.pathB;
    bool newChanged = false;
    for (auto& f : files) {
        (s.nextSlot == 0 ? a : b) = f;
        newChanged = newChanged || s.nextSlot == 1;
        s.nextSlot ^= 1;
    }
    if (!s.loaded) { s.pathA = a; s.pathB = b; }
    if (a.empty() || b.empty()) showToast(s, b.empty() ? "Got the old file. Drop or open the new file." : "Got the new file. Drop or open the old file.");
    else if (!newChanged && s.loaded) load(s, a, b, true);
    else { s.dropA = a; s.dropB = b; request(s, Act::Drop); }
}
static bool bothPaths(const App& s) { return !s.pathA.empty() && !s.pathB.empty(); }
static void swapFiles(App& s) { if (bothPaths(s)) request(s, Act::Swap); }
static void reload(App& s) { if (bothPaths(s)) request(s, Act::Reload); }
static void toggleWhitespace(App& s) {
    s.ignoreWS = !s.ignoreWS;
    if (s.loaded) { tryDiff(s); s.scroll = 0; }
}
static void setAlgo(App& s, int algo) {
    if (s.algo == algo) return;
    s.algo = algo;
    if (s.loaded) tryDiff(s);
}
static void exportPatch(App& s) {
    if (!s.loaded) return;
    flushDiff(s);
    try {
        std::string patch;
        if (s.ignoreWS) {                               // export what is on screen
            const auto ra = diff::rawLines(s.fa), rb = diff::rawLines(s.fb);
            if (s.addCount + s.delCount > 0)
                patch = diff::toUnified(diff::splitNewlineEdits(s.res.script, ra, rb), ra, rb, s.pathA, s.pathB);
        } else patch = diff::exactPatch(s.fa, s.fb, s.pathA, s.pathB, 3, s.algo == 1 ? diff::Solver(diff::patience) : diff::Solver());
        if (patch.empty()) { showToast(s, "No differences to export."); return; }
        diff::writeFile("diff_output.patch", patch);
        showToast(s, "Exported diff_output.patch to the working directory.");
    } catch (std::bad_alloc&) { showToast(s, "Not enough memory to export."); }
    catch (std::exception& e) { showToast(s, std::string("Export failed: ") + e.what()); }
}
static void toggleHide(App& s) {
    s.hideSame = !s.hideSame;
    if (!s.loaded) return;
    if (s.editing) keepCaretStill(s, [&] { buildView(s); });
    else { buildView(s); s.scroll = 0; }
}

// Rebuilds the view with the same row at the top of the window.
template <class F> static void keepTopStill(App& s, F change) {
    const int at = std::min((int)s.scroll, (int)s.view.size() - 1), src = at >= 0 ? s.view[at].src : 0;
    change();
    s.scroll = (float)viewRowOf(s, src);
}

// ======================= find bar =======================
static const float FIND_H = 44;
static void goToHit(App& s, int i) {
    const int n = (int)s.hits.size();
    s.findCur = n == 0 ? -1 : (i % n + n) % n;
    if (s.hideSame) keepTopStill(s, [&] { buildView(s); });            // the result may be in a hidden part
    s.findGo = s.findCur >= 0;
}
static void findChanged(App& s) {                                      // new text: first result from here on
    const int at = std::min((int)s.scroll, (int)s.view.size() - 1), src = at >= 0 ? s.view[at].src : 0;
    computeHits(s);
    int i = 0;
    while (i < (int)s.hits.size() && s.hits[i].row < src) i++;
    goToHit(s, i);
}
static void openFind(App& s) {
    if (!s.loaded) return;
    if (s.editing && s.ed.hasSelection() && s.ed.selFrom().line == s.ed.selTo().line) s.findText = forDisplay(s.ed.selected());
    setEditing(s, false);
    s.tab = 0;
    s.finding = s.findFocus = s.findAll = true;
    findChanged(s);
}
static void closeFind(App& s) {
    s.finding = s.findFocus = false;
    s.hits.clear(); s.findCur = -1;
    if (s.hideSame) keepTopStill(s, [&] { buildView(s); });
}
static void drawFindBar(App& s, Rectangle r) {
    DrawRectangleRec(r, TH->bar);
    DrawRectangle(r.x, r.y + r.height - 1, r.width, 1, TH->border);
    const float y = r.y + (r.height - BTN_H) / 2, ty = y + (BTN_H - UI) / 2;
    float x = r.x + 14;
    txt("Find", x, ty, TH->dim);
    x += 40;
    const Rectangle field{x, y, std::min(300.0f, r.width - 520), BTN_H};
    const bool over = !gBlock && CheckCollisionPointRec(GetMousePosition(), field);
    if (over) gBeam = true;
    if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { setEditing(s, false); s.findAll = s.findFocus; s.findFocus = true; }

    if (s.findFocus && !gBlock) {
        bool changed = false;
        const bool ctrl = ctrlDown() && !altDown();
        auto replaceAll = [&] { if (s.findAll) { s.findText.clear(); s.findAll = false; } };
        for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
            if (c >= 32 && c != 127 && !ctrl) {
                int n = 0;
                const char* u = CodepointToUTF8(c, &n);
                replaceAll();
                s.findText.append(u, n);
                changed = true;
            }
        if (ctrl && IsKeyPressed(KEY_V)) {
            const char* c = GetClipboardText();
            std::string t = c ? c : "";
            t = forDisplay(t.substr(0, t.find_first_of("\r\n")));      // one line
            if (!t.empty()) { replaceAll(); s.findText += t; changed = true; }
        }
        if (ctrl && IsKeyPressed(KEY_A)) s.findAll = true;
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !s.findText.empty()) {
            if (s.findAll || ctrl) s.findText.clear();
            else {
                while (((unsigned char)s.findText.back() & 0xC0) == 0x80 && s.findText.size() > 1) s.findText.pop_back();
                s.findText.pop_back();
            }
            s.findAll = false;
            changed = true;
        }
        if (changed) findChanged(s);
        else if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) goToHit(s, s.findCur + (shiftDown() ? -1 : 1));
    }

    roundedBox(field, 0.2f, TH->bg, s.findFocus ? TH->accent : TH->border);
    std::string shown = s.findText;                                    // a long text shows its end
    while (shown.size() > 1 && ctxtW(shown, UI) > field.width - 20) shown.erase(0, 1);
    const float sw = ctxtW(shown, UI);
    if (s.findFocus && s.findAll && !shown.empty()) DrawRectangle(field.x + 9, field.y + 5, sw + 2, BTN_H - 10, Fade(Color{90, 150, 255, 255}, 0.38f));
    if (shown.empty()) txt("Search both files", field.x + 14, ty, TH->dim);
    ctxt(shown, field.x + 10, field.y + (BTN_H - UI) / 2, TH->text, UI);
    if (s.findFocus && std::fmod(GetTime(), 1.06) < 0.53) DrawRectangle(field.x + 10 + sw, field.y + 6, 2, BTN_H - 12, TH->text);
    x += field.width + 10;

    const bool any = !s.hits.empty();
    const std::string count = s.findText.empty() ? "" : (any ? std::to_string(s.findCur + 1) + " / " + std::to_string(s.hits.size()) : "No results");
    txt(count, x, ty, any ? TH->text : TH->dim);
    x += std::max(84.0f, txtW(count) + 10);
    if (button(Rectangle{x, y, 80, BTN_H}, "Previous", false, any)) goToHit(s, s.findCur - 1);
    x += 86;
    if (button(Rectangle{x, y, 54, BTN_H}, "Next", false, any)) goToHit(s, s.findCur + 1);
    x += 68;
    if (checkbox(x, r.y + (r.height - 16) / 2, "Match case", s.findCase)) { s.findCase = !s.findCase; findChanged(s); }
    if (button(Rectangle{r.x + r.width - 14 - 60, y, 60, BTN_H}, "Close")) closeFind(s);
}

// ======================= diff tab =======================
static void hatch(float x, float y, float w, float h) {
    DrawRectangle(x, y, w, h, TH->empty);
    for (float i = -h; i < w; i += 8) DrawLineEx(Vector2{x + i, y + h}, Vector2{x + i + h, y}, 1, TH->hatch);
}

static void paneHeader(App& s, int p, float x, float w, float y) {
    DrawRectangle(x, y, w, PANE_H, TH->bar);
    DrawRectangle(x, y + PANE_H - 1, w, 1, TH->border);
    Color tone = p == 0 ? TH->delFg : TH->addFg;
    const std::string& path = p == 0 ? s.pathA : s.pathB;
    DrawCircle(x + 18, y + PANE_H / 2, 4.5f, tone);
    const std::string label = p == 0 ? "OLD" : "NEW";
    txt(label, x + 32, y + (PANE_H - UI) / 2, tone, UI, true);
    float lx = x + 32 + txtW(label, UI, true) + 8;
    txt("\xC2\xB7", lx, y + (PANE_H - UI) / 2, TH->dim);
    lx += 14;
    Rectangle fb{x + w - 8 - 28, y + (PANE_H - 28) / 2, 28, 28};      // folder button: open a file here
    if (iconButton(fb, drawFolder, p == 0 ? "Open the OLD file..." : "Open the NEW file...")) { if (p == 0) s.pendingOpen = 0; else request(s, Act::OpenNew); }
    float right = fb.x - 8;
    if (p == 1) {                                                      // save the edits
        const bool dirty = s.ed.dirty();
        Rectangle sv{right - ICON_BTN_W, y + (PANE_H - 26) / 2, ICON_BTN_W, 26};
        if (iconBtn(sv, drawSave, "Save (Ctrl+S)", dirty, dirty)) saveNew(s);
        right = sv.x - 8;
    }
    std::string cnt = std::to_string(p == 0 ? s.fa.lines.size() : s.fb.lines.size()) + " lines";
    const std::string& eol = p == 0 ? s.eolA : s.eolB;
    if (!eol.empty()) cnt += " \xC2\xB7 " + eol;
    float cw = txtW(cnt, UI - 2) + 16;
    Rectangle chip{right - cw, y + (PANE_H - 22) / 2, cw, 22};
    roundedBox(chip, 0.4f, TH->btn, TH->border);
    txt(cnt, chip.x + 8, chip.y + (22 - (UI - 2)) / 2, TH->dim, UI - 2);
    float room = chip.x - 10 - lx;
    if (p == 1 && s.ed.dirty()) {
        const std::string t = "edited";
        const float tw = txtW(t, UI - 2);
        room -= tw + 10;
        txt(t, chip.x - 10 - tw, y + (PANE_H - (UI - 2)) / 2, TH->warn, UI - 2);
    }
    if (room > 30) txt(fitTail(path.empty() ? "(no file)" : path, room), lx, y + (PANE_H - UI) / 2, TH->text);
}

static std::vector<Rectangle> gChips;                                 // "Moved to line 12" labels drawn in the last frame
struct TextArea { float x, top, w, h, textX, rh, charW; };             // the editable part of the New pane

static diff::Pos posAt(const App& s, const TextArea& t, Vector2 m) {
    const int total = (int)s.view.size();
    if (total == 0) return diff::Pos{};
    int row = std::clamp((int)std::floor(s.scroll + (m.y - t.top) / t.rh), 0, total - 1);
    const int hit = row;
    while (row >= 0 && s.view[row].b < 0) row--;                       // hatched row: the end of the line above it
    if (row < 0) return diff::Pos{};
    const int line = s.view[row].b;
    if (row != hit) return diff::Pos{line, (int)s.ed.line(line).size()};
    return diff::Pos{line, diff::byteOfCol(s.ed.line(line), (m.x - t.textX) / t.charW)};
}

static void editorInput(App& s, const TextArea& t) {
    diff::Editor& ed = s.ed;
    const diff::Pos caret0 = ed.caret;
    const Vector2 mp = GetMousePosition();
    bool over = !gBlock && CheckCollisionPointRec(mp, Rectangle{t.x, t.top, t.w, t.h});
    for (auto& c : gChips) if (CheckCollisionPointRec(mp, c)) over = false;
    if (over) gBeam = true;
    static double lastClick = -1;
    static Vector2 pressAt{0, 0};
    static bool moved = false;
    if (!gBlock && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (over) {
            const diff::Pos p = posAt(s, t, mp);
            const bool twice = s.editing && GetTime() - lastClick < 0.35 && std::abs(mp.x - pressAt.x) + std::abs(mp.y - pressAt.y) < 5;
            if (twice) ed.selectWord(p); else ed.moveTo(p, s.editing && shiftDown());
            setEditing(s, true);
            s.dragSel = !twice;
            lastClick = twice ? -1 : GetTime();
            pressAt = mp; moved = false;
            s.blinkFrom = GetTime();
        } else if (mp.y >= t.top && mp.x < t.x && mp.y < t.top + t.h) setEditing(s, false);   // clicked the Old side
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) s.dragSel = false;
    if (!s.editing || gBlock) return;
    if (s.dragSel) {
        if (std::abs(mp.x - pressAt.x) + std::abs(mp.y - pressAt.y) > 3) moved = true;
        if (moved) {
            if (mp.y < t.top) s.scroll -= 20 * GetFrameTime();
            if (mp.y > t.top + t.h) s.scroll += 20 * GetFrameTime();
            s.scroll = std::clamp(s.scroll, 0.0f, (float)std::max(0, (int)s.view.size() - 1));
            ed.moveTo(posAt(s, t, Vector2{mp.x, std::clamp(mp.y, t.top, t.top + t.h - 1)}), true);
        }
    }

    auto hit = [](int k) { return IsKeyPressed(k) || IsKeyPressedRepeat(k); };
    const bool shift = shiftDown(), ctrl = ctrlDown() && !altDown();      // Ctrl+Alt is AltGr: it types characters
    const int page = std::max(1, (int)(t.h / t.rh) - 2);
    bool used = false;
    auto on = [&](bool pressed) { used = used || pressed; return pressed; };
    for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
        if (c >= 32 && c != 127 && !ctrl) {
            int n = 0;
            const char* u = CodepointToUTF8(c, &n);
            ed.insert(std::string(u, n), true);
            used = true;
        }
    if (on(hit(KEY_ENTER) || hit(KEY_KP_ENTER))) ed.newline();
    if (on(hit(KEY_TAB) && !ctrl && !altDown()))  ed.tab();
    if (on(hit(KEY_BACKSPACE))) ed.backspace(ctrl);
    if (on(hit(KEY_DELETE)))    ed.del(ctrl);
    if (on(hit(KEY_LEFT)))      ed.moveLeft(ctrl, shift);
    if (on(hit(KEY_RIGHT)))     ed.moveRight(ctrl, shift);
    if (on(hit(KEY_UP)))        ed.moveLines(-1, shift);
    if (on(hit(KEY_DOWN)))      ed.moveLines(1, shift);
    if (on(hit(KEY_PAGE_UP)))   ed.moveLines(-page, shift);
    if (on(hit(KEY_PAGE_DOWN))) ed.moveLines(page, shift);
    if (on(hit(KEY_HOME))) { if (ctrl) ed.top(shift); else ed.home(shift); }
    if (on(hit(KEY_END)))  { if (ctrl) ed.bottom(shift); else ed.end(shift); }
    if (ctrl) {
        if (on(IsKeyPressed(KEY_A))) ed.selectAll();
        if (ed.hasSelection() && (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_X))) {
            SetClipboardText(ed.selected().c_str());
            if (on(IsKeyPressed(KEY_X))) ed.backspace(false);
        }
        if (on(hit(KEY_V))) { const char* c = GetClipboardText(); if (c) ed.insert(c); }
        if (on(hit(KEY_Z))) { if (shift) ed.redo(); else ed.undo(); }
        if (on(hit(KEY_Y))) ed.redo();
    }

    afterEdit(s);
    if (s.hideSame && ed.caret.line != s.viewCaret) keepCaretStill(s, [&] { buildView(s); });
    if (used || ed.caret != caret0) s.blinkFrom = GetTime();
    if (used) {                                                        // bring the caret into view
        const int r = ed.caret.line < (int)s.rowOfB.size() ? s.rowOfB[ed.caret.line] : 0;
        const float rowsVisible = std::floor(t.h / t.rh);
        if (r < s.scroll) s.scroll = (float)r;
        if (r > s.scroll + rowsVisible - 1) s.scroll = r - rowsVisible + 1;
        const float cx = diff::colOfByte(ed.line(ed.caret.line), ed.caret.col) * t.charW, w = t.x + t.w - t.textX - s.hscroll;
        if (cx < s.hscroll) s.hscroll = std::max(0.0f, cx - 40);
        if (cx > s.hscroll + w - 20) s.hscroll = cx - w + 60;
    }
}

static void drawDiff(App& s, Rectangle area) {
    const float rh = rowH(), sbW = 14;
    const float charW = ctxtW("M", fs);
    const float panesW = area.width - sbW;
    const float paneW0 = std::floor((panesW - 1) / 2), paneW1 = panesW - paneW0 - 1;
    const float top = area.y + PANE_H, viewH = area.height - PANE_H;
    const int visible = std::max(1, (int)(viewH / rh));
    const int digits = (int)std::to_string(std::max(s.fa.lines.size(), s.fb.lines.size())).size();
    const float numW = charW * std::max(2, digits);
    const float gutterW = numW + charW + 30;
    const float textAreaW = std::min(paneW0, paneW1) - gutterW - 16;
    const float maxH = std::max(0.0f, (float)s.maxLen * charW + 16 - textAreaW);

    // ---- input ----
    {
        const float x1 = area.x + paneW0 + 1;
        editorInput(s, TextArea{x1 + gutterW, top, paneW1 - gutterW - 4, viewH, x1 + gutterW + 10 - s.hscroll, rh, charW});
    }
    const int total = (int)s.view.size();
    const float maxScroll = std::max(0.0f, (float)total - visible + 1);
    const bool keys = !s.editing && !s.findFocus;                      // while typing, the keys belong to the text
    const float dt = GetFrameTime(), scrollBefore = s.scroll;
    const int nBlocks = (int)s.blocks.size();
    if (s.cur == -2) s.cur = nBlocks > 0 && s.blocks[0].start < visible ? 0 : -1;
    bool jumped = false;
    if (s.findGo && s.findCur >= 0) {                                  // bring the search result into view
        const Hit& h = s.hits[s.findCur];
        const int row = viewRowOf(s, h.row);
        if (row < s.scroll + 1 || row > s.scroll + visible - 3) s.scroll = (float)std::max(0, row - visible / 3);
        const float hx = h.col * charW, hw = h.len * charW;
        if (hx < s.hscroll || hx + hw > s.hscroll + textAreaW) s.hscroll = std::max(0.0f, hx + hw - textAreaW * 0.7f);
    }
    s.findGo = false;
    if (s.jumpSide >= 0) {                                             // the other end of a moved block
        for (int i = 0; i < total; i++)
            if ((s.jumpSide == 0 ? s.view[i].a : s.view[i].b) == s.jumpLine) {
                s.scroll = (float)std::max(0, i - visible / 3);
                s.cur = -1;
                for (int k = 0; k < nBlocks && s.blocks[k].start <= i; k++) s.cur = k;
                jumped = true;
                break;
            }
        s.jumpSide = -1;
    }
    float wheel = gBlock ? 0 : GetMouseWheelMove();
    if (wheel != 0) {
        if (ctrlDown()) fs = std::clamp(fs + wheel, 12.0f, 30.0f);
        else if (shiftDown()) s.hscroll -= wheel * 90;
        else s.scroll -= wheel * 3;
    }
    if (ctrlDown() && !shiftDown() && (keyP(KEY_EQUAL) || keyP(KEY_KP_ADD)))      fs = std::min(fs + 1, 30.0f);
    if (ctrlDown() && !shiftDown() && (keyP(KEY_MINUS) || keyP(KEY_KP_SUBTRACT))) fs = std::max(fs - 1, 12.0f);
    if (keys && keyP(KEY_PAGE_DOWN)) s.scroll += visible - 2;
    if (keys && keyP(KEY_PAGE_UP))   s.scroll -= visible - 2;
    if (keys && keyD(KEY_DOWN))  s.scroll += 25 * dt;
    if (keys && keyD(KEY_UP))    s.scroll -= 25 * dt;
    if (keys && keyD(KEY_RIGHT)) s.hscroll += 700 * dt;
    if (keys && keyD(KEY_LEFT))  s.hscroll -= 700 * dt;
    if (keys && keyP(KEY_HOME)) { s.scroll = 0; s.hscroll = 0; }
    if (keys && keyP(KEY_END))  s.scroll = maxScroll;
    auto jump = [&](int i) { s.cur = i; s.scroll = (float)std::max(0, s.blocks[i].start - 2); jumped = true; };
    if (keys && keyP(KEY_N) && s.cur + 1 < nBlocks) jump(s.cur + 1);
    if (keys && keyP(KEY_P) && s.cur >= 0) {
        if (s.blocks[s.cur].start < (int)s.scroll) jump(s.cur);      // scrolled past it: go back to its start
        else if (s.cur > 0) jump(s.cur - 1);
    }

    // scrollbar with change markers: click or drag to jump
    Rectangle sb{area.x + panesW, top, sbW, viewH};
    const float thumbH = total > 0 ? std::clamp(viewH * visible / total, 28.0f, viewH) : viewH;
    const float range = viewH - thumbH;
    static bool dragSb = false;
    static float grab = 0;
    Vector2 mp = GetMousePosition();
    float thumbY = maxScroll > 0 ? top + range * (std::clamp(s.scroll, 0.0f, maxScroll) / maxScroll) : top;
    if (!gBlock && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(mp, Rectangle{sb.x - 4, sb.y, sb.width + 8, sb.height})) {
        dragSb = true;
        grab = (mp.y >= thumbY && mp.y <= thumbY + thumbH) ? mp.y - thumbY : thumbH / 2;
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragSb = false;
    if (dragSb && range > 0) s.scroll = (mp.y - grab - top) / range * maxScroll;
    s.scroll = std::clamp(s.scroll, 0.0f, maxScroll);
    s.hscroll = std::clamp(s.hscroll, 0.0f, maxH);
    if (!jumped && s.scroll != scrollBefore) {                        // scrolled by hand: follow the view
        const int ref = s.scroll >= maxScroll ? total : (int)std::lround(s.scroll) + 2;
        s.cur = -1;
        for (int i = 0; i < nBlocks && s.blocks[i].start <= ref; i++) s.cur = i;
    }
    const int curFrom = s.cur >= 0 ? s.blocks[s.cur].start : -1;
    const int curTo = s.cur >= 0 ? curFrom + s.blocks[s.cur].len : -1;
    thumbY = maxScroll > 0 ? top + range * (s.scroll / maxScroll) : top;

    // ---- panes: headers, then rows (flush against each other, the scrollbar and the status bar) ----
    DrawRectangle(area.x, top, panesW, viewH, TH->bg);
    const int first = (int)s.scroll;
    const float frac = (s.scroll - first) * rh;
    const int last = std::min(total - 1, first + visible + 1);
    gChips.clear();
    for (int p = 0; p < 2; p++) {
        const float x = p == 0 ? area.x : area.x + paneW0 + 1, pw = p == 0 ? paneW0 : paneW1;
        paneHeader(s, p, x, pw, area.y);
        BeginScissorMode(x, top, pw, viewH);
        const int lang = p == 0 ? s.langA : s.langB;
        const auto& cmt = p == 0 ? s.cmtA : s.cmtB;
        for (int r = first; r <= last; r++) {
            const ViewRow& R = s.view[r];
            const float y = top + (r - first) * rh - frac;
            const int idx = p == 0 ? R.a : R.b;
            if (idx < 0) { hatch(x, y, pw, rh); continue; }
            const std::string& line = p == 0 ? s.dispA[idx] : s.dispB[idx];
            const float tx = x + gutterW + 10 - s.hscroll;
            const int mv = p == 0 ? s.moveA[idx] : s.moveB[idx];
            if (R.changed) {
                DrawRectangle(x, y, pw, rh, mv >= 0 ? TH->moveBg : (p == 0 ? TH->delBg : TH->addBg));
                if (R.a >= 0 && R.b >= 0 && s.moveA[R.a] < 0 && s.moveB[R.b] < 0) {    // mark the words that changed
                    auto it = s.words.find({R.a, R.b});
                    if (it == s.words.end()) it = s.words.emplace(std::make_pair(R.a, R.b), diff::wordDiff(s.dispA[R.a], s.dispB[R.b])).first;
                    if (it->second.similar)
                        for (auto& w : p == 0 ? it->second.a : it->second.b) {
                            const int c0 = utf8cols(line, w.start), c1 = utf8cols(line, w.start + w.len);
                            DrawRectangle(tx + c0 * charW, y + 1, (c1 - c0) * charW, rh - 2, p == 0 ? TH->delHi : TH->addHi);
                        }
                }
            }
            if (s.finding) {                                         // search results
                auto h = std::lower_bound(s.hits.begin(), s.hits.end(), R.src, [](const Hit& a, int row) { return a.row < row; });
                for (; h != s.hits.end() && h->row == R.src; ++h)
                    if (h->side == p) {
                        const float hx = tx + h->col * charW, hw = h->len * charW;
                        DrawRectangle(hx, y + 2, hw, rh - 4, Fade(TH->warn, 0.28f));
                        if (h - s.hits.begin() == s.findCur)         // the current one has a frame
                            for (float dy : {1.0f, rh - 3}) { DrawRectangle(hx - 2, y + dy, hw + 4, 2, TH->warn); DrawRectangle(dy < 2 ? hx - 2 : hx + hw, y + 1, 2, rh - 2, TH->warn); }
                    }
            }
            if (p == 1 && s.editing && s.ed.hasSelection()) {
                const diff::Pos from = s.ed.selFrom(), to = s.ed.selTo();
                if (idx >= from.line && idx <= to.line) {
                    const std::string& raw = s.ed.line(idx);
                    const int c0 = idx == from.line ? diff::colOfByte(raw, from.col) : 0;
                    const float c1 = idx == to.line ? (float)diff::colOfByte(raw, to.col) : diff::colOfByte(raw, (int)raw.size()) + 0.5f;
                    DrawRectangle(tx + c0 * charW, y, (c1 - c0) * charW, rh, Fade(Color{90, 150, 255, 255}, 0.38f));
                }
            }
            drawCode(line, lang, idx < (int)cmt.size() && cmt[idx], tx, y + (rh - fs) / 2, charW);
            if (p == 1 && s.editing && idx == s.ed.caret.line && std::fmod(GetTime() - s.blinkFrom, 1.06) < 0.53)
                DrawRectangle(tx + diff::colOfByte(s.ed.line(idx), s.ed.caret.col) * charW - 1, y + 2, 2, rh - 4, TH->text);
            Color tone = mv >= 0 ? TH->moveFg : (p == 0 ? TH->delFg : TH->addFg);   // gutter drawn last: text slides under it
            DrawRectangle(x, y, gutterW, rh, R.changed ? mix(TH->gutter, mv >= 0 ? TH->moveHi : (p == 0 ? TH->delHi : TH->addHi), 0.55f) : TH->gutter);
            std::string num = std::to_string(idx + 1);
            ctxt(num, x + 10 + numW - ctxtW(num, fs), y + (rh - fs) / 2, R.changed ? tone : TH->dim, fs);
            if (p == 1 && s.editing && idx == s.ed.caret.line) DrawRectangle(x + gutterW - 2, y, 2, rh, TH->text);
            if (R.changed) ctxt(p == 0 ? "-" : "+", x + 10 + numW + 10, y + (rh - fs) / 2, tone, fs);
            if (R.changed && mv >= 0 && idx == (p == 0 ? s.moves[mv].a : s.moves[mv].b)) {   // label on the first line of a moved block
                const int other = p == 0 ? s.moves[mv].b : s.moves[mv].a;
                const std::string t = (p == 0 ? "Moved to line " : "Moved from line ") + std::to_string(other + 1);
                const float w = txtW(t, UI - 2) + 18;
                const Rectangle chip{x + pw - w - 8, y + (rh - 20) / 2, w, 20};
                const bool hot = chip.y > top && hovered(chip);
                roundedBox(chip, 0.4f, hot ? TH->btnHot : TH->btn, TH->moveFg);
                txt(t, chip.x + 9, chip.y + (20 - (UI - 2)) / 2, TH->moveFg, UI - 2);
                gChips.push_back(chip);
                if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { s.jumpSide = 1 - p; s.jumpLine = other; }
            }
        }
        EndScissorMode();
    }
    if (curTo > first && curFrom <= last) {                               // bar beside the current change
        const float y0 = std::max(top, top + (curFrom - first) * rh - frac);
        const float y1 = std::min(top + viewH, top + (curTo - first) * rh - frac);
        if (y1 > y0) DrawRectangle(area.x, y0, 4, y1 - y0, TH->accent);
    }
    DrawRectangle(area.x + paneW0, area.y, 1, area.height, TH->border);   // divider between Old and New

    // a thin line where unchanged lines are hidden
    for (int i = std::max(first, 1); i <= last; i++)
        if (s.view[i].gap) {
            const float y = top + (i - first) * rh - frac;
            if (y >= top) DrawRectangle(area.x, y - 1, panesW, 2, mix(TH->border, TH->dim, 0.45f));
        }
    if (s.editing && s.fb.lines.empty() && std::fmod(GetTime() - s.blinkFrom, 1.06) < 0.53)      // empty file: no row to draw it on
        DrawRectangle(area.x + paneW0 + 1 + gutterW + 10, top + 2, 2, rh - 4, TH->text);
    if (total == 0 && !s.editing) {
        const std::string m = "No differences" + std::string(s.ignoreWS ? " (ignoring whitespace)" : "");
        DrawRectangle(area.x + paneW0, top + viewH / 2 - 16, 1, 56, TH->bg);      // keep the divider off the text
        txt(m, area.x + (panesW - txtW(m, UI + 3)) / 2, top + viewH / 2 - 10, TH->dim, UI + 3);
        if (s.eolA != s.eolB) {
            const std::string e = "The text is the same, but the line endings differ. Old: " + s.eolA + ". New: " + s.eolB + ".";
            txt(e, area.x + (panesW - txtW(e)) / 2, top + viewH / 2 + 18, TH->warn);
        }
    }

    // scrollbar column: attached to the panes, with a marker for every change
    DrawRectangle(sb.x, area.y, sbW, PANE_H, TH->bar);
    DrawRectangle(sb.x, area.y + PANE_H - 1, sbW, 1, TH->border);
    DrawRectangle(sb.x, top, sbW, viewH, TH->gutter);
    DrawRectangle(sb.x, area.y, 1, area.height, TH->border);
    if (total > 0)
        for (auto& b : s.blocks) {
            float ty = top + (float)b.start / total * viewH, th = std::max(3.0f, (float)b.len / total * viewH);
            DrawRectangle(sb.x + 1, ty, sbW - 1, th, b.kind == 0 ? TH->delFg : (b.kind == 1 ? TH->addFg : TH->warn));
        }
    DrawRectangleRounded(Rectangle{sb.x + 1, thumbY, sbW - 1, thumbH}, 0.3f, 4, Color{128, 128, 128, 90});
}

// ======================= edit-graph tab =======================
static Color roundColor(int d, int alpha) {
    Color c = ColorFromHSV(std::fmod(d * 11.0f, 360.0f), 0.70f, TH == &DARK_THEME ? 0.95f : 0.78f);
    c.a = (unsigned char)alpha;
    return c;
}

static Color delPath() { return TH == &DARK_THEME ? TH->delFg : Color{200, 40, 50, 255}; }
static Color addPath() { return TH == &DARK_THEME ? TH->addFg : Color{30, 150, 60, 255}; }

static std::vector<std::string> wrapText(const std::string& s, float maxW, float size) {
    std::vector<std::string> out;
    std::string cur;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        std::string w = s.substr(i, j - i), t = cur.empty() ? w : cur + " " + w;
        if (!cur.empty() && txtW(t, size) > maxW) { out.push_back(cur); cur = w; }
        else cur = t;
        i = j + 1;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// start / end markers: a ring, a dot and a small label pill
static void graphNode(Vector2 c, const std::string& label, bool labelAfter) {
    DrawCircle(c.x, c.y, 9, TH->bg);
    DrawCircle(c.x, c.y, 8, TH->accent);
    DrawCircle(c.x, c.y, 4, TH->bg);
    float w = txtW(label, UI - 3, true) + 14;
    Rectangle p{labelAfter ? c.x + 14 : c.x - 14 - w, c.y - 10, w, 20};
    roundedBox(p, 0.5f, TH->bar, TH->accent);
    txt(label, p.x + 7, p.y + (20 - (UI - 3)) / 2, TH->accent, UI - 3, true);
}

static void drawGuide(float W, float H) {                 // "how to read the graph" dialog
    DrawRectangle(0, 0, W, H, Color{0, 0, 0, 150});
    const float w = std::min(720.0f, W - 40), h = std::min(430.0f, H - 20);
    Rectangle r{(W - w) / 2, (H - h) / 2, w, h};
    roundedBox(r, 0.04f, TH->panel, TH->border);
    txt("How to read the edit graph", r.x + 28, r.y + 22, TH->text, 20, true);

    // mini illustration: delete (right), insert (down), match (diagonal)
    const float cs = 42, gx = r.x + 40, gy = r.y + 90;
    DrawRectangle(gx, gy, 3 * cs, 3 * cs, TH->gutter);
    for (int i = 0; i <= 3; i++) {
        DrawLineEx(Vector2{gx + i * cs, gy}, Vector2{gx + i * cs, gy + 3 * cs}, 1, TH->grid);
        DrawLineEx(Vector2{gx, gy + i * cs}, Vector2{gx + 3 * cs, gy + i * cs}, 1, TH->grid);
    }
    auto P = [&](int i, int j) { return Vector2{gx + i * cs, gy + j * cs}; };
    DrawLineEx(P(0, 0), P(1, 0), 4, delPath());
    DrawLineEx(P(1, 0), P(1, 1), 4, addPath());
    DrawLineEx(P(1, 1), P(2, 2), 4, TH->text);
    const int dots[][2] = {{0, 0}, {1, 0}, {1, 1}, {2, 2}};
    for (auto& d : dots) DrawCircle(P(d[0], d[1]).x, P(d[0], d[1]).y, 4.5f, TH->accent);

    const float tx = r.x + 40 + 3 * cs + 36, tw = r.x + r.width - 28 - tx;
    float ty = r.y + 82;
    auto legend = [&](Color c, const std::string& t) {
        DrawRectangle(tx, ty + 5, 22, 5, c);
        txt(t, tx + 32, ty, TH->text);
        ty += UI + 12;
    };
    legend(delPath(), "Right = delete a line of the Old file");
    legend(addPath(), "Down = insert a line of the New file");
    legend(TH->text, "Diagonal = the two lines match (free)");
    ty += 8;
    const char* paras[] = {
        "Each corner of the grid is a position: how many Old and New lines have been used so far.",
        "The search looks for the cheapest path from the top-left corner to the bottom-right corner, "
        "using as few right and down moves as possible. That path is the shortest edit script.",
        "The coloured dots are the points explored so far, one colour per round. "
        "Hover a cell to see the two lines it compares. Scroll to zoom, drag to pan."};
    for (auto* p : paras) {
        for (auto& l : wrapText(p, tw, UI)) { txt(l, tx, ty, TH->dim); ty += UI + 6; }
        ty += 8;
    }
    const std::string hint = "Click anywhere or press Esc to close";
    txt(hint, r.x + (r.width - txtW(hint, UI - 2)) / 2, r.y + r.height - 30, TH->dim, UI - 2);
}

// When the cells are tiny and there are thousands of them, drawing every match and every explored
// point as a shape takes seconds per frame. These two textures hold one pixel per cell / grid point;
// drawing them costs the same however many points they contain.
static const size_t DENSE = 4000;
struct GraphLayer {
    Texture2D tex{};
    std::vector<Color> px;
    int w = 0, h = 0, generation = -1, shown = 0;
    const Theme* theme = nullptr;
    bool begin(const App& s, int nw, int nh, int upTo) {          // true: cleared, paint from the start
        if (generation == s.generation && theme == TH && shown <= upTo) return false;
        if (nw != w || nh != h) {
            if (tex.id) UnloadTexture(tex);
            Image im = GenImageColor(nw, nh, Color{0, 0, 0, 0});
            tex = LoadTextureFromImage(im);
            UnloadImage(im);
            SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
            w = nw; h = nh;
        }
        px.assign((size_t)w * h, Color{0, 0, 0, 0});
        generation = s.generation; theme = TH; shown = 0;
        return true;
    }
    void draw(Rectangle r, float alpha) const {
        DrawTexturePro(tex, Rectangle{0, 0, (float)w, (float)h}, wScale(r), Vector2{0, 0}, 0, Fade(Color{255, 255, 255, 255}, alpha));
    }
};
static GraphLayer gMatchLayer, gPointLayer;
static void updateMatchLayer(const App& s, int n, int m) {
    if (!gMatchLayer.begin(s, n, m, 0)) return;
    for (auto& mt : s.matches) gMatchLayer.px[(size_t)mt.second * n + mt.first] = TH->match;
    UpdateTexture(gMatchLayer.tex, gMatchLayer.px.data());
}
static void updatePointLayer(const App& s, int n, int m) {        // adds only the points that are new
    GraphLayer& L = gPointLayer;
    const bool fresh = L.begin(s, n + 1, m + 1, s.play.shown);
    if (!fresh && L.shown == s.play.shown) return;
    for (; L.shown < s.play.shown; L.shown++) {
        const diff::Visit &a = s.search.visited[2 * L.shown], &b = s.search.visited[2 * L.shown + 1];
        const Color c = roundColor(a.d, 255);
        for (int x = a.x, y = a.y; x <= b.x; x++, y++) L.px[(size_t)y * L.w + x] = c;
    }
    UpdateTexture(L.tex, L.px.data());
}

// the two lines that a cell compares (in the edit graph and in the LCS table)
static void pairTooltip(const App& s, int a, int b, Vector2 at, Rectangle g) {
    const bool same = s.ids.a[a] == s.ids.b[b];
    const std::string l1 = "Old " + std::to_string(a + 1) + ": " + fitText(s.dispA[a], 360);
    const std::string l2 = "New " + std::to_string(b + 1) + ": " + fitText(s.dispB[b], 360);
    const std::string l3 = same ? "match: free diagonal move" : "different lines";
    const float w = std::max({txtW(l1), txtW(l2), txtW(l3)}) + 22;
    const float tx = std::min(at.x + 16, g.x + g.width - w - 8), ty = std::min(at.y + 16, g.y + g.height - 72);
    roundedBox(Rectangle{tx, ty, w, 66}, 0.15f, TH->bar, TH->border);
    txt(l1, tx + 11, ty + 6, TH->delFg);
    txt(l2, tx + 11, ty + 24, TH->addFg);
    txt(l3, tx + 11, ty + 42, same ? TH->accent : TH->dim);
}

static void drawGraph(App& s, Rectangle area) {
    const float bh = BTN_H, stripH = STRIP_H;
    const float panelW = 270, gw = area.width;
    Vector2 mp = GetMousePosition();

    // ---- side panel: slides in while the mouse is on its icon (bottom right) or on the panel.
    // The icon stays put and the panel opens behind it; clicking the icon locks the panel open ----
    const float slide = panelW * ease(s.panelT);
    const Rectangle sp{area.x + area.width - slide, area.y + stripH, panelW, area.height - stripH};
    const Rectangle handle{area.x + area.width - 16 - 36, sp.y + sp.height - 16 - 36, 36, 36};
    const bool overPanel = s.panelT > 0 && CheckCollisionPointRec(mp, sp);
    const bool overHandle = CheckCollisionPointRec(mp, handle);
    if (!gBlock) {
        // while it is moving, the whole area it will cover counts, so it never slips away from the mouse
        const bool zone = s.panelHold > 0 && CheckCollisionPointRec(mp, Rectangle{area.x + area.width - panelW, sp.y, panelW, sp.height});
        s.panelHold = overPanel || overHandle || zone ? 0.25f : std::max(0.0f, s.panelHold - GetFrameTime());
    }
    s.panelT = approach(s.panelT, s.panelPinned || s.panelHold > 0 ? 1.0f : 0.0f, 0.28f);

    // ---- geometry of the canvas (needed by the zoom buttons in the strip) ----
    const int n = (int)s.fa.lines.size(), m = (int)s.fb.lines.size();
    const bool ready = s.graphOk && n > 0 && m > 0;
    Rectangle g{area.x, area.y + stripH, gw, area.height - stripH};
    const float leftM = 44, topM = 30;
    Rectangle inner{g.x + leftM, g.y + topM, g.width - leftM - 10, g.height - topM - 10};   // clipped viewport
    Rectangle fitR = inset(inner, 26);                                                      // room for the end nodes
    const float fitCell = ready ? std::max(0.05f, std::min(fitR.width / n, fitR.height / m)) : 1.0f;
    const float MIN_ZOOM = 0.5f, maxZoom = std::max(1.0f, 80.0f / fitCell);
    s.zoom = std::clamp(s.zoom, MIN_ZOOM, maxZoom);
    auto cX = [&](float c) { return inner.x + (inner.width - n * c) / 2; };                 // grid centred in the viewport
    auto cY = [&](float c) { return inner.y + (inner.height - m * c) / 2; };
    auto zoomAt = [&](float factor, Vector2 f) {                                            // zoom about a screen point
        float oldCell = fitCell * s.zoom, ox0 = cX(oldCell) + s.panX, oy0 = cY(oldCell) + s.panY;
        float nz = std::clamp(s.zoom * factor, MIN_ZOOM, maxZoom), newCell = fitCell * nz;
        float u = (f.x - ox0) / oldCell, v = (f.y - oy0) / oldCell;
        s.zoom = nz;
        s.panX = f.x - u * newCell - cX(newCell);
        s.panY = f.y - v * newCell - cY(newCell);
    };
    const Vector2 centre{inner.x + inner.width / 2, inner.y + inner.height / 2};

    // ---- control strip across the full width ----
    const float y = area.y + (CTRL_H - bh) / 2;
    playStrip(s.play, s.pairs, area, 288, 3.3f, "pts/s", s.roundStart);
    char buf[96];
    {   // right side of the strip: zoom - 100% + | Fit | Follow
        float rx = area.x + area.width - 14;
        auto Rb = [&](const std::string& tx, float w, bool act, bool en) {
            rx -= w;
            Rectangle r{rx, y, w, bh};
            rx -= 6;
            return button(r, tx, act, en);
        };
        if (Rb("Follow", 70, s.follow, ready)) s.follow = !s.follow;
        if (Rb("Fit", 44, false, ready)) { s.zoom = 1; s.panX = s.panY = 0; }
        if (Rb("+", 34, false, ready)) zoomAt(1.4f, centre);
        char zb[32];
        snprintf(zb, sizeof zb, "%.0f%%", s.zoom * 100);
        rx -= 54;
        txt(zb, rx + (54 - txtW(zb, UI, true)) / 2, y + (bh - UI) / 2, ready ? TH->text : TH->dim, UI, true);
        rx -= 6;
        if (Rb("-", 34, false, ready)) zoomAt(1.0f / 1.4f, centre);
    }

    // ---- canvas ----
    DrawRectangleRec(g, TH->bg);
    const int curD = s.play.shown > 0 ? s.search.visited[2 * (s.play.shown - 1)].d : 0;
    const bool done = s.play.shown >= s.pairs;

    if (!s.graphOk) {
        txt("The edit graph is drawn for files up to " + std::to_string(GRAPH_MAX) + " lines each.", g.x + 16, g.y + 16, TH->dim);
    } else if (n == 0 || m == 0) {
        txt("Nothing to draw: one of the files is empty.", g.x + 16, g.y + 16, TH->dim);
    } else {
        const bool overGrid = !gBlock && !overPanel && !overHandle && CheckCollisionPointRec(mp, inner);
        static bool dragPan = false;
        static Vector2 lastMp{0, 0};
        float wheel = overGrid ? GetMouseWheelMove() : 0;
        if (wheel != 0) zoomAt(std::pow(1.2f, wheel), mp);
        if (!ctrlDown() && (keyP(KEY_EQUAL) || keyP(KEY_KP_ADD))) zoomAt(1.4f, centre);       // with Ctrl: UI scale
        if (!ctrlDown() && (keyP(KEY_MINUS) || keyP(KEY_KP_SUBTRACT))) zoomAt(1.0f / 1.4f, centre);
        if (keyP(KEY_ZERO)) { s.zoom = 1; s.panX = s.panY = 0; }
        if (overGrid && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { dragPan = true; lastMp = mp; }
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragPan = false;
        if (dragPan) { s.panX += mp.x - lastMp.x; s.panY += mp.y - lastMp.y; lastMp = mp; s.follow = false; }

        const float cell = fitCell * s.zoom;
        const float cx0 = cX(cell), cy0 = cY(cell);
        float ox = cx0 + s.panX, oy = cy0 + s.panY;
        if (s.follow && s.play.shown > 0 && !done) {                      // keep the newest point in view
            const diff::Visit& hv = s.search.visited[2 * (s.play.shown - 1) + 1];
            float hx = ox + hv.x * cell, hy = oy + hv.y * cell;
            if (hx < inner.x + 40 || hx > inner.x + inner.width - 40) ox += centre.x - hx;
            if (hy < inner.y + 40 || hy > inner.y + inner.height - 40) oy += centre.y - hy;
        }
        // a grid smaller than the viewport stays centred (this is what makes 50% zoom work);
        // a larger one can be panned but never completely off screen
        if (n * cell <= inner.width) ox = cx0;
        else ox = std::clamp(ox, inner.x + 40 - n * cell, inner.x + inner.width - 40);
        if (m * cell <= inner.height) oy = cy0;
        else oy = std::clamp(oy, inner.y + 40 - m * cell, inner.y + inner.height - 40);
        s.panX = ox - cx0; s.panY = oy - cy0;
        auto P = [&](int px, int py) { return Vector2{ox + px * cell, oy + py * cell}; };

        const int vx0 = std::max(0, (int)std::floor((inner.x - ox) / cell));
        const int vx1 = std::min(n, (int)std::ceil((inner.x + inner.width - ox) / cell));
        const int vy0 = std::max(0, (int)std::floor((inner.y - oy) / cell));
        const int vy1 = std::min(m, (int)std::ceil((inner.y + inner.height - oy) / cell));

        BeginScissorMode(inner.x, inner.y, inner.width, inner.height);
        DrawRectangle(ox, oy, n * cell, m * cell, TH->gutter);
        if (cell >= 8) {
            for (int i = vx0; i <= vx1; i++) DrawLineEx(P(i, 0), P(i, m), 1, TH->grid);
            for (int j = vy0; j <= vy1; j++) DrawLineEx(P(0, j), P(n, j), 1, TH->grid);
        }
        const bool tiny = cell < 8;
        const bool denseMatches = tiny && s.matches.size() > DENSE, densePoints = tiny && (size_t)s.pairs > DENSE;
        if (denseMatches) {
            updateMatchLayer(s, n, m);
            gMatchLayer.draw(Rectangle{ox, oy, n * cell, m * cell}, 0.6f);
        } else for (auto& mt : s.matches) {                           // free diagonal moves
            if (mt.first < vx0 || mt.first >= vx1 || mt.second < vy0 || mt.second >= vy1) continue;
            DrawLineEx(P(mt.first, mt.second), P(mt.first + 1, mt.second + 1), 1, Fade(TH->match, 0.6f));
        }
        const float dot = std::clamp(cell * 0.22f, 1.5f, 7.0f);
        const float lineW = cell < 4 ? 1.0f : 2.0f;
        int from = 0;
        if (densePoints) {                                            // finished rounds from the texture, this round on top
            updatePointLayer(s, n, m);
            gPointLayer.draw(Rectangle{ox - cell / 2, oy - cell / 2, (n + 1) * cell, (m + 1) * cell}, done ? 0.31f : 0.51f);
            from = done || curD >= (int)s.roundStart.size() ? s.play.shown : s.roundStart[curD];
        }
        for (int p = from; p < s.play.shown; p++) {                        // explored snakes, coloured by round
            const diff::Visit &v0 = s.search.visited[2 * p], &v1 = s.search.visited[2 * p + 1];
            if (std::max(v0.x, v1.x) < vx0 || std::min(v0.x, v1.x) > vx1 ||
                std::max(v0.y, v1.y) < vy0 || std::min(v0.y, v1.y) > vy1) continue;
            Color c = roundColor(v0.d, done ? 80 : (v0.d == curD ? 255 : 130));
            if (v0.x != v1.x) DrawLineEx(P(v0.x, v0.y), P(v1.x, v1.y), lineW, c);
            Vector2 e = P(v1.x, v1.y);
            wDrawDot(e.x, e.y, dot, c);
        }
        if (s.play.shown > 0 && !done) {                                   // ring on the newest point
            const diff::Visit& v = s.search.visited[2 * (s.play.shown - 1) + 1];
            Vector2 e = P(v.x, v.y);
            DrawCircle(e.x, e.y, dot + 3, TH->text);
            DrawCircle(e.x, e.y, dot, roundColor(v.d, 255));
        }
        if (done) {                                                   // the optimal path on top
            const float pw = std::clamp(cell * 0.15f, 2.0f, 4.5f);
            int px = 0, py = 0;
            for (auto& e : s.search.script) {
                int nx = px + (e.op != diff::Op::Insert), ny = py + (e.op != diff::Op::Delete);
                Color c = e.op == diff::Op::Keep ? TH->text : (e.op == diff::Op::Delete ? delPath() : addPath());
                DrawLineEx(P(px, py), P(nx, ny), pw, c);
                px = nx; py = ny;
            }
        }
        graphNode(P(0, 0), "START", true);                            // never clipped: the fitted grid is padded
        graphNode(P(n, m), "END", false);
        const int hx = (int)std::floor((mp.x - ox) / cell), hy = (int)std::floor((mp.y - oy) / cell);
        const bool hover = overGrid && !dragPan && hx >= 0 && hx < n && hy >= 0 && hy < m;
        if (hover) {                                                   // outline the hovered cell
            Rectangle c{ox + hx * cell, oy + hy * cell, cell, cell};
            DrawRectangle(c.x, c.y, c.width, 2, TH->accent); DrawRectangle(c.x, c.y + c.height - 2, c.width, 2, TH->accent);
            DrawRectangle(c.x, c.y, 2, c.height, TH->accent); DrawRectangle(c.x + c.width - 2, c.y, 2, c.height, TH->accent);
        }
        EndScissorMode();

        // rulers stay on the canvas edges while the grid moves under them
        const int steps[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
        int st = 1000;
        for (int v : steps) if (v * cell >= 34) { st = v; break; }
        for (int i = (vx0 / st) * st; i <= vx1; i += st) {
            float lx2 = ox + i * cell;
            if (lx2 < inner.x - 2 || lx2 > inner.x + inner.width + 2) continue;
            std::string l = std::to_string(i);
            txt(l, lx2 - txtW(l, UI - 3) / 2, g.y + 10, TH->dim, UI - 3);
            DrawRectangle(lx2, inner.y - 5, 1, 5, TH->dim);
        }
        for (int j = (vy0 / st) * st; j <= vy1; j += st) {
            float ly2 = oy + j * cell;
            if (ly2 < inner.y - 2 || ly2 > inner.y + inner.height + 2) continue;
            std::string l = std::to_string(j);
            txt(l, inner.x - 8 - txtW(l, UI - 3), ly2 - 7, TH->dim, UI - 3);
            DrawRectangle(inner.x - 5, ly2, 5, 1, TH->dim);
        }

        if (hover) pairTooltip(s, hx, hy, mp, g);
    }

    // ---- progress panel (optional, no heading) ----
    if (s.panelT > 0) {
        DrawRectangleRec(sp, TH->panel);
        DrawRectangle(sp.x, sp.y, 1, sp.height, TH->border);
        const float lx = sp.x + 20, pw = sp.width - 40;
        const bool tight = sp.height < 400;                            // small window: closer rows, "?" stays clear
        const float rowStep = tight ? 22 : 30;
        float ly = sp.y + (tight ? 12 : 22);
        auto row = [&](const std::string& label, const std::string& val, Color vc) {
            txt(label, lx, ly, TH->dim);
            txt(val, lx + pw - txtW(val, UI, true), ly, vc, UI, true);
            ly += rowStep;
        };
        auto sep = [&]() { DrawRectangle(lx, ly - (tight ? 0 : 4), pw, 1, TH->border); ly += tight ? 7 : 14; };
        snprintf(buf, sizeof buf, "%d / %d", curD, s.search.D);
        row("Round", buf, TH->text);
        snprintf(buf, sizeof buf, "%d / %d", s.play.shown, s.pairs);
        row("Points explored", buf, TH->text);
        DrawRectangleRounded(Rectangle{lx, ly - 8, pw, 6}, 0.5f, 4, TH->btn);
        if (s.pairs > 0)
            DrawRectangleRounded(Rectangle{lx, ly - 8, std::max(6.0f, pw * s.play.shown / s.pairs), 6}, 0.5f, 4, TH->accent);
        ly += tight ? 4 : 14;
        sep();
        row("Trimmed at start", std::to_string(s.trimPre) + (s.trimPre == 1 ? " line" : " lines"), TH->text);
        row("Trimmed at end", std::to_string(s.trimSuf) + (s.trimSuf == 1 ? " line" : " lines"), TH->text);
        if (!tight || !done) {                                         // a small panel swaps the key for the result
        sep();
        txt("Explored, by round", lx, ly, TH->dim);
        ly += 26;
        for (int i = 0; i < (int)pw; i++)
            DrawRectangle(lx + i, ly, 1, 12, roundColor(s.search.D > 0 ? (int)((long long)i * s.search.D / (int)pw) : 0, 255));
        ly += 18;
        txt("0", lx, ly, TH->dim, UI - 3);
        std::string dl = std::to_string(s.search.D);
        txt(dl, lx + pw - txtW(dl, UI - 3), ly, TH->dim, UI - 3);
        ly += 26;
        }
        if (done) {
            sep();
            snprintf(buf, sizeof buf, "%d edit%s", s.search.D, s.search.D == 1 ? "" : "s");
            row("Shortest script", buf, TH->accent);
            int added = 0, deleted = 0;
            for (auto& e : s.search.script) { added += e.op == diff::Op::Insert; deleted += e.op == diff::Op::Delete; }
            if (tight) row("Inserted / deleted", "+" + std::to_string(added) + " / -" + std::to_string(deleted), TH->text);
            else {
                row("Inserted", "+" + std::to_string(added), TH->addFg);
                row("Deleted", "-" + std::to_string(deleted), TH->delFg);
            }
        }
        Rectangle hb{sp.x + 16, sp.y + sp.height - 16 - 33, 30, 30};     // opens the guide dialog
        if (CheckCollisionPointRec(mp, hb) && !gBlock) { gTip = "How to read the graph"; gTipAt = mp; }
        if (button(hb, "?")) s.guide = true;
    }
    {   // the panel button, on top of the panel; green while locked
        const bool hot = hovered(handle), locked = s.panelPinned;
        roundedBox(handle, 0.25f, locked ? TH->accent : (hot ? TH->btnHot : TH->btn), locked ? TH->accent : TH->border);
        drawSidePanel(inset(handle, 10), locked ? TH->onAccent : (hot || s.panelT > 0 ? TH->text : TH->dim));
        if (hot) { gTip = locked ? "Unlock the panel (I)" : "Lock the panel open (I)"; gTipAt = mp; }
        if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) s.panelPinned = !s.panelPinned;
    }
}

// ======================= LCS table tab =======================
// The table of lcsTable(): rows are Old lines, columns are New lines. First the cells are filled, from
// the last one back, then the path from (0, 0) reads the script off the table.
static Color keepPath() { return TH == &DARK_THEME ? Color{79, 143, 240, 255} : Color{47, 111, 214, 255}; }   // blue: not close to the green of inserted lines

// A plain scrollbar: drag the thumb, or click beside it to jump. Returns true while it is used.
static bool scrollBar(Rectangle t, bool vertical, float& pos, float total, float view) {
    static float* held = nullptr;                                      // the position that is being dragged
    static float grab = 0;
    const float len = vertical ? t.height : t.width, room = std::max(0.0f, total - view);
    const float thumb = std::min(len, std::max(28.0f, len * view / std::max(total, 1.0f))), range = len - thumb;
    const Vector2 mp = GetMousePosition();
    const float at = vertical ? mp.y - t.y : mp.x - t.x;
    float start = room > 0 ? range * std::clamp(pos / room, 0.0f, 1.0f) : 0;
    if (!gBlock && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, t)) {
        held = &pos;
        grab = at >= start && at <= start + thumb ? at - start : thumb / 2;
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) held = nullptr;
    const bool mine = held == &pos;
    if (mine && range > 0) { start = std::clamp(at - grab, 0.0f, range); pos = start / range * room; }
    DrawRectangleRec(t, TH->gutter);
    const Color c{128, 128, 128, (unsigned char)(mine || (!gBlock && CheckCollisionPointRec(mp, t)) ? 150 : 90)};
    if (vertical) DrawRectangleRounded(Rectangle{t.x + 2, t.y + start, t.width - 4, thumb}, 0.5f, 4, c);
    else DrawRectangleRounded(Rectangle{t.x + start, t.y + 2, thumb, t.height - 4}, 0.5f, 4, c);
    return mine;
}

static void drawTable(App& s, Rectangle area) {
    const int n = (int)s.fa.lines.size(), m = (int)s.fb.lines.size();
    const bool ready = s.graphOk && n > 0 && m > 0;
    const float CODE = 13, BAR = 13, headH = 28, NORMAL = 26, WIDE = 1.4f;   // a cell is at least WIDE times as wide as high
    if (s.tableGen != s.generation) {
        s.tableGen = s.generation;
        s.fill.shown = 0; s.fill.playing = false; s.fill.acc = 0;
        s.tableSeen = -1;
        s.codeX = 0;
        s.table = {}; s.tablePath.clear();
        int cols = 0;
        for (auto& l : s.dispA) cols = std::max(cols, utf8cols(l, l.size()));
        s.codeCols = cols;
        if (ready) {
            s.table = diff::lcsTable(s.ids.a, s.ids.b);
            s.tablePath = diff::lcsPath(s.table, s.ids.a, s.ids.b).script;
        }
    }
    const int cells = ready ? n * m : 0, total = cells + (int)s.tablePath.size();
    const Vector2 mp = GetMousePosition();
    const float legendW = 316;
    playStrip(s.fill, total, area, 288, 5.0f, "steps/s", ready ? std::vector<int>{cells} : std::vector<int>(), legendW);

    // ---- where the animation is ----
    const int shown = s.fill.shown, filled = std::min(shown, cells), walked = shown - filled;
    int kept = 0, deleted = 0, inserted = 0;
    for (int k = 0; k < walked; k++) {
        const diff::Op op = s.tablePath[k].op;
        kept += op == diff::Op::Keep; deleted += op == diff::Op::Delete; inserted += op == diff::Op::Insert;
    }
    const bool dark = TH == &DARK_THEME;                                // the light pair is easier to tell apart for colour-blind readers
    const Color keepC = keepPath(), delC = dark ? TH->delFg : Color{179, 32, 44, 255}, addC = dark ? TH->addFg : Color{22, 163, 127, 255}, matchC = mix(TH->gutter, keepC, 0.32f);
    {   // legend beside the timeline, with running counts
        float x = area.x + area.width - legendW + 4;
        const float ly = area.y + CTRL_H - 1;
        auto item = [&](Color c, const std::string& t, float w) {
            DrawRectangleRounded(Rectangle{x, ly + 3, 12, 12}, 0.3f, 4, c);
            txt(t, x + 18, ly, TH->text, UI - 1);
            x += w;
        };
        auto name = [&](const char* t, int v) { return walked > 0 ? std::string(t) + " " + std::to_string(v) : std::string(t); };
        item(matchC, "Match", 70); item(keepC, name("Keep", kept), 78); item(delC, name("Delete", deleted), 84); item(addC, name("Insert", inserted), 80);
    }

    // ---- layout: the code panel takes what it needs (or what the user dragged), the table takes the rest ----
    const Rectangle g{area.x, area.y + STRIP_H, area.width, area.height - STRIP_H};
    const float numW = std::max(txtW(std::to_string(n), CODE), txtW("end", CODE)), codeLeft = 12 + numW + 14;
    const float codeFull = s.codeCols * ctxtW("M", CODE) + 12;         // width of the longest line
    const float least = 120, most = std::max(least, std::min(g.width * 0.7f, codeLeft + codeFull));   // never wider than the code
    const float headW = std::round(std::clamp(s.codeW > 0 ? s.codeW : std::min(codeLeft + codeFull, g.width * 0.42f), least, most));
    const bool codeBar = codeLeft + codeFull > headW + 0.5f;
    const float W0 = g.width - headW, H0 = g.height - headH - (codeBar ? BAR : 0);
    const float minC = std::max(5.0f, std::min(H0 / (n + 1), W0 / (m + 1) / WIDE)), maxC = std::max(72.0f, minC);
    if (s.cell <= 0) s.cell = NORMAL;
    s.cell = std::clamp(s.cell, minC, maxC);
    bool vBar = false, hBar = false;
    for (int pass = 0; pass < 3; pass++) {
        hBar = (m + 1) * s.cell * WIDE > W0 - (vBar ? BAR : 0) + 0.5f;
        vBar = (n + 1) * s.cell > g.height - headH - (hBar || codeBar ? BAR : 0) + 0.5f;
    }
    const Rectangle V{g.x + headW, g.y + headH, W0 - (vBar ? BAR : 0), g.height - headH - (hBar || codeBar ? BAR : 0)};
    // cells grow to fill the window, so that a small table leaves no empty space
    auto wide = [&](float c) { return std::max(V.width / (m + 1), c * WIDE); };
    auto high = [&](float c) { return std::max(V.height / (n + 1), c); };

    auto zoomTo = [&](float to, Vector2 at) {                          // keeps the cell under `at` in place
        to = std::clamp(to, minC, maxC);
        const float fx = at.x - V.x, fy = at.y - V.y;
        s.tabX = (s.tabX + fx) / wide(s.cell) * wide(to) - fx;
        s.tabY = (s.tabY + fy) / high(s.cell) * high(to) - fy;
        s.cell = to;
    };
    const Vector2 middle{V.x + V.width / 2, V.y + V.height / 2};
    {   // zoom - 100% + | Fit | Follow, as in the edit graph
        const float y = area.y + (CTRL_H - BTN_H) / 2;
        float rx = area.x + area.width - 14;
        auto B = [&](const char* t, float w, bool on) { rx -= w; const bool hit = button(Rectangle{rx, y, w, BTN_H}, t, on, ready); rx -= 6; return hit; };
        if (B("Follow", 70, s.tabFollow)) { s.tabFollow = !s.tabFollow; s.tableSeen = -1; }
        if (B("Fit", 44, false) || (ready && keyP(KEY_ZERO))) zoomTo(minC, middle);
        if (B("+", 34, false) || (!ctrlDown() && (keyP(KEY_EQUAL) || keyP(KEY_KP_ADD)))) zoomTo(s.cell * 1.25f, middle);
        rx -= 54;
        const std::string z = std::to_string((int)std::lround(s.cell / NORMAL * 100)) + "%";
        txt(z, rx + (54 - txtW(z, UI, true)) / 2, y + (BTN_H - UI) / 2, ready ? TH->text : TH->dim, UI, true);
        rx -= 6;
        if (B("-", 34, false) || (!ctrlDown() && (keyP(KEY_MINUS) || keyP(KEY_KP_SUBTRACT)))) zoomTo(s.cell / 1.25f, middle);
    }
    DrawRectangleRec(g, TH->bg);
    if (!ready) {
        txt(s.graphOk ? "Nothing to draw: one of the files is empty."
                      : "The LCS table is drawn for files up to " + std::to_string(GRAPH_MAX) + " lines each.", g.x + 16, g.y + 16, TH->dim);
        return;
    }

    // ---- input: divider, wheel, drag, keys ----
    static bool split = false, drag = false;
    static Vector2 last{0, 0};
    const bool pressed = !gBlock && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const bool onSplit = !gBlock && CheckCollisionPointRec(mp, Rectangle{V.x - 5, g.y, 9, g.height});
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) split = drag = false;
    if (pressed && onSplit) split = true;
    if (split) s.codeW = std::clamp(mp.x - g.x, least, most);
    if (split || (onSplit && !drag)) gResize = true;
    const bool overCells = !gBlock && !split && !onSplit && CheckCollisionPointRec(mp, V);
    const bool overCode = !gBlock && !split && !onSplit && CheckCollisionPointRec(mp, Rectangle{g.x, g.y, headW, headH + V.height});
    if (const float wheel = overCells || overCode ? GetMouseWheelMove() : 0; wheel != 0) {
        if (ctrlDown()) zoomTo(s.cell * std::pow(1.15f, wheel), overCells ? mp : middle);
        else {
            if (shiftDown()) (overCode ? s.codeX : s.tabX) -= wheel * 90;
            else s.tabY -= wheel * 90;
            if (s.fill.playing) s.tabFollow = false;
        }
    }
    if (pressed && overCells) { drag = true; last = mp; }
    if (drag && (mp.x != last.x || mp.y != last.y)) {
        s.tabX -= mp.x - last.x; s.tabY -= mp.y - last.y; last = mp;
        s.tabFollow = false;
    }
    if (keyD(KEY_DOWN)) s.tabY += 900 * GetFrameTime();
    if (keyD(KEY_UP)) s.tabY -= 900 * GetFrameTime();

    const float cw = wide(s.cell), ch = high(s.cell);
    int ci = n, cj = m;                                                // the cell of the last step
    if (walked > 0) { const diff::Edit& e = s.tablePath[walked - 1]; ci = kept + deleted - (e.op != diff::Op::Insert); cj = kept + inserted - (e.op != diff::Op::Delete); }
    else if (filled > 0) { ci = n - 1 - (filled - 1) / m; cj = m - 1 - (filled - 1) % m; }
    static float seenW = 0, seenH = 0;
    if (s.tabFollow && (s.tableSeen != shown || seenW != V.width || seenH != V.height)) {   // a step was made: keep its cell in view
        if (cj * cw - cw < s.tabX || (cj + 2) * cw > s.tabX + V.width) s.tabX = (cj + 0.5f) * cw - V.width / 2;
        if (ci * ch - ch < s.tabY || (ci + 2) * ch > s.tabY + V.height) s.tabY = (ci + 0.5f) * ch - V.height / 2;
    }
    s.tableSeen = shown; seenW = V.width; seenH = V.height;
    const float allW = (m + 1) * cw, allH = (n + 1) * ch;
    bool used = false;
    if (vBar) used |= scrollBar(Rectangle{V.x + V.width, V.y, BAR, V.height}, true, s.tabY, allH, V.height);
    if (hBar) used |= scrollBar(Rectangle{V.x, V.y + V.height, V.width, BAR}, false, s.tabX, allW, V.width);
    if (used) s.tabFollow = false;
    if (codeBar) scrollBar(Rectangle{g.x, V.y + V.height, headW - 1, BAR}, false, s.codeX, codeFull, headW - codeLeft);
    s.codeX = std::clamp(s.codeX, 0.0f, std::max(0.0f, codeFull - (headW - codeLeft)));
    s.tabX = std::clamp(s.tabX, 0.0f, std::max(0.0f, allW - V.width));
    s.tabY = std::clamp(s.tabY, 0.0f, std::max(0.0f, allH - V.height));

    const int i0 = (int)(s.tabY / ch), i1 = std::min(n, (int)((s.tabY + V.height) / ch));
    const int j0 = (int)(s.tabX / cw), j1 = std::min(m, (int)((s.tabX + V.width) / cw));
    auto box = [&](int i, int j) { return Rectangle{V.x + j * cw - s.tabX, V.y + i * ch - s.tabY, cw, ch}; };
    auto known = [&](int i, int j) { return i == n || j == m || (long long)(n - 1 - i) * m + (m - 1 - j) < filled; };
    auto same = [&](int i, int j) { return i < n && j < m && s.ids.a[i] == s.ids.b[j]; };
    auto outline = [&](int i, int j, Color col) {
        const Rectangle b = box(i, j);
        DrawRectangle(b.x, b.y, cw, 2, col); DrawRectangle(b.x, b.y + ch - 2, cw, 2, col);
        DrawRectangle(b.x, b.y, 2, ch, col); DrawRectangle(b.x + cw - 2, b.y, 2, ch, col);
    };
    const bool hover = overCells && !drag;
    const int hi = hover ? std::min(n, (int)((mp.y - V.y + s.tabY) / ch)) : -1, hj = hover ? std::min(m, (int)((mp.x - V.x + s.tabX) / cw)) : -1;

    // ---- cells, then the path, then the numbers ----
    const float gap = ch >= 10 ? 1 : 0;
    const Color empty = mix(TH->bg, TH->gutter, 0.45f), done = mix(TH->gutter, TH->text, 0.07f);
    auto fillCell = [&](int i, int j, Color c) { const Rectangle b = box(i, j); DrawRectangle(b.x, b.y, cw - gap, ch - gap, c); };
    BeginScissorMode(V.x, V.y, V.width, V.height);
    for (int i = i0; i <= i1; i++)
        for (int j = j0; j <= j1; j++)
            fillCell(i, j, !known(i, j) ? empty : (same(i, j) ? matchC : (i == n || j == m ? TH->gutter : done)));
    if (hover) {                                                       // the row and the column under the mouse
        DrawRectangle(V.x, box(hi, 0).y, V.width, ch, Fade(TH->text, 0.07f));
        DrawRectangle(box(0, hj).x, V.y, cw, V.height, Fade(TH->text, 0.07f));
    }
    std::vector<std::pair<int, int>> path;
    for (int k = 0, i = 0, j = 0; k < walked; k++) {
        const diff::Op op = s.tablePath[k].op;
        fillCell(i, j, op == diff::Op::Keep ? keepC : (op == diff::Op::Delete ? delC : addC));
        path.push_back({i, j});
        i += op != diff::Op::Insert; j += op != diff::Op::Delete;
    }
    const float size = std::clamp(std::floor(ch * 0.5f), 9.0f, 16.0f);
    if (ch >= 14 && cw >= txtW(std::to_string(s.table.at(0, 0)), size) + 4)
        for (int i = i0; i <= i1; i++)
            for (int j = j0; j <= j1; j++) {
                if (!known(i, j)) continue;
                const std::string v = std::to_string(s.table.at(i, j));
                const Rectangle b = box(i, j);
                const bool on = std::binary_search(path.begin(), path.end(), std::make_pair(i, j));
                txt(v, b.x + (cw - txtW(v, size, on)) / 2, b.y + (ch - size) / 2 - 1, on ? TH->onAccent : (i == n || j == m ? TH->dim : TH->text), size, on);
            }
    if (filled > 0 && walked == 0) {                                   // the cells this one was computed from
        if (same(ci, cj)) outline(ci + 1, cj + 1, TH->warn);
        else { outline(ci + 1, cj, TH->warn); outline(ci, cj + 1, TH->warn); }
    }
    if (shown > 0 && shown < total) outline(ci, cj, TH->text);
    if (hover) outline(hi, hj, TH->text);
    EndScissorMode();

    // ---- Old code on the left, New line numbers on top (with their text when there is room) ----
    DrawRectangle(g.x, g.y, g.width, headH, TH->bar);
    DrawRectangle(g.x, V.y, headW, V.height, TH->gutter);
    const int every = std::max(1, (int)std::ceil((CODE + 3) / ch)), everyJ = std::max(1, (int)std::ceil((txtW(std::to_string(m), UI - 3) + 10) / cw));
    auto lit = [&](int at, int under, int cur) { return hover ? at == under : (shown > 0 && shown < total && at == cur); };
    for (int part = 0; part < 2; part++) {                             // the numbers stay, the code scrolls sideways
        const float x0 = part == 0 ? g.x : g.x + codeLeft - 4;
        BeginScissorMode(x0, V.y, part == 0 ? codeLeft - 4 : g.x + headW - 1 - x0, V.height);
        for (int i = i0; i <= i1; i++) {
            const bool on = lit(i, hi, ci);
            float ly = box(i, 0).y + (ch - CODE) / 2 - 1;
            if (ch < CODE + 3 && i == 0) ly = std::max(ly, V.y + 1 - s.tabY);             // rows lower than the text: keep the first and last whole
            if (ch < CODE + 3 && i == n) ly = std::min(ly, box(n, 0).y + ch - CODE - 3);
            if (on) DrawRectangle(g.x, box(i, 0).y, headW, std::max(ch, CODE + 3), mix(TH->gutter, TH->text, 0.12f));
            else if (i != n && (i % every != 0 || n - i < every)) continue;
            else if (every > 1 && std::abs(i - (hover ? hi : ci)) < every && lit(hover ? hi : ci, hi, ci)) continue;   // room for the marked line
            const std::string num = i < n ? std::to_string(i + 1) : "end";
            if (part == 0) txt(num, g.x + 12 + numW - txtW(num, CODE), ly, on ? TH->text : TH->dim, CODE);
            else if (i < n) ctxt(s.dispA[i], g.x + codeLeft - s.codeX, ly, TH->text, CODE);
        }
        EndScissorMode();
    }
    BeginScissorMode(V.x, g.y, V.width, headH);
    for (int j = j0; j <= j1; j++) {
        const bool on = lit(j, hj, cj);
        const Rectangle b = box(0, j);
        if (on) DrawRectangle(b.x, g.y, cw, headH, mix(TH->bar, TH->text, 0.12f));
        else if (j % everyJ != 0) continue;
        std::string t = j < m ? std::to_string(j + 1) : "end";
        if (j < m && cw >= 90) t = fitText(t + "   " + s.dispB[j], cw - 12, UI - 2);
        txt(t, b.x + (cw - txtW(t, UI - 2)) / 2, g.y + 7, on ? TH->text : TH->dim, UI - 2);
    }
    EndScissorMode();
    txt("Code", g.x + 12, g.y + 6, TH == &DARK_THEME ? WHITE : BLACK, UI - 1, true);
    if (vBar) DrawRectangle(V.x + V.width, g.y, BAR, headH, TH->bar);
    if (vBar && (hBar || codeBar)) DrawRectangle(V.x + V.width, V.y + V.height, BAR, BAR, TH->gutter);
    if (codeBar && !hBar) DrawRectangle(V.x, V.y + V.height, V.width, BAR, TH->gutter);
    if (hBar && !codeBar) DrawRectangle(g.x, V.y + V.height, headW, BAR, TH->gutter);
    DrawRectangle(g.x, V.y - 1, g.width, 1, TH->border);
    DrawRectangle(V.x - 1, g.y, split || onSplit ? 2 : 1, g.height, split || onSplit ? TH->accent : TH->border);

    // ---- a box beside the cell explains the step, or the cell under the mouse ----
    auto num = [](int v) { return std::to_string(v); };
    auto at = [&](int i, int j) { return std::to_string(s.table.at(i, j)); };
    auto value = [&](int i, int j) -> std::string {
        if (i == n || j == m) return "No lines left on one side: 0";
        if (!known(i, j)) return "Not filled yet";
        if (same(i, j)) return "Same line: 1 + " + at(i + 1, j + 1) + " (diagonal) = " + at(i, j);
        return "Different: the larger of " + at(i + 1, j) + " (below) and " + at(i, j + 1) + " (right) = " + at(i, j);
    };
    auto note = [&](int i, int j, const std::string& what, float x, float y, bool above) {
        auto line = [&](const char* side, int k, const std::vector<std::string>& lines) {
            if (k >= (int)lines.size()) return std::string(side) + ": end of file";
            const size_t from = lines[k].find_first_not_of(' ');
            return std::string(side) + " " + num(k + 1) + ": " + (from == std::string::npos ? "(empty line)" : lines[k].substr(from));
        };
        const std::string l1 = line("Old", i, s.dispA), l2 = line("New", j, s.dispB);
        const std::string a = fitText(l1, 420), b = fitText(l2, 420);
        const float w = std::max({txtW(a), txtW(b), txtW(what)}) + 24, h = 70;
        if (walked > 0 && above && x + w + 6 > V.x + V.width) { x = box(i, j).x - w - 10; y += ch + 8; }   // the path is above and to the left
        else if (above && y - h - 10 >= V.y) y -= h + 10;
        else y += above ? 2 * ch + 10 : 0;
        x = std::clamp(x, V.x + 6, std::max(V.x + 6, V.x + V.width - w - 6));
        y = std::clamp(y, V.y + 6, std::max(V.y + 6, V.y + V.height - h - 6));
        roundedBox(Rectangle{x, y, w, h}, 0.12f, TH->panel, TH->border);
        txt(a, x + 12, y + 7, TH->delFg);
        txt(b, x + 12, y + 26, TH->addFg);
        txt(what, x + 12, y + 45, TH->text);
    };
    if (hover) note(hi, hj, value(hi, hj), mp.x + 18, mp.y + 18, false);
    else if (shown == 0) {
        const std::string t = "Press Play. Each cell counts the lines that can still be kept from there to the end.";
        const std::string f = fitText(t, V.width - 60);
        const float w = txtW(f) + 32;
        const Rectangle r{V.x + (V.width - w) / 2, V.y + V.height / 2 - 20, w, 40};
        roundedBox(r, 0.2f, TH->panel, TH->border);
        txt(f, r.x + 16, r.y + (40 - UI) / 2, TH->text);
    } else if (shown < total && (!s.fill.playing || s.fill.speed <= 5)) {
        const Rectangle b = box(ci, cj);
        if (b.x + cw > V.x && b.y + ch > V.y && b.x < V.x + V.width && b.y < V.y + V.height) {
            std::string t = value(ci, cj);
            if (walked > 0) {
                const diff::Op op = s.tablePath[walked - 1].op;
                if (op == diff::Op::Keep) t = "Same line: keep it and go diagonally";
                else if (op == diff::Op::Delete) t = "Delete the Old line: go down" + (cj < m ? " (" + at(ci + 1, cj) + " below, " + at(ci, cj + 1) + " right)" : std::string());
                else t = "Insert the New line: go right" + (ci < n ? " (" + at(ci, cj + 1) + " right, " + at(ci + 1, cj) + " below)" : std::string());
            }
            note(ci, cj, t, walked > 0 ? b.x + cw + 10 : b.x, b.y, true);
        }
    }
}

// ======================= benchmark tab =======================
static const int BENCH_LINES[] = {250, 500, 1000, 1500, 2000, 3000, 4000};      // with 20 edits
static const int BENCH_EDITS[] = {10, 100, 250, 500, 1000, 1500, 2000, 3000};   // on 2,000 lines
static const int BENCH_FIXED_EDITS = 20, BENCH_FIXED_LINES = 2000;
static const char* const BENCH_NAMES[] = {"Myers", "Patience", "LCS DP"};
static Color benchColor(int k) {                        // checked for colour blindness on both backgrounds
    static const Color dark[] = {{23, 180, 127, 255}, {79, 143, 240, 255}, {208, 138, 30, 255}};
    static const Color light[] = {{15, 154, 108, 255}, {47, 111, 214, 255}, {184, 115, 10, 255}};
    return (TH == &DARK_THEME ? dark : light)[k];
}
static std::string fmtMs(double ms) {
    char b[32];
    snprintf(b, sizeof b, ms < 1 ? "%.3f" : (ms < 100 ? "%.2f" : "%.0f"), ms);
    return b;
}
static std::string fmtAxis(double v) {
    char b[32];
    snprintf(b, sizeof b, "%g", v);
    return b;
}

// One measurement per frame, so the window stays responsive. Every value is the median of several runs
// on the same input. Giving the lines their IDs is not included: all three need it.
static void benchStep(App& s) {
    Bench& q = s.bench;
    if (q.running < 0) return;
    auto& rows = q.rows[q.running];
    const int count = q.running == 0 ? (int)std::size(BENCH_LINES) : (int)std::size(BENCH_EDITS);
    const int at = q.step / 3, k = q.step % 3;
    if (at >= count) { q.running = -1; q.a.clear(); q.b.clear(); return; }
    try {
        if (k == 0) {
            BenchRow row{q.running == 0 ? BENCH_LINES[at] : BENCH_FIXED_LINES, q.running == 0 ? BENCH_FIXED_EDITS : BENCH_EDITS[at], 0, {-1, -1, -1}};
            std::mt19937 rng(1000 + at);                // the same input every time
            q.a = diff::randomIds(row.lines, rng);
            q.b = diff::mutateIds(q.a, row.edits, rng);
            rows.push_back(row);
        }
        std::vector<double> times;
        double sum = 0;
        while (times.size() < 3 || (times.size() < 15 && sum < 10)) {
            const auto t0 = std::chrono::steady_clock::now();
            const diff::Result r = k == 0 ? diff::myers(q.a, q.b) : (k == 1 ? diff::patience(q.a, q.b) : diff::dp(q.a, q.b));
            times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            sum += times.back();
            if (k == 0) rows.back().D = r.D;
        }
        std::sort(times.begin(), times.end());
        rows.back().ms[k] = times[times.size() / 2];
        q.step++;
    } catch (std::bad_alloc&) { q.running = -1; rows.clear(); showToast(s, "Not enough memory for the benchmark."); }
}
static void saveBench(App& s) {
    std::string out = "experiment,lines,edits,shortest_script,myers_ms,patience_ms,lcs_dp_ms\n";
    char b[160];
    for (int e = 0; e < 2; e++)
        for (auto& r : s.bench.rows[e]) {
            snprintf(b, sizeof b, "%s,%d,%d,%d,%.4f,%.4f,%.4f\n", e == 0 ? "file size" : "number of edits", r.lines, r.edits, r.D, r.ms[0], r.ms[1], r.ms[2]);
            out += b;
        }
    try { diff::writeFile("benchmark.csv", out); showToast(s, "Saved benchmark.csv to the working directory."); }
    catch (std::exception& e) { showToast(s, std::string("Save failed: ") + e.what()); }
}

static void drawBench(App& s, Rectangle area) {
    Bench& q = s.bench;
    benchStep(s);
    const Vector2 mp = GetMousePosition();

    // ---- controls ----
    DrawRectangleRec(area, TH->bg);
    DrawRectangle(area.x, area.y, area.width, CTRL_H, TH->bar);
    DrawRectangle(area.x, area.y + CTRL_H - 1, area.width, 1, TH->border);
    const float y = area.y + (CTRL_H - BTN_H) / 2;
    const std::vector<std::string> tabs = {"File size", "Number of edits"};
    const int to = segmented(area.x + 14, area.y + (CTRL_H - 34) / 2, tabs, q.which);
    if (to >= 0 && q.running < 0) q.which = to;
    float x = area.x + 14 + segmentedW(tabs, 16) + 12;
    const auto& rows = q.rows[q.which];
    const bool busy = q.running >= 0;
    if (iconBtn(Rectangle{x, y, ICON_BTN_W, BTN_H}, busy ? drawHourglass : rows.empty() ? drawPlay : drawRunAgain,
                busy ? "Running..." : rows.empty() ? "Run benchmark (Space)" : "Run benchmark again (Space)", !busy && rows.empty(), !busy) ||
        (!busy && keyP(KEY_SPACE))) {
        q.rows[q.which].clear();
        q.running = q.which; q.step = 0;
    }
    x += ICON_BTN_W + 16;
    if (checkbox(x, area.y + (CTRL_H - 16) / 2, "Log scale", q.logScale)) q.logScale = !q.logScale;
    if (iconBtn(Rectangle{area.x + area.width - 14 - ICON_BTN_W, y, ICON_BTN_W, BTN_H}, drawSave, "Save CSV", false, !busy && (!q.rows[0].empty() || !q.rows[1].empty()))) saveBench(s);

    // ---- title and legend ----
    const bool bySize = q.which == 0;
    float ty = area.y + CTRL_H + 12;
    txt(bySize ? "Time in ms by file size, with 20 edits" : "Time in ms by number of edits, on 2,000 lines", area.x + 20, ty, TH->text, UI + 1, true);
    float lx = area.x + area.width - 20;
    for (int k = 2; k >= 0; k--) {
        const float right = lx;
        lx -= txtW(BENCH_NAMES[k]) + 20;
        const Rectangle item{lx - 7, ty - 4, right - lx + 14, 26};
        const bool hot = hovered(item);
        if (hot) {
            roundedBox(item, 0.3f, TH->btnHot, TH->btnHot);
            gTip = q.hidden[k] ? "Show this line" : "Hide this line";
            gTipAt = mp;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {             // one line always stays
                q.hidden[k] = !q.hidden[k];
                if (q.hidden[0] && q.hidden[1] && q.hidden[2]) q.hidden[k] = false;
            }
        }
        txt(BENCH_NAMES[k], lx + 20, ty, q.hidden[k] ? Fade(TH->dim, 0.45f) : TH->text);
        DrawRectangle(lx, ty + 7, 14, 3, q.hidden[k] ? TH->border : benchColor(k));
        lx -= 18;
    }
    const float tableW = 350;
    const Rectangle body{area.x, ty + 30, area.width, area.y + area.height - ty - 30};
    if (rows.empty()) {
        const std::string t = "Press Play to time the three algorithms on generated files. It takes a few seconds.";
        txt(t, body.x + (body.width - txtW(t)) / 2, body.y + body.height / 2 - 20, TH->dim);
        return;
    }

    // ---- chart ----
    const Rectangle P{body.x + 64, body.y + 8, body.width - tableW - 64 - 92, body.height - 8 - 50};
    double maxMs = 1e-3, minMs = 1e9;
    for (auto& r : rows) for (int k = 0; k < 3; k++) if (const double v = r.ms[k]; v >= 0 && !q.hidden[k]) { maxMs = std::max(maxMs, v); minMs = std::min(minMs, std::max(v, 1e-4)); }
    auto xOf = [&](const BenchRow& r) { return bySize ? r.lines : r.edits; };
    const double maxX = bySize ? BENCH_LINES[std::size(BENCH_LINES) - 1] : BENCH_EDITS[std::size(BENCH_EDITS) - 1];
    auto nice = [](double top, int parts) {                            // a round step: 1, 2 or 5 times a power of ten
        const double raw = top / parts, p10 = std::pow(10.0, std::floor(std::log10(raw)));
        for (double f : {1.0, 2.0, 5.0}) if (raw <= f * p10) return f * p10;
        return 10 * p10;
    };
    const double step = nice(maxMs, 5), topMs = std::ceil(maxMs / step) * step;
    const double lo = std::floor(std::log10(minMs)), hiExp = std::max(lo + 1, std::ceil(std::log10(maxMs)));
    auto X = [&](double v) { return P.x + (float)(v / maxX) * P.width; };
    auto Y = [&](double ms) {
        const double f = q.logScale ? (std::log10(std::max(ms, 1e-4)) - lo) / (hiExp - lo) : ms / topMs;
        return P.y + P.height * (1 - (float)f);
    };
    auto yTick = [&](double v) {
        const std::string l = fmtAxis(v);
        DrawRectangle(P.x, Y(v), P.width, 1, TH->grid);
        txt(l, P.x - 8 - txtW(l, UI - 2), Y(v) - 8, TH->dim, UI - 2);
    };
    if (q.logScale) for (double e = lo; e <= hiExp + 0.1; e++) yTick(std::pow(10.0, e));
    else for (int i = 0; i * step <= topMs * 1.001; i++) yTick(i * step);
    txt("ms", P.x - 8 - txtW("ms", UI - 2), P.y + P.height + 8, TH->dim, UI - 2);
    for (double v = 0; v <= maxX; v += 1000) {
        const std::string l = v >= 1000 ? fmtAxis(v / 1000) + ",000" : "0";
        txt(l, X(v) - txtW(l, UI - 2) / 2, P.y + P.height + 8, TH->dim, UI - 2);
    }
    const std::string xName = bySize ? "lines in each file" : "edits";
    txt(xName, P.x + (P.width - txtW(xName, UI - 2)) / 2, P.y + P.height + 26, TH->dim, UI - 2);

    int hot = -1;                                                      // the measured x nearest to the mouse
    if (!gBlock && CheckCollisionPointRec(mp, Rectangle{P.x - 10, P.y, P.width + 20, P.height}))
        for (int i = 0; i < (int)rows.size(); i++)
            if (hot < 0 || std::abs(X(xOf(rows[i])) - mp.x) < std::abs(X(xOf(rows[hot])) - mp.x)) hot = i;

    // ---- table of the same numbers ----
    const float tx = body.x + body.width - tableW, rowH = std::min(26.0f, (body.height - 12) / (std::size(BENCH_EDITS) + 1));
    const float cols[] = {64, 136, 204, 274, 334};                      // right edges
    const std::string heads[] = {bySize ? "Lines" : "Edits", "Script", "Myers", "Patience", "LCS DP"};
    for (int k = 0; k < 5; k++) txt(heads[k], tx + cols[k] - txtW(heads[k], UI - 2, true), body.y, TH->dim, UI - 2, true);
    DrawRectangle(tx + 10, body.y + rowH - 5, tableW - 26, 1, TH->border);
    for (int i = 0; i < (int)rows.size(); i++) {
        const float ry = body.y + rowH * (i + 1);
        const Rectangle line{tx + 10, ry - 4, tableW - 26, rowH};
        if (!gBlock && CheckCollisionPointRec(mp, line)) hot = i;
        if (hot == i) DrawRectangleRec(line, TH->btn);
        const std::string v[] = {std::to_string(xOf(rows[i])), std::to_string(rows[i].D), fmtMs(rows[i].ms[0]), fmtMs(rows[i].ms[1]), fmtMs(rows[i].ms[2])};
        for (int k = 0; k < 5; k++)
            if (k < 2 || rows[i].ms[k - 2] >= 0) txt(v[k], tx + cols[k] - txtW(v[k], UI - 1), ry, TH->text, UI - 1);
    }

    // ---- lines, points, and a name at the end of each line ----
    if (hot >= 0) DrawRectangle(X(xOf(rows[hot])), P.y, 1, P.height, TH->dim);
    std::vector<std::pair<float, int>> ends;
    float endX = P.x;
    // Where Myers runs right behind patience, it is drawn wider so that its colour shows on both sides.
    bool together = !q.hidden[0] && !q.hidden[1];
    for (auto& r : rows) if (r.ms[1] >= 0 && std::abs(Y(r.ms[0]) - Y(r.ms[1])) > 5) together = false;
    for (int k = 0; k < 3; k++) {
        if (q.hidden[k]) continue;
        const bool wide = together && k == 0, onTop = together && k == 1;
        Vector2 from{0, 0};
        bool any = false;
        for (auto& r : rows) {
            if (r.ms[k] < 0) continue;
            const Vector2 pt{X(xOf(r)), Y(r.ms[k])};
            if (any) DrawLineEx(from, pt, wide ? 8 : 2, benchColor(k));
            from = pt; any = true;
        }
        for (auto& r : rows) {
            if (r.ms[k] < 0) continue;
            if (!wide && !onTop) DrawCircle(X(xOf(r)), Y(r.ms[k]), 6, TH->bg);   // ring, so crossing lines stay readable
            DrawCircle(X(xOf(r)), Y(r.ms[k]), wide ? 7 : 4, benchColor(k));
        }
        if (any) { ends.push_back({from.y, k}); endX = std::max(endX, from.x); }
    }
    std::sort(ends.begin(), ends.end());
    for (size_t i = ends.size(); i-- > 0;) {                            // from the bottom up, without overlaps
        float ey = std::min(ends[i].first, P.y + P.height);
        if (i + 1 < ends.size()) ey = std::min(ey, ends[i + 1].first - 17);
        ends[i].first = ey;
        DrawRectangle(endX + 12, ey - 1, 8, 3, benchColor(ends[i].second));
        txt(BENCH_NAMES[ends[i].second], endX + 24, ey - 8, TH->text, UI - 2);
    }
    if (hot >= 0 && mp.x < tx) {
        const BenchRow& r = rows[hot];
        roundedBox(Rectangle{mp.x + 16, std::min(mp.y, P.y + P.height - 92), 210, 92}, 0.12f, TH->panel, TH->border);
        float hy = std::min(mp.y, P.y + P.height - 92) + 8;
        txt(bySize ? std::to_string(r.lines) + " lines" : std::to_string(r.edits) + " edits", mp.x + 28, hy, TH->text, UI - 1, true);
        for (int k = 0; k < 3; k++) {
            hy += 20;
            if (r.ms[k] < 0) continue;                                 // hidden lines keep their numbers
            DrawRectangle(mp.x + 28, hy + 7, 12, 3, benchColor(k));
            txt(BENCH_NAMES[k], mp.x + 48, hy, TH->dim, UI - 1);
            const std::string v = fmtMs(r.ms[k]) + " ms";
            txt(v, mp.x + 214 - txtW(v, UI - 1), hy, TH->text, UI - 1);
        }
    }
}

// ======================= chrome: header, toolbar, status bar =======================
static void drawEmpty(App& s, Rectangle area) {
    const float cw = 560, ch = 250;
    Rectangle c{area.x + (area.width - cw) / 2, area.y + (area.height - ch) / 2, cw, ch};
    roundedBox(c, 0.05f, TH->panel, TH->border);
    drawLogo(Rectangle{c.x + cw / 2 - 28, c.y + 22, 56, 56});
    const std::string sub = "Compare two files. Drag and drop them here, or pick them below.";
    txt(sub, c.x + (cw - txtW(sub)) / 2, c.y + 94, TH->dim);
    for (int i = 0; i < 2; i++) {
        const std::string& p = i == 0 ? s.pathA : s.pathB;
        std::string label = std::string(i == 0 ? "Old: " : "New: ") + (p.empty() ? "Open file..." : fitText(GetFileName(p.c_str()), 170));
        if (button(Rectangle{c.x + 30 + i * 260.0f, c.y + 134, 240, 44}, label, !p.empty())) s.pendingOpen = i;
    }
    const std::string hint = "The old version goes on the left, the new version on the right.   H: shortcuts";
    txt(hint, c.x + (cw - txtW(hint, UI - 2)) / 2, c.y + 204, TH->dim, UI - 2);
}

static void drawChrome(App& s, float W) {
    // ---- row 1: brand + options ----
    DrawRectangle(0, 0, W, HEAD_H, TH->bar);
    Rectangle lg{14, (HEAD_H - 32) / 2, 32, 32};
    roundedBox(lg, 0.28f, TH->btn, TH->border);
    drawLogo(inset(lg, 3));
    float x = lg.x + 32 + 10;
    const float ty = (HEAD_H - 22) / 2 - 2;
    txt("Diff", x, ty, TH->text, 22, true);
    float w1 = txtW("Diff", 22, true);
    txt("++", x + w1, ty, TH->accent, 22, true);

    float rx = W - 14;
    {   // Export .patch
        const std::string t = "Export .patch";
        float w = 12 + 18 + 8 + txtW(t) + 14;
        Rectangle r{rx - w, (HEAD_H - 32) / 2, w, 32};
        rx -= w + 10;
        bool hot = hovered(r, s.loaded);
        roundedBox(r, 0.25f, hot ? TH->btnHot : TH->bar, TH->border);
        Color c = s.loaded ? TH->text : TH->dim;
        drawDownload(Rectangle{r.x + 12, r.y + 7, 18, 18}, c);
        txt(t, r.x + 12 + 18 + 8, r.y + (32 - UI) / 2, c);
        if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) exportPatch(s);
    }
    {   // Hide unchanged lines
        const std::string t = "Hide unchanged lines";
        float w = txtW(t) + 28;
        Rectangle r{rx - w, (HEAD_H - 32) / 2, w, 32};
        rx -= w + 14;
        if (button(r, t, s.hideSame)) toggleHide(s);
    }
    {   // Ignore whitespace
        const std::string t = "Ignore whitespace";
        float w = checkboxW(t);
        rx -= w + 4;
        if (checkbox(rx, (HEAD_H - 16) / 2, t, s.ignoreWS)) toggleWhitespace(s);
    }
    {   // algorithm
        const float bw = iconSegmentedW(2);
        rx -= bw + 16;
        const int to = iconSegmented(rx, (HEAD_H - 34) / 2, {drawMyersIcon, drawPatienceIcon},
                                     {"Myers diff (A to switch)", "Patience diff (A to switch)"}, s.algo);
        if (to >= 0) setAlgo(s, to);
    }

    // ---- row 2: view tabs on the left; file actions, help and theme on the right ----
    const float y2 = HEAD_H;
    DrawRectangle(0, y2, W, TOOL_H, TH->bar);
    DrawRectangle(0, y2 + TOOL_H - 1, W, 1, TH->border);
    x = 14;
    const int to = segmented(x, y2 + (TOOL_H - 34) / 2, {"Diff view", "Edit graph", "LCS table", "Benchmark"}, s.tab);
    if (to >= 0) { setEditing(s, false); s.tab = to; }
    float rx2 = W - 14;
    {   // theme switch: a sun and a moon, the knob slides to the one in use
        static float knob = 1;                                         // 0 = light, 1 = dark
        const bool dark = TH == &DARK_THEME;
        knob = approach(knob, dark ? 1.0f : 0.0f, 0.18f);
        Rectangle r{rx2 - 68, y2 + (TOOL_H - 32) / 2, 68, 32};
        rx2 = r.x - 10;
        const bool hot = hovered(r);
        roundedBox(r, 1.0f, hot ? TH->btnHot : TH->btn, TH->border);
        const float cy = r.y + 16, sunX = r.x + 17, moonX = r.x + 51;
        const float kx = sunX + (moonX - sunX) * ease(knob);
        DrawCircle(kx, cy, 12.5f, TH->accent);
        auto under = [&](float ix) { return std::clamp(1 - std::abs(kx - ix) / 17, 0.0f, 1.0f); };   // knob behind the icon?
        drawSun(sunX, cy, 3.6f, blend(TH->dim, TH->onAccent, under(sunX)));
        drawMoon(moonX - 1, cy + 1, 5.2f, blend(TH->dim, TH->onAccent, under(moonX)));
        if (hot) { gTip = dark ? "Dark theme. Click for light." : "Light theme. Click for dark."; gTipAt = GetMousePosition(); }
        if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) TH = dark ? &LIGHT_THEME : &DARK_THEME;
    }
    {   // Swap / Reload / help
        const bool both = bothPaths(s);
        auto place = [&](float w) {                                    // next free spot, from the right
            const Rectangle r{rx2 - w, y2 + (TOOL_H - 32) / 2, w, 32};
            rx2 = r.x - 8;
            return r;
        };
        if (button(place(txtW("?") + 26), "?")) s.help = true;
        if (iconBtn(place(ICON_BTN_W), drawReload, "Reload files (F5)", false, both)) reload(s);
        if (iconBtn(place(ICON_BTN_W), drawSwap, "Swap files (S)", false, both)) swapFiles(s);
    }
}

static void drawStatus(App& s, float W, float H) {
    const float y = H - STATUS_H;
    DrawRectangle(0, y, W, STATUS_H, TH->bar);
    DrawRectangle(0, y, W, 1, TH->border);
    const float fz = UI - 1, ty = y + (STATUS_H - fz) / 2;
    if (!s.loaded) { txt("No files loaded", 14, ty, TH->dim, fz); return; }
    char b[96];
    // right: index of changes + added/removed lines
    float rx = W - 14;
    const int N = (int)s.blocks.size();
    std::string idx;
    if (s.tab == 0) {
        if (N > 0 && s.cur < 0) snprintf(b, sizeof b, "%d change%s", N, N == 1 ? "" : "s");
        else snprintf(b, sizeof b, "Change %d / %d", N ? s.cur + 1 : 0, N);
    } else snprintf(b, sizeof b, "%d change%s", N, N == 1 ? "" : "s");
    idx = b;
    rx -= txtW(idx, fz, true);
    txt(idx, rx, ty, TH->text, fz, true);
    rx -= 14;
    DrawRectangle(rx, y + 8, 1, STATUS_H - 16, TH->border);
    rx -= 14;
    std::string del = "-" + std::to_string(s.delCount), add = "+" + std::to_string(s.addCount);
    rx -= txtW(del, fz, true);
    txt(del, rx, ty, TH->delFg, fz, true);
    rx -= txtW(add, fz, true) + 8;
    txt(add, rx, ty, TH->addFg, fz, true);
    rx -= 8 + 5 * 9 + 4 * 2;                                              // 5-square diffstat bar
    int tot = s.addCount + s.delCount, g5 = tot ? (int)std::lround(5.0 * s.addCount / tot) : 0;
    if (tot && s.addCount > 0 && g5 == 0) g5 = 1;
    if (tot && s.delCount > 0 && g5 == 5) g5 = 4;
    for (int i = 0; i < 5; i++)
        DrawRectangle(rx + i * 11, y + (STATUS_H - 9) / 2, 9, 9, tot == 0 ? TH->border : (i < g5 ? TH->addFg : TH->delFg));

    // left: compute times, the chosen algorithm first, as many as fit
    struct Item { std::string label; double ms; std::string note; Color tone; };
    Item my{"Myers O(ND):", s.myersMs, "", TH->dim}, pat{"Patience:", s.patienceMs, "", TH->dim}, lcs{"LCS DP O(NM):", s.dpMs, "", TH->dim};
    if (s.dpMs < 0) lcs.note = "skipped (input too large)";
    else if (s.myersD >= 0) { const bool same = s.dpD == s.myersD; lcs.note = same ? "(same result)" : "(MISMATCH)"; if (!same) lcs.tone = TH->delFg; }
    const int best = s.myersD >= 0 ? s.myersD : s.dpD;                     // length of the shortest script, if known
    if (best >= 0 && s.patienceD >= 0) pat.note = s.patienceD == best ? "(same length)" : "(" + std::to_string(s.patienceD - best) + " edits longer)";
    float x = 14;
    DrawCircle(x + 4, y + STATUS_H / 2, 3.5f, TH->accent);
    x += 16;
    bool firstItem = true;
    for (const Item& it : s.algo == 0 ? std::vector<Item>{my, lcs, pat} : std::vector<Item>{pat, my, lcs}) {
        if (it.ms < 0 && it.note.empty()) continue;
        snprintf(b, sizeof b, "%.3f ms", it.ms);
        const std::string v = it.ms < 0 ? "" : b;
        const float lw = txtW(it.label, fz) + 6, vw = v.empty() ? 0 : txtW(v, fz, true) + 8, nw = it.note.empty() ? 0 : txtW(it.note, fz - 1);
        if (x + (firstItem ? 0 : 28) + lw + vw + nw > rx - 16) break;
        if (!firstItem) { DrawRectangle(x + 13, y + 8, 1, STATUS_H - 16, TH->border); x += 28; }
        firstItem = false;
        txt(it.label, x, ty, TH->dim, fz);
        txt(v, x + lw, ty, TH->text, fz, true);
        txt(it.note, x + lw + vw, ty + 1, it.tone, fz - 1);
        x += lw + vw + nw;
    }
}

static void helpOverlay(float W, float H) {
    DrawRectangle(0, 0, W, H, Color{0, 0, 0, 140});
    static const char* KEYS[][2] = {
        {"Tab", "Next view (Shift: previous)"},
        {"O  /  Shift+O", "Open the Old / New file"},
        {"S", "Swap Old and New"},
        {"F5", "Reload both files"},
        {"E", "Export diff_output.patch"},
        {"C", "Hide / show unchanged lines"},
        {"Click in New", "Edit the text (Esc stops, Ctrl+Z / Y undo, redo)"},
        {"Ctrl+S", "Save the New file"},
        {"Ctrl+F, F3", "Find in both files, next result (Shift: previous)"},
        {"A", "Switch algorithm: Myers / patience"},
        {"W", "Ignore whitespace on / off"},
        {"T", "Light / dark theme"},
        {"N / P  (Diff)", "Next / previous change"},
        {"Wheel, arrows, PgUp / PgDn", "Scroll (Shift+wheel: sideways)"},
        {"Ctrl+wheel, Ctrl +/-", "Code text size"},
        {"Ctrl+Shift +/-", "Whole UI scale (default 1.5x)"},
        {"Space, R  (Graph, Table)", "Play / pause, reset"},
        {"Left / Right  (Graph, Table)", "Step back / forward (Shift: 25)"},
        {"I  (Graph)", "Lock / unlock the side panel"},
        {"Wheel, drag  (Graph)", "Zoom at the cursor, pan (Table: scroll, Ctrl+wheel zooms)"},
        {"+ / - / 0  (Graph, Table)", "Zoom in / out / fit"},
        {"H or F1, Esc", "Show / hide this help"},
    };
    const int cnt = (int)(sizeof KEYS / sizeof KEYS[0]);
    const float w = 600, lh = std::min(UI + 9, (H - 16 - 74) / cnt), h = 74 + cnt * lh;   // closer rows in a small window
    Rectangle r{(W - w) / 2, std::max(8.0f, (H - h) / 2), w, h};
    roundedBox(r, 0.04f, TH->panel, TH->border);
    txt("Shortcuts", r.x + 24, r.y + 18, TH->text, 22, true);
    for (int i = 0; i < cnt; i++) {
        float yy = r.y + 62 + i * lh;
        txt(KEYS[i][0], r.x + 24, yy, TH->accent, UI, true);
        txt(KEYS[i][1], r.x + 250, yy, TH->text);
    }
}

// "Save your changes?" - shown before anything that would discard them
static void confirmDialog(App& s, float W, float H) {
    DrawRectangle(0, 0, W, H, Color{0, 0, 0, 150});
    Rectangle r{(W - 480) / 2, (H - 170) / 2, 480, 170};
    roundedBox(r, 0.06f, TH->panel, TH->border);
    txt("Save your changes?", r.x + 24, r.y + 22, TH->text, 20, true);
    txt("Your edits to " + fitText(GetFileName(s.pathB.c_str()), 200) + " are not saved yet.", r.x + 24, r.y + 60, TH->dim);
    const bool blocked = gBlock;
    gBlock = GetTime() - s.confirmAt < 0.15;                           // ignore the click that opened the dialog
    const float y = r.y + r.height - 54;
    const bool save = iconBtn(Rectangle{r.x + 24, y, 48, 34}, drawSave, "Save (Enter)", true) || keyP(KEY_ENTER);
    const bool drop = button(Rectangle{r.x + 82, y, 110, 34}, "Don't save");
    const bool cancel = button(Rectangle{r.x + r.width - 24 - 90, y, 90, 34}, "Cancel") || keyP(KEY_ESCAPE);
    gBlock = blocked;
    const Act a = s.confirm;
    if (save) { s.confirm = Act::None; if (saveNew(s)) perform(s, a); }
    else if (drop) { s.confirm = Act::None; perform(s, a); }
    else if (cancel) s.confirm = Act::None;
}

// ======================= main =======================
int main(int argc, char** argv) {
    // The window used to start maximized with a minimum size larger than the screen, which left the
    // framebuffer at the old size (half-drawn, unresponsive UI until a resize). Now: create normally,
    // size it explicitly to the monitor, and only then set the minimum.
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);   // smooth curves and icons
    InitWindow(1280, 720, "Diff++");
    {
        const int mon = GetCurrentMonitor(), mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
        if (mw > 0 && mh > 0) {
            K = std::min(K, std::max(1.0f, mw / 960.0f));   // keep the default, shrink only on small screens
            const int w = (int)(mw * 0.97f), h = (int)(mh * 0.90f);
            SetWindowSize(w, h);
            SetWindowPosition((mw - w) / 2, std::max(0, (mh - h) / 3));
        }
        applyMinSize();
    }
    SetExitKey(KEY_NULL);                 // Esc closes the help overlay instead of the program
    SetTargetFPS(60);
    initFaces();

    {
        Image img = LoadImageFromMemory(".png", LOGO_PNG, LOGO_PNG_SIZE);
        gLogo = LoadTextureFromImage(img);
        UnloadImage(img);
        GenTextureMipmaps(&gLogo);
        SetTextureFilter(gLogo, TEXTURE_FILTER_TRILINEAR);              // smooth at any UI scale
    }

    App app;
    const std::vector<std::string> args = utf8Args(argc, argv);
    if (args.size() >= 3) { app.pathA = args[1]; app.pathB = args[2]; load(app, args[1], args[2]); }

    while (!app.quit) {
        refreshGlyphs();                  // characters first met last frame
        if (WindowShouldClose()) {
            if (app.loaded && app.ed.dirty()) request(app, Act::Quit);
            else break;
        }
        gHot = gBeam = gResize = false;
        gTip.clear();
        gBlock = app.help || app.guide || app.confirm != Act::None;

        if (app.pendingOpen >= 0) { int slot = app.pendingOpen; app.pendingOpen = -1; openSlot(app, slot); }

        if (IsFileDropped()) {
            FilePathList f = LoadDroppedFiles();
            const std::vector<std::string> files(f.paths, f.paths + f.count);
            UnloadDroppedFiles(f);
            if (app.confirm == Act::None) dropFiles(app, files);
        }

        if (app.diffAt > 0 && (GetTime() >= app.diffAt || app.tab == 1 || app.tab == 2)) flushDiff(app);   // a delayed diff is due

        if (app.confirm != Act::None) {}                                  // the dialog handles its own keys
        else if (app.guide) {
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_H) || IsKeyPressed(KEY_F1) ||
                IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) app.guide = false;
        } else if (app.help) {
            if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_F1) || IsKeyPressed(KEY_ESCAPE) ||
                IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) app.help = false;
        } else {
            if (ctrlDown() && shiftDown() && (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD))) {
                K = std::min(K + 0.25f, maxScale());
                applyMinSize();
            }
            if (ctrlDown() && shiftDown() && (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT))) {
                K = std::max(K - 0.25f, 1.0f);
                applyMinSize();
            }
            if (IsKeyPressed(KEY_S) && ctrlDown() && !altDown()) saveNew(app);
            if (IsKeyPressed(KEY_F5)) reload(app);
            if (IsKeyPressed(KEY_F1)) app.help = true;
            if (IsKeyPressed(KEY_F) && ctrlDown() && !altDown()) openFind(app);
            if (IsKeyPressed(KEY_F3)) { if (app.finding) goToHit(app, app.findCur + (shiftDown() ? -1 : 1)); else openFind(app); }
            if (app.finding && app.tab == 0 && !app.editing && IsKeyPressed(KEY_ESCAPE)) closeFind(app);
            else if (app.editing) { if (IsKeyPressed(KEY_ESCAPE)) setEditing(app, false); }
            else if (!ctrlDown() && !(app.findFocus && app.tab == 0)) {                                       // single-letter shortcuts, off while typing
                if (IsKeyPressed(KEY_TAB)) app.tab = (app.tab + (shiftDown() ? 3 : 1)) % 4;
                if (IsKeyPressed(KEY_A)) setAlgo(app, 1 - app.algo);
                if (IsKeyPressed(KEY_I) && app.tab == 1) { app.panelPinned = !app.panelPinned; app.panelHold = 0; }
                if (IsKeyPressed(KEY_H)) app.help = true;
                if (IsKeyPressed(KEY_E)) exportPatch(app);
                if (IsKeyPressed(KEY_T)) TH = (TH == &DARK_THEME) ? &LIGHT_THEME : &DARK_THEME;
                if (IsKeyPressed(KEY_O)) { if (shiftDown()) request(app, Act::OpenNew); else app.pendingOpen = 0; }
                if (IsKeyPressed(KEY_S)) swapFiles(app);
                if (IsKeyPressed(KEY_C)) toggleHide(app);
                if (IsKeyPressed(KEY_W)) toggleWhitespace(app);
            }
        }

        const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
        const float top = HEAD_H + TOOL_H;
        BeginDrawing();
        ClearBackground(TH->bg);
        const bool status = app.tab != 2 || !app.loaded;                  // the LCS table uses the full height
        Rectangle content{0, top, W, H - top - (status ? STATUS_H : 0)};
        if (app.tab == 3) drawBench(app, content);
        else if (!app.loaded) drawEmpty(app, content);
        else if (app.tab == 1) drawGraph(app, content);
        else if (app.tab == 2) drawTable(app, content);
        else {
            if (app.finding) {
                drawFindBar(app, Rectangle{0, top, W, FIND_H});
                if (app.finding) { content.y += FIND_H; content.height -= FIND_H; }
            }
            drawDiff(app, content);
        }
        drawChrome(app, W);
        if (status) drawStatus(app, W, H);

        if (GetTime() < app.toastUntil && !app.toast.empty()) {          // transient message
            float w = txtW(app.toast) + 36;
            Rectangle r{(W - w) / 2, H - STATUS_H - 52, w, 36};
            roundedBox(r, 0.3f, TH->panel, TH->border);
            txt(app.toast, r.x + 18, r.y + (36 - UI) / 2, TH->text);
        }
        if (app.help) helpOverlay(W, H);
        if (app.guide) drawGuide(W, H);
        if (app.confirm != Act::None) confirmDialog(app, W, H);
        if (!gTip.empty()) {                                              // icon-button tooltip
            float w = txtW(gTip, UI - 1) + 18;
            float tx = std::min(gTipAt.x + 14, W - w - 6), ty = gTipAt.y + 22;
            roundedBox(Rectangle{tx, ty, w, 26}, 0.3f, TH->panel, TH->border);
            txt(gTip, tx + 9, ty + (26 - (UI - 1)) / 2, TH->text, UI - 1);
        }
        EndDrawing();
        SetMouseCursor(gResize ? MOUSE_CURSOR_RESIZE_EW : gHot ? MOUSE_CURSOR_POINTING_HAND : (gBeam ? MOUSE_CURSOR_IBEAM : MOUSE_CURSOR_DEFAULT));
    }
    for (auto* l : {&gMatchLayer, &gPointLayer}) if (l->tex.id) UnloadTexture(l->tex);
    UnloadTexture(gLogo);
    unloadFaces();
    CloseWindow();
}