// gui.cpp - Diff++ : raylib front end (diff view + animated edit graph).
// Uses diff.hpp unchanged. The native file dialog lives in filedialog.cpp.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include "raylib.h"
#include "diff.hpp"

std::string pickFile(const char* title);   // filedialog.cpp

// ======================= UI scale =======================
// All layout is written in "logical" pixels. These wrappers multiply every draw call,
// mouse position and screen size by K, so the whole UI scales uniformly (default 2x).
static float K = 1.5f;
static Rectangle wScale(Rectangle r) { return Rectangle{r.x * K, r.y * K, r.width * K, r.height * K}; }
static void wDrawRectangle(float x, float y, float w, float h, Color c) { DrawRectangleRec(wScale(Rectangle{x, y, w, h}), c); }
static void wDrawRectangleRec(Rectangle r, Color c) { DrawRectangleRec(wScale(r), c); }
static void wDrawRectangleRounded(Rectangle r, float rn, int seg, Color c) { DrawRectangleRounded(wScale(r), rn, seg, c); }
static void wDrawLineEx(Vector2 a, Vector2 b, float t, Color c) { DrawLineEx(Vector2{a.x * K, a.y * K}, Vector2{b.x * K, b.y * K}, t * K, c); }
static void wDrawCircle(float x, float y, float r, Color c) { DrawCircle((int)(x * K), (int)(y * K), r * K, c); }
static void wBeginScissorMode(float x, float y, float w, float h) { BeginScissorMode((int)(x * K), (int)(y * K), (int)(w * K), (int)(h * K)); }
static void wDrawTextEx(Font f, const char* t, Vector2 p, float size, float sp, Color c) { DrawTextEx(f, t, Vector2{p.x * K, p.y * K}, size * K, sp * K, c); }
static Vector2 wMeasureTextEx(Font f, const char* t, float size, float sp) { Vector2 v = MeasureTextEx(f, t, size * K, sp * K); return Vector2{v.x / K, v.y / K}; }
static Vector2 wGetMousePosition() { Vector2 v = GetMousePosition(); return Vector2{v.x / K, v.y / K}; }
static float wGetScreenWidth() { return GetScreenWidth() / K; }
static float wGetScreenHeight() { return GetScreenHeight() / K; }
#define DrawRectangle wDrawRectangle
#define DrawRectangleRec wDrawRectangleRec
#define DrawRectangleRounded wDrawRectangleRounded
#define DrawLineEx wDrawLineEx
#define DrawCircle wDrawCircle
#define BeginScissorMode wBeginScissorMode
#define DrawTextEx wDrawTextEx
#define MeasureTextEx wMeasureTextEx
#define GetMousePosition wGetMousePosition
#define GetScreenWidth wGetScreenWidth
#define GetScreenHeight wGetScreenHeight

// ======================= theme =======================
struct Theme {
    Color bg, bar, panel, gutter, text, dim, border, accent, onAccent, btn, btnHot,
          delBg, delFg, delHi, addBg, addFg, addHi, empty, hatch, grid, match, band, bandFg, warn,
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
    {26, 31, 40, 255},   {120, 160, 215, 255},{230, 170, 60, 255},
    {190, 140, 255, 255},{240, 170, 100, 255},{110, 126, 110, 255},{110, 205, 205, 255},
    {235, 125, 115, 255},{110, 170, 255, 255}};
static const Theme LIGHT_THEME{
    {246, 248, 251, 255},{255, 255, 255, 255},{255, 255, 255, 255},{236, 240, 245, 255},
    {32, 36, 46, 255},   {110, 118, 132, 255},{216, 222, 232, 255},{18, 166, 118, 255},
    {255, 255, 255, 255},{238, 241, 246, 255},{224, 229, 238, 255},
    {250, 226, 228, 255},{170, 40, 48, 255},  {244, 168, 174, 255},
    {219, 242, 232, 255},{16, 120, 84, 255},  {150, 222, 194, 255},
    {240, 243, 247, 255},{214, 220, 230, 255},{226, 230, 238, 255},{150, 156, 172, 255},
    {222, 235, 247, 255},{50, 96, 150, 255},  {200, 130, 20, 255},
    {120, 60, 200, 255}, {190, 90, 20, 255},  {110, 122, 134, 255},{0, 130, 140, 255},
    {185, 60, 50, 255},  {30, 100, 200, 255}};
static const Theme* TH = &DARK_THEME;

// ======================= globals and text helpers =======================
static const float UI = 15;                       // chrome font size (logical px)
static float fs = 18;                             // code font size (zoomable)
static Font gUI, gUIB, gCode;                     // chrome, chrome bold, monospace
static bool gHot = false;                         // a control is hovered -> hand cursor
static bool gBlock = false;                       // help overlay open: ignore other input
static std::string gTip;                          // tooltip of the hovered icon button
static Vector2 gTipAt{0, 0};
static const float HEAD_H = 48, TOOL_H = 44, STATUS_H = 30, PANE_H = 38;
static const int GRAPH_MAX = 1000;                // edit graph is drawn up to 1000 x 1000 lines

static float rowH() { return std::floor(fs * 1.55f); }
static void txt(const std::string& s, float x, float y, Color c, float size = UI, bool bold = false) {
    DrawTextEx(bold ? gUIB : gUI, s.c_str(), Vector2{x, y}, size, 0, c);
}
static float txtW(const std::string& s, float size = UI, bool bold = false) {
    return MeasureTextEx(bold ? gUIB : gUI, s.c_str(), size, 0).x;
}
static void ctxt(const std::string& s, float x, float y, Color c, float size) {
    DrawTextEx(gCode, s.c_str(), Vector2{x, y}, size, 0, c);
}
static float ctxtW(const std::string& s, float size) { return MeasureTextEx(gCode, s.c_str(), size, 0).x; }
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
static bool shiftDown() { return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT); }
static bool ctrlDown()  { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL); }

static Color mix(Color a, Color b, float t) {
    return Color{(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                 (unsigned char)(a.b + (b.b - a.b) * t), 255};
}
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
static void drawMoon(float cx, float cy, float r, Color c, Color cut) {
    DrawCircle(cx, cy, r * 1.4f, c);
    DrawCircle(cx + r * 0.7f, cy - r * 0.5f, r * 1.2f, cut);
}
static void drawDownload(Rectangle r, Color c) {
    float x = r.x, y = r.y, w = r.width, h = r.height;
    DrawLineEx(Vector2{x + w * 0.5f, y + h * 0.10f}, Vector2{x + w * 0.5f, y + h * 0.62f}, 1.8f, c);
    DrawLineEx(Vector2{x + w * 0.28f, y + h * 0.42f}, Vector2{x + w * 0.5f, y + h * 0.64f}, 1.8f, c);
    DrawLineEx(Vector2{x + w * 0.72f, y + h * 0.42f}, Vector2{x + w * 0.5f, y + h * 0.64f}, 1.8f, c);
    DrawLineEx(Vector2{x + w * 0.18f, y + h * 0.88f}, Vector2{x + w * 0.82f, y + h * 0.88f}, 1.8f, c);
}
static void drawLogo(Rectangle r) {                                           // the "</>" app mark
    float x = r.x, y = r.y, w = r.width, h = r.height, t = std::max(2.0f, w * 0.10f);
    Color red{237, 69, 69, 255}, green{23, 180, 127, 255};
    DrawLineEx(Vector2{x + w * 0.36f, y + h * 0.28f}, Vector2{x + w * 0.14f, y + h * 0.50f}, t, red);
    DrawLineEx(Vector2{x + w * 0.14f, y + h * 0.50f}, Vector2{x + w * 0.36f, y + h * 0.72f}, t, red);
    DrawLineEx(Vector2{x + w * 0.64f, y + h * 0.28f}, Vector2{x + w * 0.86f, y + h * 0.50f}, t, green);
    DrawLineEx(Vector2{x + w * 0.86f, y + h * 0.50f}, Vector2{x + w * 0.64f, y + h * 0.72f}, t, green);
    DrawLineEx(Vector2{x + w * 0.57f, y + h * 0.16f}, Vector2{x + w * 0.50f, y + h * 0.50f}, t, green);
    DrawLineEx(Vector2{x + w * 0.50f, y + h * 0.50f}, Vector2{x + w * 0.43f, y + h * 0.84f}, t, red);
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

// ======================= state =======================
struct ViewRow { int a, b; bool changed; int band; };   // band > 0: hunk header row (index+1)
struct Block { int start, len, kind; };                 // kind 0 delete-only, 1 insert-only, 2 mixed
struct Hunk { std::string head; int hidden, aStart, aLen, bStart, bLen; };
static const int CTX_OPTS[] = {0, 1, 3, 5, 10, -1};     // -1 = whole file

struct App {
    std::string pathA, pathB;                           // A = Old, B = New
    std::vector<std::string> A, B, dispA, dispB;
    std::vector<uint8_t> cmtA, cmtB;                    // 1 = line starts inside a /* */ comment
    int langA = 0, langB = 0;
    diff::Interned ids;
    diff::Result res;
    std::vector<ViewRow> rows, view;
    std::vector<Block> blocks;
    std::vector<Hunk> hunks;
    std::vector<std::pair<int, int>> matches;           // edit-graph cells where A[x] == B[y]
    std::vector<int> roundStart;                        // first recorded point of each Myers round
    bool loaded = false, graphOk = false, help = false, ignoreWS = false;
    int ctxIdx = 2;
    double myersMs = 0, dpMs = -1;
    int dpD = -1, addCount = 0, delCount = 0, trimPre = 0, trimSuf = 0;
    size_t maxLen = 0;
    int pairs = 0, shown = 0;
    bool playing = false;
    double acc = 0;
    float speed = 30;
    int tab = 0, nextSlot = 0, pendingOpen = -1;
    float scroll = 0, hscroll = 0;
    float zoom = 1, panX = 0, panY = 0;                 // edit-graph view (zoom 1 = fit)
    bool follow = false;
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
        if (sc[i].op == diff::Op::Keep) { s.rows.push_back({sc[i].a, sc[i].b, false, 0}); i++; continue; }
        std::vector<int> dels, ins;      // pair a run of deletes with the inserts that follow
        while (i < sc.size() && sc[i].op != diff::Op::Keep) {
            if (sc[i].op == diff::Op::Delete) dels.push_back(sc[i].a); else ins.push_back(sc[i].b);
            i++;
        }
        for (size_t k = 0; k < std::max(dels.size(), ins.size()); k++)
            s.rows.push_back({k < dels.size() ? dels[k] : -1, k < ins.size() ? ins[k] : -1, true, 0});
    }
}

// view = hunks (changes + context lines, each with an "@@ ... @@" band), or the whole file
static void buildView(App& s) {
    s.view.clear(); s.hunks.clear(); s.blocks.clear();
    const int n = (int)s.rows.size(), ctx = CTX_OPTS[s.ctxIdx];
    if (ctx < 0) s.view = s.rows;
    else {
        std::vector<int> chg;
        for (int i = 0; i < n; i++) if (s.rows[i].changed) chg.push_back(i);
        std::vector<int> aC(n + 1, 0), bC(n + 1, 0);
        for (int i = 0; i < n; i++) { aC[i + 1] = aC[i] + (s.rows[i].a >= 0); bC[i + 1] = bC[i] + (s.rows[i].b >= 0); }
        size_t c = 0;
        int prevHi = 0;
        while (c < chg.size()) {
            int lo = std::max(0, chg[c] - ctx), hi = std::min(n, chg[c] + 1 + ctx);
            size_t last = c;
            while (last + 1 < chg.size() && chg[last + 1] - ctx <= hi) { last++; hi = std::min(n, chg[last] + 1 + ctx); }
            Hunk h;
            int aBefore = aC[lo], bBefore = bC[lo];
            h.aLen = aC[hi] - aC[lo]; h.bLen = bC[hi] - bC[lo];
            h.aStart = h.aLen ? aBefore + 1 : aBefore;
            h.bStart = h.bLen ? bBefore + 1 : bBefore;
            h.hidden = lo - prevHi;
            for (int k = aBefore - 1; k >= 0 && k >= aBefore - 300; k--) {      // git-style function context
                const std::string& L = s.dispA[k];
                if (!L.empty() && (std::isalpha((unsigned char)L[0]) || L[0] == '_' || L[0] == '$')) { h.head = L; break; }
            }
            s.hunks.push_back(h);
            s.view.push_back({-1, -1, false, (int)s.hunks.size()});
            for (int i = lo; i < hi; i++) s.view.push_back(s.rows[i]);
            prevHi = hi;
            c = last + 1;
        }
    }
    for (size_t r = 0; r < s.view.size();) {
        if (!s.view[r].changed) { r++; continue; }
        size_t e = r;
        bool del = false, add = false, paired = false;
        while (e < s.view.size() && s.view[e].changed) {
            if (s.view[e].a >= 0) del = true;
            if (s.view[e].b >= 0) add = true;
            if (s.view[e].a >= 0 && s.view[e].b >= 0) paired = true;
            e++;
        }
        s.blocks.push_back({(int)r, (int)(e - r), (paired || (del && add)) ? 2 : (del ? 0 : 1)});
        r = e;
    }
}

static void load(App& s) {
    try {
        s.A = diff::readLines(s.pathA);
        s.B = diff::readLines(s.pathB);
    } catch (std::exception& e) { showToast(s, e.what()); s.loaded = false; return; }
    s.dispA.clear(); s.dispB.clear();
    s.maxLen = 0;
    for (auto& l : s.A) { s.dispA.push_back(forDisplay(l)); s.maxLen = std::max(s.maxLen, s.dispA.back().size()); }
    for (auto& l : s.B) { s.dispB.push_back(forDisplay(l)); s.maxLen = std::max(s.maxLen, s.dispB.back().size()); }
    s.langA = langOf(s.pathA); s.langB = langOf(s.pathB);
    commentStates(s.dispA, s.langA, s.cmtA);
    commentStates(s.dispB, s.langB, s.cmtB);

    if (s.ignoreWS) {
        std::vector<std::string> na, nb;
        for (auto& l : s.A) na.push_back(normWs(l));
        for (auto& l : s.B) nb.push_back(normWs(l));
        s.ids = diff::intern(na, nb);
    } else s.ids = diff::intern(s.A, s.B);

    const int n = (int)s.A.size(), m = (int)s.B.size();
    s.graphOk = n <= GRAPH_MAX && m <= GRAPH_MAX;
    auto t0 = std::chrono::steady_clock::now();
    s.res = diff::myers(s.ids.a, s.ids.b, s.graphOk);   // record visited points for the animation
    s.myersMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    s.dpMs = -1; s.dpD = -1;                            // DP baseline only on small inputs
    if ((double)n * m <= 4e6) {
        t0 = std::chrono::steady_clock::now();
        auto d = diff::dp(s.ids.a, s.ids.b);
        s.dpMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        s.dpD = d.D;
    }
    s.addCount = s.delCount = 0;
    for (auto& e : s.res.script) { s.addCount += e.op == diff::Op::Insert; s.delCount += e.op == diff::Op::Delete; }
    s.trimPre = 0;                                      // what Myers trims before searching
    while (s.trimPre < n && s.trimPre < m && s.ids.a[s.trimPre] == s.ids.b[s.trimPre]) s.trimPre++;
    s.trimSuf = 0;
    while (s.trimSuf < n - s.trimPre && s.trimSuf < m - s.trimPre &&
           s.ids.a[n - 1 - s.trimSuf] == s.ids.b[m - 1 - s.trimSuf]) s.trimSuf++;

    buildRows(s);
    buildView(s);
    s.matches.clear();
    if (s.graphOk)
        for (int x = 0; x < n; x++)
            for (int y = 0; y < m; y++)
                if (s.ids.a[x] == s.ids.b[y]) s.matches.push_back({x, y});
    s.pairs = (int)s.res.visited.size() / 2;
    s.roundStart.clear();
    int lastD = -1;
    for (int p = 0; p < s.pairs; p++) {
        int d = s.res.visited[2 * p].d;
        if (d != lastD) { s.roundStart.push_back(p); lastD = d; }
    }
    s.shown = 0; s.playing = false; s.acc = 0; s.scroll = 0; s.hscroll = 0;
    s.zoom = 1; s.panX = s.panY = 0;
    s.loaded = true;
}

static void openSlot(App& s, int slot) {
    std::string p = pickFile(slot == 0 ? "Choose the OLD file" : "Choose the NEW file");
    if (p.empty()) return;
    (slot == 0 ? s.pathA : s.pathB) = p;
    if (!s.pathA.empty() && !s.pathB.empty()) load(s);
    else showToast(s, std::string("Got the ") + (slot == 0 ? "old" : "new") + " file. Now choose the other one.");
}
static void swapFiles(App& s) {
    if (s.pathA.empty() || s.pathB.empty()) return;
    std::swap(s.pathA, s.pathB);
    load(s);
}
static void reload(App& s) { if (!s.pathA.empty() && !s.pathB.empty()) load(s); }
static void exportPatch(App& s) {
    if (!s.loaded) return;
    int c = CTX_OPTS[s.ctxIdx];
    if (c < 0) c = 1000000;
    std::ofstream("diff_output.patch") << diff::toUnified(s.res.script, s.A, s.B, s.pathA, s.pathB, c);
    showToast(s, "Exported diff_output.patch to the working directory.");
}
static void cycleContext(App& s) {
    s.ctxIdx = (s.ctxIdx + 1) % (int)(sizeof CTX_OPTS / sizeof CTX_OPTS[0]);
    if (s.loaded) { buildView(s); s.scroll = 0; }
}

// ======================= diff tab =======================
static bool intra(const std::string& a, const std::string& b, size_t& p, size_t& sf) {
    size_t la = a.size(), lb = b.size(), mn = std::min(la, lb);      // shared prefix/suffix, UTF-8 safe
    if (mn == 0) return false;
    p = 0;
    while (p < mn && a[p] == b[p]) p++;
    while (p > 0 && p < la && ((unsigned char)a[p] & 0xC0) == 0x80) p--;
    sf = 0;
    while (sf < mn - p && a[la - 1 - sf] == b[lb - 1 - sf]) sf++;
    while (sf > 0 && ((unsigned char)a[la - sf] & 0xC0) == 0x80) sf--;
    return (p + sf) * 4 >= mn;                                         // skip if the lines share too little
}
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
    if (iconButton(fb, drawFolder, p == 0 ? "Open the OLD file..." : "Open the NEW file...")) s.pendingOpen = p;
    std::string cnt = std::to_string(p == 0 ? s.A.size() : s.B.size()) + " lines";
    float cw = txtW(cnt, UI - 2) + 16;
    Rectangle chip{fb.x - 8 - cw, y + (PANE_H - 22) / 2, cw, 22};
    roundedBox(chip, 0.4f, TH->btn, TH->border);
    txt(cnt, chip.x + 8, chip.y + (22 - (UI - 2)) / 2, TH->dim, UI - 2);
    txt(fitTail(path.empty() ? "(no file)" : path, chip.x - 10 - lx), lx, y + (PANE_H - UI) / 2, TH->text);
}

static void drawDiff(App& s, Rectangle area) {
    const float rh = rowH(), sbW = 14;
    const float charW = ctxtW("M", fs);
    const float panesW = area.width - sbW;
    const float paneW0 = std::floor((panesW - 1) / 2), paneW1 = panesW - paneW0 - 1;
    const float top = area.y + PANE_H, viewH = area.height - PANE_H;
    const int visible = std::max(1, (int)(viewH / rh));
    const int total = (int)s.view.size();
    const float maxScroll = std::max(0.0f, (float)total - visible + 1);
    const int digits = (int)std::to_string(std::max(s.A.size(), s.B.size())).size();
    const float numW = charW * std::max(2, digits);
    const float gutterW = numW + charW + 30;
    const float textAreaW = std::min(paneW0, paneW1) - gutterW - 16;
    const float maxH = std::max(0.0f, (float)s.maxLen * charW + 16 - textAreaW);

    // ---- input ----
    const float dt = GetFrameTime();
    float wheel = gBlock ? 0 : GetMouseWheelMove();
    if (wheel != 0) {
        if (ctrlDown()) fs = std::clamp(fs + wheel, 12.0f, 30.0f);
        else if (shiftDown()) s.hscroll -= wheel * 90;
        else s.scroll -= wheel * 3;
    }
    if (ctrlDown() && !shiftDown() && (keyP(KEY_EQUAL) || keyP(KEY_KP_ADD)))      fs = std::min(fs + 1, 30.0f);
    if (ctrlDown() && !shiftDown() && (keyP(KEY_MINUS) || keyP(KEY_KP_SUBTRACT))) fs = std::max(fs - 1, 12.0f);
    if (keyP(KEY_PAGE_DOWN)) s.scroll += visible - 2;
    if (keyP(KEY_PAGE_UP))   s.scroll -= visible - 2;
    if (keyD(KEY_DOWN))  s.scroll += 25 * dt;
    if (keyD(KEY_UP))    s.scroll -= 25 * dt;
    if (keyD(KEY_RIGHT)) s.hscroll += 700 * dt;
    if (keyD(KEY_LEFT))  s.hscroll -= 700 * dt;
    if (keyP(KEY_HOME)) { s.scroll = 0; s.hscroll = 0; }
    if (keyP(KEY_END))  s.scroll = maxScroll;
    const int ref = (int)std::lround(s.scroll) + 2;
    if (keyP(KEY_N))
        for (auto& b : s.blocks) if (b.start > ref) { s.scroll = (float)std::max(0, b.start - 2); break; }
    if (keyP(KEY_P))
        for (int i = (int)s.blocks.size() - 1; i >= 0; i--)
            if (s.blocks[i].start < ref) { s.scroll = (float)std::max(0, s.blocks[i].start - 2); break; }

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
    thumbY = maxScroll > 0 ? top + range * (s.scroll / maxScroll) : top;

    // ---- panes: headers, then rows (flush against each other, the scrollbar and the status bar) ----
    DrawRectangle(area.x, top, panesW, viewH, TH->bg);
    const int first = (int)s.scroll;
    const float frac = (s.scroll - first) * rh;
    const int last = std::min(total - 1, first + visible + 1);
    for (int p = 0; p < 2; p++) {
        const float x = p == 0 ? area.x : area.x + paneW0 + 1, pw = p == 0 ? paneW0 : paneW1;
        paneHeader(s, p, x, pw, area.y);
        BeginScissorMode(x, top, pw, viewH);
        const int lang = p == 0 ? s.langA : s.langB;
        const auto& cmt = p == 0 ? s.cmtA : s.cmtB;
        for (int r = first; r <= last; r++) {
            const ViewRow& R = s.view[r];
            if (R.band > 0) continue;
            const float y = top + (r - first) * rh - frac;
            const int idx = p == 0 ? R.a : R.b;
            if (idx < 0) { hatch(x, y, pw, rh); continue; }
            const std::string& line = p == 0 ? s.dispA[idx] : s.dispB[idx];
            const float tx = x + gutterW + 10 - s.hscroll;
            if (R.changed) {
                DrawRectangle(x, y, pw, rh, p == 0 ? TH->delBg : TH->addBg);
                if (R.a >= 0 && R.b >= 0) {                          // mark the part of the line that differs
                    size_t pf, sf;
                    if (intra(s.dispA[R.a], s.dispB[R.b], pf, sf)) {
                        int c0 = utf8cols(line, pf), c1 = utf8cols(line, line.size() - sf);
                        float w = std::max((c1 - c0) * charW, 3.0f);
                        DrawRectangle(tx + c0 * charW, y + 1, w, rh - 2, p == 0 ? TH->delHi : TH->addHi);
                    }
                }
            }
            drawCode(line, lang, idx < (int)cmt.size() && cmt[idx], tx, y + (rh - fs) / 2, charW);
            Color tone = p == 0 ? TH->delFg : TH->addFg;             // gutter drawn last: text slides under it
            DrawRectangle(x, y, gutterW, rh, R.changed ? mix(TH->gutter, p == 0 ? TH->delHi : TH->addHi, 0.55f) : TH->gutter);
            std::string num = std::to_string(idx + 1);
            ctxt(num, x + 10 + numW - ctxtW(num, fs), y + (rh - fs) / 2, R.changed ? tone : TH->dim, fs);
            if (R.changed) ctxt(p == 0 ? "-" : "+", x + 10 + numW + 10, y + (rh - fs) / 2, tone, fs);
        }
        EndScissorMode();
    }
    DrawRectangle(area.x + paneW0, area.y, 1, area.height, TH->border);   // divider between Old and New

    // hunk header bands span both panes
    BeginScissorMode(area.x, top, panesW, viewH);
    for (int r = first; r <= last; r++) {
        const ViewRow& R = s.view[r];
        if (R.band <= 0) continue;
        const Hunk& h = s.hunks[R.band - 1];
        const float y = top + (r - first) * rh - frac;
        DrawRectangle(area.x, y, panesW, rh, TH->band);
        char hb[96];
        snprintf(hb, sizeof hb, "@@ -%d,%d +%d,%d @@ ", h.aStart, h.aLen, h.bStart, h.bLen);
        ctxt(std::string(hb) + h.head, area.x + 16, y + (rh - fs) / 2, TH->bandFg, fs);
        if (h.hidden > 0) {
            std::string t = std::to_string(h.hidden) + " unchanged lines hidden";
            txt(t, area.x + panesW - 14 - txtW(t, UI - 2), y + (rh - (UI - 2)) / 2, TH->dim, UI - 2);
        }
    }
    EndScissorMode();
    if (total == 0) {
        const std::string m = "No differences" + std::string(s.ignoreWS ? " (ignoring whitespace)" : "");
        txt(m, area.x + (panesW - txtW(m, UI + 3)) / 2, top + viewH / 2 - 10, TH->dim, UI + 3);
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

static void drawGraph(App& s, Rectangle area) {
    const float sideW = 280, ctrlH = 48, scrubH = 26, bh = 30;
    const float gw = area.width - sideW;
    Vector2 mp = GetMousePosition();

    // ---- control strip (flush, full width of the graph column) ----
    DrawRectangle(area.x, area.y, gw, ctrlH + scrubH, TH->bar);
    DrawRectangle(area.x, area.y + ctrlH + scrubH - 1, gw, 1, TH->border);
    const int big = shiftDown() ? 25 : 1;
    float x = area.x + 14, y = area.y + (ctrlH - bh) / 2;
    if (button(Rectangle{x, y, 64, bh}, "Back", false, s.shown > 0) || keyP(KEY_LEFT)) {
        s.playing = false; s.shown = std::clamp(s.shown - big, 0, s.pairs);
    }
    x += 70;
    if (button(Rectangle{x, y, 64, bh}, "Step", false, s.shown < s.pairs) || keyP(KEY_RIGHT)) {
        s.playing = false; s.shown = std::clamp(s.shown + big, 0, s.pairs);
    }
    x += 70;
    if (button(Rectangle{x, y, 90, bh}, s.playing ? "Pause" : "Play", s.playing) || keyP(KEY_SPACE)) {
        if (s.shown >= s.pairs) s.shown = 0;
        s.playing = !s.playing;
    }
    x += 96;
    if (button(Rectangle{x, y, 70, bh}, "Reset") || keyP(KEY_R)) { s.shown = 0; s.playing = false; s.acc = 0; }
    x += 76;
    if (button(Rectangle{x, y, 60, bh}, "End")) { s.shown = s.pairs; s.playing = false; }
    x += 78;

    txt("Speed", x, y + (bh - UI) / 2, TH->dim);
    Rectangle tr{x + 52, y + (bh - 14) / 2, 120, 14};
    static bool dragSpeed = false;
    if (!gBlock && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(mp, Rectangle{tr.x - 8, tr.y - 8, tr.width + 16, tr.height + 16})) dragSpeed = true;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragSpeed = false;
    if (dragSpeed) s.speed = std::pow(10.0f, std::clamp((mp.x - tr.x) / tr.width, 0.0f, 1.0f) * 3.3f);
    float t = std::clamp(std::log10(std::max(1.0f, s.speed)) / 3.3f, 0.0f, 1.0f);
    DrawRectangleRounded(tr, 0.5f, 4, TH->btn);
    DrawRectangleRounded(Rectangle{tr.x, tr.y, std::max(tr.height, tr.width * t), tr.height}, 0.5f, 4, TH->accent);
    DrawCircle(tr.x + tr.width * t, tr.y + tr.height / 2, 8, TH->text);
    char buf[96];
    snprintf(buf, sizeof buf, "%.0f pts/s", s.speed);
    txt(buf, tr.x + tr.width + 16, y + (bh - UI) / 2, TH->text);

    // timeline scrubber with a tick at the start of each round
    Rectangle sc{area.x + 14, area.y + ctrlH + (scrubH - 10) / 2 - 2, gw - 28, 10};
    static bool dragSc = false;
    if (!gBlock && s.pairs > 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(mp, Rectangle{sc.x - 4, sc.y - 8, sc.width + 8, sc.height + 16})) dragSc = true;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragSc = false;
    if (dragSc) {
        s.shown = (int)std::lround(std::clamp((mp.x - sc.x) / sc.width, 0.0f, 1.0f) * s.pairs);
        s.playing = false;
    }
    if (s.playing) {
        s.acc += GetFrameTime() * s.speed;
        while (s.acc >= 1 && s.shown < s.pairs) { s.shown++; s.acc -= 1; }
        if (s.shown >= s.pairs) s.playing = false;
    }
    DrawRectangleRounded(sc, 0.5f, 4, TH->btn);
    if (s.pairs > 0) {
        DrawRectangleRounded(Rectangle{sc.x, sc.y, std::max(sc.height, sc.width * s.shown / s.pairs), sc.height}, 0.5f, 4, TH->accent);
        if (s.roundStart.size() < (size_t)(sc.width / 4))
            for (int rs : s.roundStart)
                DrawRectangle(sc.x + sc.width * rs / s.pairs, sc.y, 1, sc.height, Fade(TH->text, 0.35f));
    }

    // ---- grid canvas (flush below the strip, left of the side panel) ----
    const int n = (int)s.A.size(), m = (int)s.B.size();
    Rectangle g{area.x, area.y + ctrlH + scrubH, gw, area.height - ctrlH - scrubH};
    DrawRectangleRec(g, TH->bg);
    const int curD = s.shown > 0 ? s.res.visited[2 * (s.shown - 1)].d : 0;
    const bool done = s.shown >= s.pairs;

    if (!s.graphOk) {
        txt("The edit graph is drawn for files up to " + std::to_string(GRAPH_MAX) + " lines each.", g.x + 16, g.y + 16, TH->dim);
    } else if (n == 0 || m == 0) {
        txt("Nothing to draw: one of the files is empty.", g.x + 16, g.y + 16, TH->dim);
    } else {
        const float leftM = 44, topM = 30;
        Rectangle inner{g.x + leftM, g.y + topM, g.width - leftM - 10, g.height - topM - 10};
        const float fitCell = std::max(0.05f, std::min(inner.width / n, inner.height / m));
        const float maxZoom = std::max(1.0f, 80.0f / fitCell);
        const float baseX = inner.x + (inner.width - n * fitCell) / 2, baseY = inner.y;   // origin when fitted
        s.zoom = std::clamp(s.zoom, 1.0f, maxZoom);

        auto zoomAt = [&](float factor, Vector2 f) {                 // zoom about a screen point
            float oldCell = fitCell * s.zoom, ox0 = baseX + s.panX, oy0 = baseY + s.panY;
            float nz = std::clamp(s.zoom * factor, 1.0f, maxZoom), newCell = fitCell * nz;
            float u = (f.x - ox0) / oldCell, v = (f.y - oy0) / oldCell;
            s.zoom = nz;
            s.panX = f.x - u * newCell - baseX;
            s.panY = f.y - v * newCell - baseY;
            if (nz <= 1.0001f) { s.zoom = 1; s.panX = s.panY = 0; }
        };
        const Vector2 centre{inner.x + inner.width / 2, inner.y + inner.height / 2};

        Rectangle ov{g.x + g.width - 270, g.y + 4, 262, 24};          // zoom controls, top-right
        {
            float bx = ov.x + ov.width;
            auto B = [&](const std::string& tx, float w, bool act) {
                bx -= w;
                Rectangle r{bx, ov.y, w, ov.height};
                bx -= 4;
                return button(r, tx, act);
            };
            if (B("Follow", 62, s.follow)) s.follow = !s.follow;
            if (B("Fit", 38, false)) { s.zoom = 1; s.panX = s.panY = 0; }
            if (B("+", 28, false)) zoomAt(1.4f, centre);
            if (B("-", 28, false)) zoomAt(1.0f / 1.4f, centre);
            char zb[32];
            snprintf(zb, sizeof zb, "zoom %.0f%%", s.zoom * 100);
            txt(zb, bx - txtW(zb, UI - 2) - 4, ov.y + 5, TH->dim, UI - 2);
        }

        const bool overlayHit = CheckCollisionPointRec(mp, ov);
        const bool overGrid = !gBlock && !overlayHit && CheckCollisionPointRec(mp, inner);
        static bool dragPan = false;
        static Vector2 lastMp{0, 0};
        float wheel = overGrid ? GetMouseWheelMove() : 0;
        if (wheel != 0) zoomAt(std::pow(1.2f, wheel), mp);
        if (keyP(KEY_EQUAL) || keyP(KEY_KP_ADD)) zoomAt(1.4f, centre);
        if (keyP(KEY_MINUS) || keyP(KEY_KP_SUBTRACT)) zoomAt(1.0f / 1.4f, centre);
        if (keyP(KEY_ZERO)) { s.zoom = 1; s.panX = s.panY = 0; }
        if (overGrid && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { dragPan = true; lastMp = mp; }
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragPan = false;
        if (dragPan) { s.panX += mp.x - lastMp.x; s.panY += mp.y - lastMp.y; lastMp = mp; s.follow = false; }

        float cell = fitCell * s.zoom;
        float ox = baseX + s.panX, oy = baseY + s.panY;
        if (s.follow && s.shown > 0 && !done) {                      // keep the newest point in view
            const diff::Visit& hv = s.res.visited[2 * (s.shown - 1) + 1];
            float hx = ox + hv.x * cell, hy = oy + hv.y * cell;
            if (hx < inner.x + 40 || hx > inner.x + inner.width - 40) ox += centre.x - hx;
            if (hy < inner.y + 40 || hy > inner.y + inner.height - 40) oy += centre.y - hy;
        }
        ox = std::clamp(ox, inner.x + 40 - n * cell, inner.x + inner.width - 40);
        oy = std::clamp(oy, inner.y + 40 - m * cell, inner.y + inner.height - 40);
        s.panX = ox - baseX; s.panY = oy - baseY;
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
        for (auto& mt : s.matches) {                                  // free diagonal moves
            if (mt.first < vx0 || mt.first >= vx1 || mt.second < vy0 || mt.second >= vy1) continue;
            DrawLineEx(P(mt.first, mt.second), P(mt.first + 1, mt.second + 1), 1, Fade(TH->match, 0.6f));
        }
        const float dot = std::clamp(cell * 0.22f, 1.5f, 7.0f);
        const float lineW = cell < 4 ? 1.0f : 2.0f;
        for (int p = 0; p < s.shown; p++) {                           // explored snakes, coloured by round
            const diff::Visit &v0 = s.res.visited[2 * p], &v1 = s.res.visited[2 * p + 1];
            if (std::max(v0.x, v1.x) < vx0 || std::min(v0.x, v1.x) > vx1 ||
                std::max(v0.y, v1.y) < vy0 || std::min(v0.y, v1.y) > vy1) continue;
            Color c = roundColor(v0.d, done ? 80 : (v0.d == curD ? 255 : 130));
            if (v0.x != v1.x) DrawLineEx(P(v0.x, v0.y), P(v1.x, v1.y), lineW, c);
            Vector2 e = P(v1.x, v1.y);
            DrawCircle(e.x, e.y, dot, c);
        }
        if (s.shown > 0 && !done) {                                   // ring on the newest point
            const diff::Visit& v = s.res.visited[2 * (s.shown - 1) + 1];
            Vector2 e = P(v.x, v.y);
            DrawCircle(e.x, e.y, dot + 3, TH->text);
            DrawCircle(e.x, e.y, dot, roundColor(v.d, 255));
        }
        if (done) {                                                   // the optimal path on top
            const float pw = std::clamp(cell * 0.15f, 2.0f, 4.5f);
            int px = 0, py = 0;
            for (auto& e : s.res.script) {
                int nx = px + (e.op != diff::Op::Insert), ny = py + (e.op != diff::Op::Delete);
                Color c = e.op == diff::Op::Keep ? TH->text : (e.op == diff::Op::Delete ? TH->delFg : TH->addFg);
                if (TH == &LIGHT_THEME && e.op != diff::Op::Keep)
                    c = e.op == diff::Op::Delete ? Color{200, 40, 50, 255} : Color{30, 150, 60, 255};
                DrawLineEx(P(px, py), P(nx, ny), pw, c);
                px = nx; py = ny;
            }
        }
        DrawCircle(P(0, 0).x, P(0, 0).y, 6, TH->accent);               // start / end markers
        DrawCircle(P(n, m).x, P(n, m).y, 6, TH->accent);
        txt("start", P(0, 0).x + 10, P(0, 0).y - 2, TH->accent, UI - 3);
        {
            std::string l = "end";
            txt(l, P(n, m).x - 10 - txtW(l, UI - 3), P(n, m).y - UI + 3, TH->accent, UI - 3);
        }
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
            txt(l, lx2 - txtW(l, UI - 3) / 2, g.y + 12, TH->dim, UI - 3);
            DrawRectangle(lx2, inner.y - 5, 1, 5, TH->dim);
        }
        for (int j = (vy0 / st) * st; j <= vy1; j += st) {
            float ly2 = oy + j * cell;
            if (ly2 < inner.y - 2 || ly2 > inner.y + inner.height + 2) continue;
            std::string l = std::to_string(j);
            txt(l, inner.x - 8 - txtW(l, UI - 3), ly2 - 7, TH->dim, UI - 3);
            DrawRectangle(inner.x - 5, ly2, 5, 1, TH->dim);
        }
        txt("Old", g.x + 8, g.y + 6, TH->delFg, UI - 2, true);
        txt("New", g.x + 8, g.y + 20, TH->addFg, UI - 2, true);

        if (hover) {                                                   // tooltip: the two lines this cell compares
            bool same = s.ids.a[hx] == s.ids.b[hy];
            std::string l1 = "Old " + std::to_string(hx + 1) + ": " + fitText(s.dispA[hx], 360);
            std::string l2 = "New " + std::to_string(hy + 1) + ": " + fitText(s.dispB[hy], 360);
            std::string l3 = same ? "match: free diagonal move" : "different lines";
            float w = std::max({txtW(l1), txtW(l2), txtW(l3)}) + 22;
            float tx = std::min(mp.x + 16, g.x + g.width - w - 8), ty = std::min(mp.y + 16, g.y + g.height - 72);
            roundedBox(Rectangle{tx, ty, w, 66}, 0.15f, TH->bar, TH->border);
            txt(l1, tx + 11, ty + 6, TH->delFg);
            txt(l2, tx + 11, ty + 24, TH->addFg);
            txt(l3, tx + 11, ty + 42, same ? TH->accent : TH->dim);
        }
    }

    // ---- side panel: flush against the right edge ----
    Rectangle sp{area.x + gw, area.y, sideW, area.height};
    DrawRectangleRec(sp, TH->panel);
    DrawRectangle(sp.x, sp.y, 1, sp.height, TH->border);
    float ly = sp.y + 16;
    const float lx = sp.x + 18, fsz = UI - 1;
    auto head = [&](const std::string& h) { txt(h, lx, ly, TH->text, UI + 1, true); ly += UI + 12; };
    auto line = [&](const std::string& l, Color c) { txt(l, lx, ly, c, fsz); ly += UI + 5; };
    auto swatch = [&](const std::string& l, Color c) {
        DrawRectangle(lx, ly + 4, 14, 10, c);
        txt(l, lx + 22, ly, TH->dim, fsz);
        ly += UI + 5;
    };
    head("How to read it");
    line("Corner = position in both files", TH->dim);
    line("Right move = delete an Old line", TH->dim);
    line("Down move = insert a New line", TH->dim);
    line("Diagonal = lines match (free)", TH->dim);
    line("Goal: top-left to bottom-right", TH->dim);
    line("with the fewest right/down moves.", TH->dim);
    ly += 6;
    swatch("final path: kept line", TH->text);
    swatch("final path: deleted line", TH == &DARK_THEME ? TH->delFg : Color{200, 40, 50, 255});
    swatch("final path: inserted line", TH == &DARK_THEME ? TH->addFg : Color{30, 150, 60, 255});
    ly += 10;
    head("Progress");
    snprintf(buf, sizeof buf, "Round d = %d of %d", curD, s.res.D);
    line(buf, TH->text);
    snprintf(buf, sizeof buf, "Points explored: %d / %d", s.shown, s.pairs);
    line(buf, TH->text);
    snprintf(buf, sizeof buf, "Skipped before search: %d + %d", s.trimPre, s.trimSuf);
    line(buf, TH->dim);
    line("(common first / last lines)", TH->dim);
    ly += 6;
    line("Explored points by round:", TH->dim);
    const int bw = (int)(sideW - 36);
    for (int i = 0; i < bw; i++)
        DrawRectangle(lx + i, ly + 2, 1, 10, roundColor(s.res.D > 0 ? (int)((long long)i * s.res.D / bw) : 0, 255));
    ly += 22;
    if (done && s.pairs > 0) {
        snprintf(buf, sizeof buf, "Done: shortest script = %d edits", s.res.D);
        txt(buf, lx, ly, TH->accent, fsz, true);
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
    drawLogo(inset(lg, 5));
    float x = lg.x + 32 + 10;
    const float ty = (HEAD_H - 22) / 2 - 2;
    txt("Diff", x, ty, TH->text, 22, true);
    float w1 = txtW("Diff", 22, true);
    txt("++", x + w1, ty, TH->accent, 22, true);
    x += w1 + txtW("++", 22, true) + 12;
    float vw = txtW("v1.0", UI - 3) + 18;
    roundedBox(Rectangle{x, (HEAD_H - 22) / 2, vw, 22}, 0.5f, TH->bar, TH->border);
    txt("v1.0", x + 9, (HEAD_H - 22) / 2 + (22 - (UI - 3)) / 2, TH->dim, UI - 3);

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
    {   // Context: N
        const int c = CTX_OPTS[s.ctxIdx];
        const std::string t = c < 0 ? "Context: All" : "Context: " + std::to_string(c);
        float w = txtW(t) + 28;
        Rectangle r{rx - w, (HEAD_H - 32) / 2, w, 32};
        rx -= w + 10;
        if (button(r, t)) cycleContext(s);
    }
    {   // Ignore whitespace
        const std::string t = "Ignore whitespace";
        float w = checkboxW(t);
        rx -= w + 4;
        if (checkbox(rx, (HEAD_H - 16) / 2, t, s.ignoreWS)) { s.ignoreWS = !s.ignoreWS; reload(s); }
    }

    // ---- row 2: theme toggle, view tabs, file actions ----
    const float y2 = HEAD_H;
    DrawRectangle(0, y2, W, TOOL_H, TH->bar);
    DrawRectangle(0, y2 + TOOL_H - 1, W, 1, TH->border);
    const bool light = TH == &LIGHT_THEME;
    {
        const std::string label = light ? "LIGHT MODE" : "DARK MODE";
        float lw = txtW(label, UI - 3, true);
        float w = 14 + 20 + 8 + lw + 12 + 36 + 12;
        Rectangle r{14, y2 + (TOOL_H - 34) / 2, w, 34};
        bool hot = hovered(r);
        roundedBox(r, 0.3f, hot ? TH->btnHot : TH->bar, TH->border);
        float cy = r.y + 17;
        if (light) drawSun(r.x + 24, cy, 4, TH->text);
        else drawMoon(r.x + 24, cy, 4.5f, TH->text, hot ? TH->btnHot : TH->bar);
        txt(label, r.x + 14 + 20 + 8, r.y + (34 - (UI - 3)) / 2, TH->text, UI - 3, true);
        Rectangle sw{r.x + w - 12 - 36, cy - 9, 36, 18};              // switch: on = light theme
        roundedBox(sw, 0.5f, light ? TH->accent : TH->btn, light ? TH->accent : TH->border);
        DrawCircle(light ? sw.x + sw.width - 9 : sw.x + 9, cy, 6.5f, light ? TH->onAccent : TH->dim);
        if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) TH = light ? &DARK_THEME : &LIGHT_THEME;
        x = r.x + w + 18;
    }
    {   // segmented tabs: Diff view | Edit graph
        const std::string a = "Diff view", b = "Edit graph";
        float wa = txtW(a, UI, true) + 32, wb = txtW(b, UI, true) + 32;
        Rectangle seg{x, y2 + (TOOL_H - 34) / 2, wa + wb + 8, 34};
        roundedBox(seg, 0.3f, TH->btn, TH->border);
        Rectangle ra{seg.x + 4, seg.y + 4, wa, 26}, rb{seg.x + 4 + wa, seg.y + 4, wb, 26};
        for (int i = 0; i < 2; i++) {
            Rectangle r = i == 0 ? ra : rb;
            bool on = s.tab == i, hot = hovered(r);
            if (on) roundedBox(r, 0.3f, TH->accent, TH->accent);
            const std::string& l = i == 0 ? a : b;
            txt(l, r.x + (r.width - txtW(l, UI, true)) / 2, r.y + (26 - UI) / 2, on ? TH->onAccent : (hot ? TH->text : TH->dim), UI, true);
            if (hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) s.tab = i;
        }
    }
    {   // right side: Swap / Reload / help
        float rx2 = W - 14;
        const bool both = !s.pathA.empty() && !s.pathB.empty();
        auto R = [&](const std::string& t, bool enabled) {
            float w = txtW(t) + 26;
            rx2 -= w;
            Rectangle r{rx2, y2 + (TOOL_H - 32) / 2, w, 32};
            rx2 -= 8;
            return button(r, t, false, enabled);
        };
        if (R("?", true)) s.help = true;
        if (R("Reload", both)) reload(s);
        if (R("Swap", both)) swapFiles(s);
    }
}

static void drawStatus(App& s, float W, float H) {
    const float y = H - STATUS_H;
    DrawRectangle(0, y, W, STATUS_H, TH->bar);
    DrawRectangle(0, y, W, 1, TH->border);
    const float fz = UI - 1, ty = y + (STATUS_H - fz) / 2;
    float x = 14;
    if (!s.loaded) { txt("No files loaded", x, ty, TH->dim, fz); return; }
    char b[96];
    // left: compute time of both algorithms
    DrawCircle(x + 4, y + STATUS_H / 2, 3.5f, TH->accent);
    x += 16;
    txt("Myers O(ND):", x, ty, TH->dim, fz);
    x += txtW("Myers O(ND):", fz) + 6;
    snprintf(b, sizeof b, "%.3f ms", s.myersMs);
    txt(b, x, ty, TH->text, fz, true);
    x += txtW(b, fz, true) + 14;
    DrawRectangle(x, y + 8, 1, STATUS_H - 16, TH->border);
    x += 14;
    txt("LCS DP O(NM):", x, ty, TH->dim, fz);
    x += txtW("LCS DP O(NM):", fz) + 6;
    if (s.dpMs >= 0) {
        snprintf(b, sizeof b, "%.3f ms", s.dpMs);
        txt(b, x, ty, TH->text, fz, true);
        x += txtW(b, fz, true) + 8;
        bool same = s.dpD == s.res.D;
        txt(same ? "(same result)" : "(MISMATCH)", x, ty, same ? TH->dim : TH->delFg, fz - 1);
    } else txt("skipped (input too large)", x, ty, TH->dim, fz);

    // right: index of changes + added/removed lines
    float rx = W - 14;
    const int N = (int)s.blocks.size();
    std::string idx;
    if (s.tab == 0) {
        int cur = 0;
        for (auto& bl : s.blocks) if (bl.start <= (int)std::lround(s.scroll) + 2) cur++;
        snprintf(b, sizeof b, "Change %d / %d", N ? std::max(cur, 1) : 0, N);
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
}

static void helpOverlay(float W, float H) {
    DrawRectangle(0, 0, W, H, Color{0, 0, 0, 140});
    static const char* KEYS[][2] = {
        {"Tab", "Switch Diff view / Edit graph"},
        {"O  /  Shift+O", "Open the Old / New file"},
        {"S", "Swap Old and New"},
        {"F5", "Reload both files"},
        {"E", "Export diff_output.patch"},
        {"C", "Cycle context lines (0,1,3,5,10,All)"},
        {"W", "Ignore whitespace on / off"},
        {"T", "Light / dark theme"},
        {"N / P  (Diff)", "Next / previous change"},
        {"Wheel, PgUp, PgDn", "Scroll (Shift+wheel: sideways)"},
        {"Arrows  (Diff)", "Scroll up/down/left/right"},
        {"Ctrl+wheel, Ctrl +/-", "Code text size"},
        {"Ctrl+Shift +/-", "Whole UI scale (default 2x)"},
        {"Space  (Graph)", "Play / pause"},
        {"Left / Right  (Graph)", "Step back / forward (Shift: 25)"},
        {"R  (Graph)", "Reset animation"},
        {"Wheel  (Graph)", "Zoom at the cursor"},
        {"Drag  (Graph)", "Pan the grid"},
        {"+ / - / 0  (Graph)", "Zoom in / out / fit"},
        {"H or F1, Esc", "Show / hide this help"},
    };
    const int cnt = (int)(sizeof KEYS / sizeof KEYS[0]);
    const float w = 600, lh = UI + 9, h = 74 + cnt * lh;
    Rectangle r{(W - w) / 2, std::max(8.0f, (H - h) / 2), w, h};
    roundedBox(r, 0.04f, TH->panel, TH->border);
    txt("Shortcuts", r.x + 24, r.y + 18, TH->text, 22, true);
    for (int i = 0; i < cnt; i++) {
        float yy = r.y + 62 + i * lh;
        txt(KEYS[i][0], r.x + 24, yy, TH->accent, UI, true);
        txt(KEYS[i][1], r.x + 250, yy, TH->text);
    }
}

// ======================= main =======================
int main(int argc, char** argv) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_WINDOW_MAXIMIZED);
    InitWindow(1280, 720, "Diff++");
    SetWindowMinSize((int)(960 * K), (int)(560 * K));
    SetExitKey(KEY_NULL);                 // Esc closes the help overlay instead of the program
    SetTargetFPS(60);
    std::vector<int> cps;                 // ASCII + Latin-1
    for (int c = 32; c < 127; c++) cps.push_back(c);
    for (int c = 160; c < 256; c++) cps.push_back(c);
    gUI   = LoadFontEx("C:/Windows/Fonts/segoeui.ttf", 64, cps.data(), (int)cps.size());   // falls back to raylib's font
    gUIB  = LoadFontEx("C:/Windows/Fonts/segoeuib.ttf", 64, cps.data(), (int)cps.size());
    gCode = LoadFontEx("C:/Windows/Fonts/consola.ttf", 64, cps.data(), (int)cps.size());
    SetTextureFilter(gUI.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(gUIB.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(gCode.texture, TEXTURE_FILTER_BILINEAR);

    App app;
    if (argc >= 3) { app.pathA = argv[1]; app.pathB = argv[2]; load(app); }

    while (!WindowShouldClose()) {
        gHot = false;
        gTip.clear();
        gBlock = app.help;

        if (app.pendingOpen >= 0) { int slot = app.pendingOpen; app.pendingOpen = -1; openSlot(app, slot); }

        if (IsFileDropped()) {
            FilePathList f = LoadDroppedFiles();
            for (unsigned i = 0; i < f.count; i++) {
                (app.nextSlot == 0 ? app.pathA : app.pathB) = f.paths[i];
                app.nextSlot ^= 1;
            }
            UnloadDroppedFiles(f);
            if (!app.pathA.empty() && !app.pathB.empty()) load(app);
            else showToast(app, "Got the old file. Drop or open the new file.");
        }

        if (app.help) {
            if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_F1) || IsKeyPressed(KEY_ESCAPE) ||
                IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) app.help = false;
        } else {
            if (ctrlDown() && shiftDown() && (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD))) {
                K = std::min(K + 0.25f, 3.0f);
                SetWindowMinSize((int)(960 * K), (int)(560 * K));
            }
            if (ctrlDown() && shiftDown() && (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT))) {
                K = std::max(K - 0.25f, 1.0f);
                SetWindowMinSize((int)(960 * K), (int)(560 * K));
            }
            if (IsKeyPressed(KEY_TAB)) app.tab ^= 1;
            if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_F1)) app.help = true;
            if (IsKeyPressed(KEY_E)) exportPatch(app);
            if (IsKeyPressed(KEY_T)) TH = (TH == &DARK_THEME) ? &LIGHT_THEME : &DARK_THEME;
            if (IsKeyPressed(KEY_O)) app.pendingOpen = shiftDown() ? 1 : 0;
            if (IsKeyPressed(KEY_S) && !ctrlDown()) swapFiles(app);
            if (IsKeyPressed(KEY_F5)) reload(app);
            if (IsKeyPressed(KEY_C) && !ctrlDown()) cycleContext(app);
            if (IsKeyPressed(KEY_W)) { app.ignoreWS = !app.ignoreWS; reload(app); }
        }

        const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
        const float top = HEAD_H + TOOL_H;
        BeginDrawing();
        ClearBackground(TH->bg);
        Rectangle content{0, top, W, H - top - STATUS_H};
        if (!app.loaded) drawEmpty(app, content);
        else if (app.tab == 0) drawDiff(app, content);
        else drawGraph(app, content);
        drawChrome(app, W);
        drawStatus(app, W, H);

        if (GetTime() < app.toastUntil && !app.toast.empty()) {          // transient message
            float w = txtW(app.toast) + 36;
            Rectangle r{(W - w) / 2, H - STATUS_H - 52, w, 36};
            roundedBox(r, 0.3f, TH->panel, TH->border);
            txt(app.toast, r.x + 18, r.y + (36 - UI) / 2, TH->text);
        }
        if (!gTip.empty()) {                                              // icon-button tooltip
            float w = txtW(gTip, UI - 1) + 18;
            float tx = std::min(gTipAt.x + 14, W - w - 6), ty = gTipAt.y + 22;
            roundedBox(Rectangle{tx, ty, w, 26}, 0.3f, TH->panel, TH->border);
            txt(gTip, tx + 9, ty + (26 - (UI - 1)) / 2, TH->text, UI - 1);
        }
        if (app.help) helpOverlay(W, H);
        EndDrawing();
        SetMouseCursor(gHot ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
    }
    UnloadFont(gUI); UnloadFont(gUIB); UnloadFont(gCode);
    CloseWindow();
}