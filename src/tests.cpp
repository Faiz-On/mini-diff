// tests.cpp - correctness, optimality, edge cases and a small benchmark.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include "diff.hpp"
#include "editor.hpp"
#include "algorithms.hpp"
using namespace diff;
using Lines = std::vector<std::string>;

static std::mt19937 rng(12345);
static int rnd(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); }

// random file, then `edits` random single-line inserts/deletes
static Lines randomFile(int n, int vocab) {
    Lines f;
    for (int i = 0; i < n; i++) f.push_back("line " + std::to_string(rnd(0, vocab - 1)));
    return f;
}
static Lines mutate(Lines f, int edits, int vocab) {
    for (int i = 0; i < edits; i++) {
        if (!f.empty() && rnd(0, 1)) f.erase(f.begin() + rnd(0, (int)f.size() - 1));
        else f.insert(f.begin() + rnd(0, (int)f.size()), "new " + std::to_string(rnd(0, vocab)));
    }
    return f;
}

static int failures = 0;
// returns Myers D; checks script validity, apply()==B, and (if checkDp) D == DP's D
static int check(const Lines& A, const Lines& B, bool checkDp, const char* label) {
    auto ids = intern(A, B);
    auto m = myers(ids.a, ids.b, true);
    int cnt = 0;
    for (auto& e : m.script) cnt += e.op != Op::Keep;
    bool ok = cnt == m.D;
    try { ok = ok && apply(m.script, A, B) == B; } catch (...) { ok = false; }
    {                                 // patience: valid, never shorter than Myers
        auto p = patience(ids.a, ids.b);
        int edits = 0;
        for (auto& e : p.script) edits += e.op != Op::Keep;
        try { ok = ok && apply(p.script, A, B) == B; } catch (...) { ok = false; }
        ok = ok && p.D == edits && p.D >= m.D;
    }
    if (checkDp) {
        auto d = dp(ids.a, ids.b);
        try { ok = ok && apply(d.script, A, B) == B; } catch (...) { ok = false; }
        ok = ok && d.D == m.D;
    }
    for (int cap : {0, 3}) {          // force the linear-space version: same D, also a valid script
        auto l = myers(ids.a, ids.b, false, cap);
        try { ok = ok && apply(l.script, A, B) == B; } catch (...) { ok = false; }
        ok = ok && l.D == m.D;
    }
    if (!ok) { failures++; printf("FAIL: %s (|A|=%zu |B|=%zu)\n", label, A.size(), B.size()); }
    return m.D;
}

// ---- patches: an independent reader applies the exported text to A's bytes ----
static std::string applyPatch(const std::string& a, const std::string& patch) {
    auto split = [](const std::string& s) {              // keeps the "\n" of each line
        Lines out;
        for (size_t i = 0; i < s.size();) {
            size_t e = s.find('\n', i);
            e = e == std::string::npos ? s.size() : e + 1;
            out.push_back(s.substr(i, e - i));
            i = e;
        }
        return out;
    };
    if (patch.empty()) return a;
    const Lines src = split(a), p = split(patch);
    std::string out;
    size_t at = 0, i = 2;                                // skip the --- and +++ lines
    while (i < p.size()) {
        int as, al, bs, bl;
        if (sscanf(p[i].c_str(), "@@ -%d,%d +%d,%d @@", &as, &al, &bs, &bl) != 4) throw std::runtime_error("bad hunk");
        i++;
        const size_t start = al ? as - 1 : as;
        while (at < start) out += src.at(at++);
        while (al > 0 || bl > 0) {
            const char op = p.at(i)[0];
            std::string l = p[i].substr(1);
            i++;
            if (i < p.size() && p[i][0] == '\\') { l.pop_back(); i++; }
            if (op != '+') { if (src.at(at++) != l) throw std::runtime_error("context differs"); al--; }
            if (op != '-') { out += l; bl--; }
        }
    }
    while (at < src.size()) out += src[at++];
    return out;
}
static std::string slurp(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    std::ostringstream o; o << in.rdbuf(); return o.str();
}
static void checkPatch(const std::string& a, const std::string& b, int context, const char* label) {
    const auto dir = std::filesystem::temp_directory_path();
    const std::string fa = (dir / std::filesystem::u8path("diffpp_test_\xE6\x97\xA5.txt")).u8string(),   // non-ASCII name
                      fb = (dir / "diffpp_test_b.txt").u8string(), fp = (dir / "diffpp_test.patch").u8string();
    bool ok = false;
    try {
        writeFile(fa, a); writeFile(fb, b);
        const TextFile ta = readFile(fa), tb = readFile(fb);
        writeFile(fp, exactPatch(ta, tb, "a", "b", context));
        ok = slurp(fa) == a && fileText(ta) == a && fileText(tb) == b && applyPatch(a, slurp(fp)) == b;
    } catch (std::exception& e) { printf("%s\n", e.what()); }
    std::error_code ec;
    for (auto& f : {fa, fb, fp}) std::filesystem::remove(std::filesystem::u8path(f), ec);
    if (!ok) { failures++; printf("FAIL: patch, %s\n", label); }
}

int main(int argc, char** argv) {
    // ---- edge cases ----
    check({}, {}, true, "both empty");
    check({}, {"a", "b"}, true, "A empty");
    check({"a", "b"}, {}, true, "B empty");
    check({"x"}, {"x"}, true, "one line identical");
    check({"x"}, {"y"}, true, "one line different");
    check({"a", "b", "c"}, {"a", "b", "c"}, true, "identical");
    check({"a", "b", "c"}, {"d", "e", "f"}, true, "completely different");
    check({"a", "b", "c", "a", "b", "b", "a"}, {"c", "b", "a", "b", "a", "c"}, true, "Myers paper example");
    {
        Lines A, B;
        for (int i = 0; i < 500; i++) { A.push_back("a" + std::to_string(i)); B.push_back("b" + std::to_string(i)); }
        int D = check(A, B, false, "500 vs 500 disjoint");
        if (D != 1000) { failures++; printf("FAIL: disjoint D=%d expected 1000\n", D); }
    }
    printf("edge cases done\n");

    // ---- random pairs: Myers == DP, apply == B ----
    const int TRIALS = 5000;
    for (int t = 0; t < TRIALS; t++) {
        int vocab = rnd(2, 12), n = rnd(0, 60);
        Lines A = randomFile(n, vocab);
        Lines B = (t % 5 == 0) ? randomFile(rnd(0, 60), vocab)   // unrelated
                               : mutate(A, rnd(0, 15), vocab);   // similar
        check(A, B, true, "random pair");
    }
    printf("%d random pairs done\n", TRIALS);

    // ---- exported patches reproduce B byte for byte ----
    checkPatch("a\nb\nc\n", "a\nX\nc\nd\n", 3, "LF");
    checkPatch("a\r\nb\r\nc\r\n", "a\r\nX\r\nc\r\n", 3, "CRLF");
    checkPatch("a\nb\n", "a\r\nb\r\n", 3, "LF to CRLF");
    checkPatch("a\nb\n", "a\nb", 3, "final newline removed");
    checkPatch("a\nb", "a\nc", 3, "no final newline in either");
    checkPatch("", "x\ny", 3, "A empty");
    checkPatch("x\ny\n", "", 3, "B empty");
    checkPatch("same\n", "same\n", 3, "identical");
    const int PATCHES = 300;
    for (int t = 0; t < PATCHES; t++) {
        auto text = [](const Lines& f) {
            std::string s;
            for (size_t i = 0; i < f.size(); i++) {
                s += f[i];
                if (i + 1 < f.size() || rnd(0, 1)) s += rnd(0, 9) ? "\n" : "\r\n";
            }
            return s;
        };
        const Lines A = randomFile(rnd(0, 40), 8);
        checkPatch(text(A), text(mutate(A, rnd(0, 8), 8)), rnd(0, 4), "random, mixed line endings");
    }
    {   // whitespace ignored: "x" without a newline is kept, then a line is added after it
        const Lines ra = {std::string("x") + NO_NEWLINE}, rb = {"x ", "y"};
        const auto s = splitNewlineEdits({{Op::Keep, 0, 0}, {Op::Insert, -1, 1}}, ra, rb);
        if (applyPatch("x", toUnified(s, ra, rb, "a", "b")) != "x \ny\n") { failures++; printf("FAIL: kept last line\n"); }
    }
    printf("%d exported patches done\n", PATCHES + 8);

    // ---- editor: random edits against a plain string, then undo and redo everything ----
    auto expect = [](bool ok, const char* what) { if (!ok) { failures++; printf("FAIL: editor, %s\n", what); } };
    for (int t = 0; t < 400; t++) {
        TextFile f;
        for (int i = rnd(0, 6); i > 0; i--) {
            f.lines.push_back(std::string(rnd(0, 2), '\t') + "w" + std::to_string(rnd(0, 99)) + (rnd(0, 3) ? "" : " \xC3\xA9 x"));
            f.cr.push_back(rnd(0, 1));
        }
        f.finalNewline = rnd(0, 1) || f.lines.empty();
        const Lines A = f.lines;
        const std::string before = fileText(f);
        auto flat = [&] { std::string s; for (size_t i = 0; i < f.lines.size(); i++) s += (i ? "\n" : "") + f.lines[i]; return s; };
        Editor ed;
        ed.bind(&f);
        auto ids = intern(A, f.lines);
        auto script = myers(ids.a, ids.b).script;
        std::vector<std::string> states{flat()};
        bool ok = true;
        for (int k = 0; k < 25 && ok; k++) {
            const int L = f.lines.empty() ? 0 : rnd(0, (int)f.lines.size() - 1), L2 = f.lines.empty() ? 0 : rnd(0, (int)f.lines.size() - 1);
            auto snap = [&](int l) { return Pos{l, byteOfCol(ed.line(l), (float)rnd(0, 12))}; };
            ed.moveTo(snap(L), false);
            if (rnd(0, 2) == 0) ed.moveTo(snap(L2), true);
            std::string want = flat();
            auto offset = [&](Pos p) { size_t o = 0; for (int i = 0; i < p.line; i++) o += f.lines[i].size() + 1; return o + p.col; };
            const size_t a = offset(ed.selFrom()), b = offset(ed.selTo());
            const std::string ins[] = {"x", "two words", "a\nb", "\n", "", "\xC3\xA9\n\n"};
            const std::string& s = ins[rnd(0, 5)];
            ok = ok && ed.selected() == want.substr(a, b - a);
            want.replace(a, b - a, s);
            ed.insert(s);
            ok = ok && flat() == want && f.cr.size() == f.lines.size();
            for (auto& c : ed.changes) script = patchScript(script, c);
            ed.changes.clear();
            try { ok = ok && apply(script, A, f.lines) == f.lines; } catch (...) { ok = false; }
            if (flat() != states.back() || ed.dirty()) states.push_back(flat());
        }
        const std::string last = fileText(f);
        while (ed.undo()) {}
        ok = ok && fileText(f) == before && !ed.dirty();
        while (ed.redo()) {}
        ok = ok && flat() == states.back();
        (void)last;
        expect(ok, "random edits");
    }
    {
        TextFile f{{"  foo(bar);", "end"}, {1, 1}, true};
        Editor ed;
        ed.bind(&f);
        ed.end(false); ed.newline();
        for (const char* c : {"a", "b", "c"}) ed.insert(c, true);
        expect(fileText(f) == "  foo(bar);\r\n  abc\r\nend\r\n", "new lines keep indentation and CRLF");
        ed.undo();
        expect(f.lines[1] == "  ", "typing is undone as one step");
        ed.markSaved(); ed.undo(); expect(ed.dirty(), "undo past a save is a change");
        ed.redo(); expect(!ed.dirty(), "redo to the save is clean");
        ed.selectAll(); ed.backspace(false);
        expect(f.lines.empty() && fileText(f).empty(), "clearing everything gives an empty file");
        ed.insert("hi"); expect(fileText(f) == "hi\r\n", "typing into an empty file");
        ed.undo(); ed.undo(); expect(fileText(f) == "  foo(bar);\r\n  \r\nend\r\n", "undo restores it");
        ed.top(false); ed.moveRight(true, false); expect(ed.caret == Pos{0, 2}, "word right");
        ed.selectWord(Pos{0, 3}); expect(ed.selected() == "foo", "select word");
    }
    printf("editor done\n");

    // ---- patience, moved blocks, changed words, text search ----
    auto expect2 = [](bool ok, const char* what) { if (!ok) { failures++; printf("FAIL: %s\n", what); } };
    for (int t = 0; t < 1000; t++) {                     // every line unique: the LIS is the whole answer
        std::vector<int> A(rnd(0, 80)), B;
        for (size_t i = 0; i < A.size(); i++) A[i] = (int)i;
        B = A;
        std::shuffle(B.begin(), B.end(), rng);
        expect2(patience(A, B).D == myers(A, B).D, "patience is optimal on shuffled unique lines");
    }
    for (int t = 0; t < 3000; t++) {                     // moves: correct, no line used twice
        const Lines A = randomFile(rnd(0, 60), rnd(2, 40));
        Lines B = mutate(A, rnd(0, 4), 40);
        if (B.size() > 8) {                              // cut a block out and put it back elsewhere
            const int len = rnd(1, 6), at = rnd(0, (int)B.size() - len);
            Lines cut(B.begin() + at, B.begin() + at + len);
            B.erase(B.begin() + at, B.begin() + at + len);
            B.insert(B.begin() + rnd(0, (int)B.size()), cut.begin(), cut.end());
        }
        const auto ids = intern(A, B);
        const auto script = rnd(0, 1) ? myers(ids.a, ids.b).script : patience(ids.a, ids.b).script;
        std::vector<int> w;
        for (auto& l : A) w.push_back(lineWeight(l));
        std::vector<char> del(A.size(), 0), ins(B.size(), 0);
        for (auto& e : script) { if (e.op == Op::Delete) del[e.a] = 1; if (e.op == Op::Insert) ins[e.b] = 1; }
        bool ok = true;
        for (auto& mv : findMoves(script, ids.a, ids.b, w)) {
            int sum = 0;
            for (int k = 0; k < mv.len; k++) {
                ok = ok && del.at(mv.a + k) && ins.at(mv.b + k) && A[mv.a + k] == B[mv.b + k];
                del[mv.a + k] = ins[mv.b + k] = 0;
                sum += w[mv.a + k];
            }
            ok = ok && mv.len > 0 && sum >= 20;
        }
        expect2(ok, "moved blocks");
    }
    {
        Lines A = {"int first() {", "    return computeTheFirst();", "}", "", "a1", "a2", "a3", "a4", "a5", "a6"}, B;
        B.assign(A.begin() + 4, A.end());
        B.insert(B.end(), A.begin(), A.begin() + 4);
        const auto ids = intern(A, B);
        std::vector<int> w;
        for (auto& l : A) w.push_back(lineWeight(l));
        const auto mv = findMoves(myers(ids.a, ids.b).script, ids.a, ids.b, w);
        expect2(mv.size() == 1 && mv[0].a == 0 && mv[0].b == 6 && mv[0].len == 4, "a moved function is one block");
    }
    auto without = [](const std::string& s, const std::vector<Piece>& cut) {    // the rest of the line, without spaces
        std::string out;
        for (int i = 0; i < (int)s.size(); i++) {
            bool in = s[i] == ' ';
            for (auto& p : cut) in = in || (i >= p.start && i < p.start + p.len);
            if (!in) out += s[i];
        }
        return out;
    };
    for (int t = 0; t < 3000; t++) {
        auto sentence = [](int n) {
            static const char* W[] = {"int", "x", "=", "(", ")", "foo", ";", "\xC3\xA9t\xC3\xA9", "42", "  "};
            std::string s;
            for (int i = 0; i < n; i++) s += std::string(W[rnd(0, 9)]) + (rnd(0, 1) ? " " : "");
            return s;
        };
        const std::string a = sentence(rnd(0, 12)), b = rnd(0, 1) ? sentence(rnd(0, 12)) : a + sentence(1);
        const auto d = wordDiff(a, b);
        expect2(without(a, d.a) == without(b, d.b), "unmarked words are the same in both lines");
    }
    {
        const std::string a = "int total = price * count;", b = "long total = price + count;";
        const auto d = wordDiff(a, b);
        expect2(d.similar && d.a.size() == 2 && d.b.size() == 2 && a.substr(d.a[0].start, d.a[0].len) == "int" &&
                b.substr(d.b[1].start, d.b[1].len) == "+", "two separate words are marked separately");
        expect2(!wordDiff("return x;", "while (running) step();").similar, "unrelated lines are not similar");
    }
    for (int t = 0; t < 5000; t++) {                     // KMP against std::string::find
        std::string text, pat;
        for (int i = rnd(0, 60); i > 0; i--) text += (char)('a' + rnd(0, 1));
        for (int i = rnd(1, 6); i > 0; i--) pat += (char)('a' + rnd(0, 1));
        std::vector<int> want, got, upper;
        for (size_t at = text.find(pat); at != std::string::npos; at = text.find(pat, at + pat.size())) want.push_back((int)at);
        Kmp(pat, true).search(text, [&](int at) { got.push_back(at); });
        for (char& c : pat) c = (char)std::toupper(c);
        Kmp(pat, false).search(text, [&](int at) { upper.push_back(at); });
        expect2(got == want && upper == want, "KMP finds what std::string::find finds");
    }
    printf("patience, moves, words and search done\n");

    // ---- very different large files: switches to linear space by itself ----
    {
        Lines A, B;
        for (int i = 0; i < 6000; i++) { A.push_back("a" + std::to_string(i)); B.push_back("b" + std::to_string(i)); }
        for (int i = 0; i < 6000; i += 100) B[i] = A[i];
        const auto ids = intern(A, B);
        const auto r = myers(ids.a, ids.b);
        bool ok = r.D == 2 * (6000 - 60);
        try { ok = ok && apply(r.script, A, B) == B; } catch (...) { ok = false; }
        if (!ok) { failures++; printf("FAIL: large, D=%d\n", r.D); }
        printf("large files done\n");
    }
    printf(failures ? "\n%d FAILURES\n" : "\nALL TESTS PASSED\n", failures);

    // ---- benchmark ----
    if (argc > 1 && !strcmp(argv[1], "bench")) {
        auto time = [](auto fn) {
            auto t0 = std::chrono::steady_clock::now(); fn();
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        };
        for (int edits : {10, 100, 1000}) {
            Lines A = randomFile(50000, 100000), B = mutate(A, edits, 100000);
            Interned ids; Result r;
            double tInt = time([&] { ids = intern(A, B); });
            double tMy = time([&] { r = myers(ids.a, ids.b); });
            printf("50000 lines, %4d edits: D=%4d  intern %.1f ms  myers %.1f ms\n", edits, r.D, tInt, tMy);
        }
        Lines A = randomFile(2000, 5000), B = randomFile(2000, 5000);
        auto ids = intern(A, B); Result r1, r2;
        double tMy = time([&] { r1 = myers(ids.a, ids.b); });
        double tDp = time([&] { r2 = dp(ids.a, ids.b); });
        printf("2000 vs 2000 unrelated: D=%d  myers %.1f ms  dp %.1f ms\n", r1.D, tMy, tDp);
        for (int n : {10000, 20000}) {                   // the same lines in a random order
            std::vector<int> a(n), b;
            for (int i = 0; i < n; i++) a[i] = i;
            b = a;
            std::shuffle(b.begin(), b.end(), rng);
            tMy = time([&] { r1 = myers(a, b); });
            double tPa = time([&] { r2 = patience(a, b); });
            printf("%d shuffled lines: myers D=%d %.1f ms  patience D=%d %.1f ms\n", n, r1.D, tMy, r2.D, tPa);
        }
    }
    return failures != 0;
}
