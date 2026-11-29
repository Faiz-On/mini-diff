// gui.cpp - raylib front end: side-by-side diff tab + animated edit-graph tab.
// Reuses diff.hpp unchanged. Build with: make gui   (see Makefile)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include "raylib.h"
#include "diff.hpp"

// ---------- look ----------
static const Color BG{24, 26, 31, 255}, PANEL{32, 35, 42, 255}, TXT{220, 222, 228, 255},
    DIM{130, 135, 148, 255}, RED_BG{88, 32, 38, 255}, GREEN_BG{30, 80, 46, 255},
    RED_FG{255, 150, 150, 255}, GREEN_FG{160, 240, 170, 255}, ACCENT{80, 140, 255, 255},
    BTN{52, 56, 70, 255}, BTN_HOT{74, 80, 100, 255}, BLANK{27, 29, 35, 255};
static Font gFont;
static const int FS = 18;
static const float ROW_H = FS + 6;
static const int TOP_H = 38, BOTTOM_H = 26;
static const int GRAPH_MAX = 300;   // edit graph is drawn only up to 300 x 300 lines

static void txt(const std::string& s, float x, float y, Color c, float size = FS) {
    DrawTextEx(gFont, s.c_str(), Vector2{x, y}, size, 0, c);
}
static float txtW(const std::string& s, float size = FS) {
    return MeasureTextEx(gFont, s.c_str(), size, 0).x;
}
static bool button(Rectangle r, const std::string& label, bool active = false) {
    bool hot = CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, active ? ACCENT : (hot ? BTN_HOT : BTN));
    txt(label, r.x + (r.width - txtW(label)) / 2, r.y + (r.height - FS) / 2, TXT);
    return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

// ---------- application state ----------
struct Row { int a, b; bool changed; };   // a / b = -1 means blank side

struct App {
    std::string pathA, pathB, status = "Drop file A and file B onto the window.";
    std::vector<std::string> A, B, dispA, dispB;
    diff::Interned ids;
    diff::Result res;
    std::vector<Row> rows;
    std::vector<std::pair<int, int>> matches;   // cells (x,y) where A[x] == B[y]
    bool loaded = false, graphOk = false;
    double myersMs = 0, dpMs = -1;
    int dpD = -1;
    // animation
    int pairs = 0, shown = 0;
    bool playing = false;
    double acc = 0;
    float speed = 30;
    // view
    int tab = 0;
    float scroll = 0;
};

static std::string forDisplay(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '\t') o += "    ";
        else if (c >= 32) o += (char)c;
    }
    return o;
}

static void buildRows(App& s) {
    s.rows.clear();
    const auto& sc = s.res.script;
    size_t i = 0;
    while (i < sc.size()) {
        if (sc[i].op == diff::Op::Keep) { s.rows.push_back({sc[i].a, sc[i].b, false}); i++; continue; }
        std::vector<int> dels, ins;      // pair a run of deletes with the inserts after it
        while (i < sc.size() && sc[i].op != diff::Op::Keep) {
            if (sc[i].op == diff::Op::Delete) dels.push_back(sc[i].a); else ins.push_back(sc[i].b);
            i++;
        }
        for (size_t k = 0; k < std::max(dels.size(), ins.size()); k++)
            s.rows.push_back({k < dels.size() ? dels[k] : -1, k < ins.size() ? ins[k] : -1, true});
    }
}

static void load(App& s) {
    try {
        s.A = diff::readLines(s.pathA);
        s.B = diff::readLines(s.pathB);
    } catch (std::exception& e) { s.status = e.what(); s.loaded = false; return; }
    s.dispA.clear(); s.dispB.clear();
    for (auto& l : s.A) s.dispA.push_back(forDisplay(l));
    for (auto& l : s.B) s.dispB.push_back(forDisplay(l));

    s.ids = diff::intern(s.A, s.B);
    s.graphOk = (int)s.A.size() <= GRAPH_MAX && (int)s.B.size() <= GRAPH_MAX;
    auto t0 = std::chrono::steady_clock::now();
    s.res = diff::myers(s.ids.a, s.ids.b, s.graphOk);   // record visited points for the animation
    s.myersMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    s.dpMs = -1; s.dpD = -1;                            // DP baseline only on small inputs
    if ((double)s.A.size() * s.B.size() <= 4e6) {
        t0 = std::chrono::steady_clock::now();
        auto d = diff::dp(s.ids.a, s.ids.b);
        s.dpMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        s.dpD = d.D;
    }
    buildRows(s);
    s.matches.clear();
    if (s.graphOk)
        for (int x = 0; x < (int)s.A.size(); x++)
            for (int y = 0; y < (int)s.B.size(); y++)
                if (s.ids.a[x] == s.ids.b[y]) s.matches.push_back({x, y});
    s.pairs = (int)s.res.visited.size() / 2;
    s.shown = 0; s.playing = false; s.acc = 0; s.scroll = 0;
    s.loaded = true;
    s.status = "Loaded. D = " + std::to_string(s.res.D) + " edits.";
}

static void exportUnified(App& s) {
    if (!s.loaded) return;
    std::ofstream("diff_output.diff") << diff::toUnified(s.res.script, s.A, s.B, s.pathA, s.pathB);
    s.status = "Wrote diff_output.diff (unified format) in the working directory.";
}

// ---------- diff tab ----------
static void drawDiff(App& s, Rectangle area) {
    const float pad = 8, pw = (area.width - 3 * pad) / 2, headH = 24;
    const float top = area.y + pad + headH, viewH = area.height - 2 * pad - headH;
    const int visible = (int)(viewH / ROW_H);
    const float maxScroll = std::max(0.0f, (float)s.rows.size() - visible + 1);

    s.scroll -= GetMouseWheelMove() * 3;
    if (IsKeyPressed(KEY_PAGE_DOWN)) s.scroll += visible - 2;
    if (IsKeyPressed(KEY_PAGE_UP))   s.scroll -= visible - 2;
    if (IsKeyDown(KEY_DOWN)) s.scroll += 0.4f;
    if (IsKeyDown(KEY_UP))   s.scroll -= 0.4f;
    if (IsKeyPressed(KEY_HOME)) s.scroll = 0;
    if (IsKeyPressed(KEY_END))  s.scroll = maxScroll;
    if (IsKeyPressed(KEY_N))                       // next changed block
        for (int r = (int)s.scroll + 3; r < (int)s.rows.size(); r++)
            if (s.rows[r].changed && (r == 0 || !s.rows[r - 1].changed)) { s.scroll = (float)r - 2; break; }
    if (IsKeyPressed(KEY_P))                       // previous changed block
        for (int r = (int)s.scroll + 1; r >= 0; r--)
            if (r < (int)s.rows.size() && s.rows[r].changed && (r == 0 || !s.rows[r - 1].changed) && r < (int)s.scroll + 1) {
                s.scroll = std::max(0.0f, (float)r - 2); break;
            }
    s.scroll = std::clamp(s.scroll, 0.0f, maxScroll);

    const int first = (int)s.scroll;
    const float frac = (s.scroll - first) * ROW_H;
    for (int p = 0; p < 2; p++) {
        float x = area.x + pad + p * (pw + pad);
        txt((p == 0 ? "A: " : "B: ") + std::string(GetFileName((p == 0 ? s.pathA : s.pathB).c_str())),
            x, area.y + pad, DIM);
        DrawRectangle((int)x, (int)top, (int)pw, (int)viewH, PANEL);
        BeginScissorMode((int)x, (int)top, (int)pw, (int)viewH);
        for (int r = first; r < (int)s.rows.size() && r <= first + visible + 1; r++) {
            const Row& R = s.rows[r];
            float y = top + (r - first) * ROW_H - frac;
            int idx = p == 0 ? R.a : R.b;
            if (idx < 0) { DrawRectangle((int)x, (int)y, (int)pw, (int)ROW_H, BLANK); continue; }
            if (R.changed) DrawRectangle((int)x, (int)y, (int)pw, (int)ROW_H, p == 0 ? RED_BG : GREEN_BG);
            txt(std::to_string(idx + 1), x + 6, y + 3, DIM);
            const std::string& line = p == 0 ? s.dispA[idx] : s.dispB[idx];
            std::string mark = R.changed ? (p == 0 ? "- " : "+ ") : "  ";
            Color fg = R.changed ? (p == 0 ? RED_FG : GREEN_FG) : TXT;
            txt(mark + line, x + 56, y + 3, fg);
        }
        EndScissorMode();
    }
}

// ---------- edit-graph tab ----------
static void stepForward(App& s) { if (s.shown < s.pairs) s.shown++; }

static void drawGraph(App& s, Rectangle area) {
    // control bar
    float bx = area.x + 8, by = area.y + 6;
    if (button({bx, by, 70, 28}, "Step") || IsKeyPressed(KEY_RIGHT)) { s.playing = false; stepForward(s); }
    bx += 78;
    if (button({bx, by, 80, 28}, s.playing ? "Pause" : "Play", s.playing) || IsKeyPressed(KEY_SPACE)) {
        if (s.shown >= s.pairs) s.shown = 0;
        s.playing = !s.playing;
    }
    bx += 88;
    if (button({bx, by, 70, 28}, "Reset") || IsKeyPressed(KEY_R)) { s.shown = 0; s.playing = false; s.acc = 0; }
    bx += 78;
    if (button({bx, by, 60, 28}, "End")) { s.shown = s.pairs; s.playing = false; }
    bx += 80;

    // speed slider (logarithmic, 1 .. ~2000 points per second)
    txt("Speed", bx, by + 5, DIM);
    Rectangle tr{bx + 60, by + 7, 160, 14};
    static bool dragging = false;
    Vector2 m = GetMousePosition();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(m, Rectangle{tr.x - 8, tr.y - 8, tr.width + 16, tr.height + 16})) dragging = true;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragging = false;
    if (dragging) s.speed = std::pow(10.0f, std::clamp((m.x - tr.x) / tr.width, 0.0f, 1.0f) * 3.3f);
    float t = std::clamp(std::log10(std::max(1.0f, s.speed)) / 3.3f, 0.0f, 1.0f);
    DrawRectangleRec(tr, BTN);
    DrawRectangle((int)tr.x, (int)tr.y, (int)(tr.width * t), (int)tr.height, ACCENT);
    DrawCircle((int)(tr.x + tr.width * t), (int)(tr.y + tr.height / 2), 9, TXT);
    char buf[64];
    snprintf(buf, sizeof buf, "%.0f/s", s.speed);
    txt(buf, tr.x + tr.width + 16, by + 5, TXT);

    // animation clock
    if (s.playing) {
        s.acc += GetFrameTime() * s.speed;
        while (s.acc >= 1 && s.shown < s.pairs) { s.shown++; s.acc -= 1; }
        if (s.shown >= s.pairs) s.playing = false;
    }

    const int n = (int)s.A.size(), m2 = (int)s.B.size();
    Rectangle g{area.x + 8, area.y + 44, area.width - 16, area.height - 50};
    if (!s.graphOk) {
        txt("Edit graph is drawn only for files up to " + std::to_string(GRAPH_MAX) + " lines each.", g.x, g.y + 20, DIM);
        return;
    }
    if (n == 0 || m2 == 0) { txt("Nothing to draw: one of the files is empty.", g.x, g.y + 20, DIM); return; }

    // info line
    int curD = s.shown > 0 ? s.res.visited[2 * (s.shown - 1)].d : 0;
    snprintf(buf, sizeof buf, "round d = %d / %d    points explored: %d / %d", curD, s.res.D, s.shown, s.pairs);
    txt(buf, g.x, g.y, TXT);
    g.y += 26; g.height -= 26;

    float cell = std::min((g.width - 30) / n, (g.height - 20) / m2);
    cell = std::max(cell, 1.0f);
    const float ox = g.x + 30, oy = g.y + 18;
    auto P = [&](int x, int y) { return Vector2{ox + x * cell, oy + y * cell}; };

    txt("A (" + std::to_string(n) + " lines) ->", ox, g.y - 4, DIM, 14);
    txt("B", g.x, oy + 4, DIM, 14);
    DrawRectangle((int)ox, (int)oy, (int)(n * cell), (int)(m2 * cell), PANEL);
    if (cell >= 8) {
        for (int x = 0; x <= n; x++) DrawLineEx(P(x, 0), P(x, m2), 1, Color{50, 54, 64, 255});
        for (int y = 0; y <= m2; y++) DrawLineEx(P(0, y), P(n, y), 1, Color{50, 54, 64, 255});
    }
    for (auto& mt : s.matches)                                  // free diagonal moves
        DrawLineEx(P(mt.first, mt.second), P(mt.first + 1, mt.second + 1), 1, Color{120, 125, 140, 140});

    // explored snakes, coloured by round; the current round is drawn brighter
    float dot = std::max(2.0f, cell * 0.25f);
    for (int p = 0; p < s.shown; p++) {
        const diff::Visit &v0 = s.res.visited[2 * p], &v1 = s.res.visited[2 * p + 1];
        bool cur = v0.d == curD;
        Color c = ColorFromHSV(std::fmod(v0.d * 11.0f, 360.0f), 0.65f, 0.95f);
        c.a = cur ? 255 : 110;
        if (v0.x != v1.x) DrawLineEx(P(v0.x, v0.y), P(v1.x, v1.y), 2, c);
        DrawCircle((int)P(v1.x, v1.y).x, (int)P(v1.x, v1.y).y, dot, c);
    }

    // finished: draw the optimal path (the edit script) on top
    if (s.shown >= s.pairs) {
        int x = 0, y = 0;
        for (auto& e : s.res.script) {
            int nx = x + (e.op != diff::Op::Insert), ny = y + (e.op != diff::Op::Delete);
            Color c = e.op == diff::Op::Keep ? Color{255, 255, 255, 255}
                    : e.op == diff::Op::Delete ? Color{255, 90, 90, 255} : Color{90, 230, 120, 255};
            DrawLineEx(P(x, y), P(nx, ny), 3, c);
            x = nx; y = ny;
        }
    }
}

// ---------- main ----------
int main(int argc, char** argv) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 800, "Myers Diff Visualizer");
    SetWindowMinSize(900, 500);
    SetTargetFPS(60);
    gFont = LoadFontEx("C:/Windows/Fonts/consola.ttf", FS, nullptr, 0);   // falls back to raylib's font
    SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);

    App app;
    int nextSlot = 0;                       // which file the next dropped file replaces
    if (argc >= 3) { app.pathA = argv[1]; app.pathB = argv[2]; load(app); }

    while (!WindowShouldClose()) {
        if (IsFileDropped()) {
            FilePathList f = LoadDroppedFiles();
            for (unsigned i = 0; i < f.count; i++) {
                (nextSlot == 0 ? app.pathA : app.pathB) = f.paths[i];
                nextSlot ^= 1;
            }
            UnloadDroppedFiles(f);
            if (!app.pathA.empty() && !app.pathB.empty()) load(app);
            else app.status = "Got file A. Drop file B.";
        }
        if (IsKeyPressed(KEY_TAB)) app.tab ^= 1;
        if (IsKeyPressed(KEY_E)) exportUnified(app);

        const int W = GetScreenWidth(), H = GetScreenHeight();
        BeginDrawing();
        ClearBackground(BG);
        Rectangle content{0, (float)TOP_H, (float)W, (float)(H - TOP_H - BOTTOM_H)};
        if (!app.loaded) {
            txt("Drag file A and file B into this window", W / 2.0f - 190, H / 2.0f - 20, DIM);
        } else if (app.tab == 0) drawDiff(app, content);
        else drawGraph(app, content);

        // top bar
        DrawRectangle(0, 0, W, TOP_H, Color{18, 19, 24, 255});
        if (button({8, 5, 110, 28}, "Diff", app.tab == 0)) app.tab = 0;
        if (button({124, 5, 130, 28}, "Edit graph", app.tab == 1)) app.tab = 1;
        if (button({(float)W - 150, 5, 142, 28}, "Export (E)")) exportUnified(app);

        // bottom bar
        DrawRectangle(0, H - BOTTOM_H, W, BOTTOM_H, Color{18, 19, 24, 255});
        std::string info = app.status;
        if (app.loaded) {
            char b[160];
            snprintf(b, sizeof b, "  |  %zu vs %zu lines  |  Myers %.3f ms", app.A.size(), app.B.size(), app.myersMs);
            info += b;
            if (app.dpD >= 0) {
                snprintf(b, sizeof b, "  |  DP %.3f ms (D=%d %s)", app.dpMs, app.dpD, app.dpD == app.res.D ? "match" : "MISMATCH");
                info += b;
            }
        }
        txt(info, 8, H - BOTTOM_H + 4, DIM, 16);
        std::string hint = app.tab == 0 ? "wheel/PgUp/PgDn scroll  N/P next/prev change  Tab switch"
                                        : "Space play  Right step  R reset  Tab switch";
        txt(hint, W - txtW(hint, 16) - 8, H - BOTTOM_H + 4, DIM, 16);
        EndDrawing();
    }
    UnloadFont(gFont);
    CloseWindow();
}
