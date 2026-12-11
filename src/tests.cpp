// tests.cpp - correctness, optimality, edge cases and a small benchmark.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include "diff.hpp"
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
    if (checkDp) {
        auto d = dp(ids.a, ids.b);
        try { ok = ok && apply(d.script, A, B) == B; } catch (...) { ok = false; }
        ok = ok && d.D == m.D;
    }
    if (!ok) { failures++; printf("FAIL: %s (|A|=%zu |B|=%zu)\n", label, A.size(), B.size()); }
    return m.D;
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
    }
    return failures != 0;
}
