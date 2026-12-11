// main.cpp - command-line front end (text mode). The raylib GUI will reuse diff.hpp.
#include <chrono>
#include <cstdio>
#include <cstring>
#include "diff.hpp"

int main(int argc, char** argv) {
    std::string fa, fb, unifiedOut;
    bool useDp = false, quiet = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--dp")) useDp = true;
        else if (!strcmp(argv[i], "--quiet")) quiet = true;
        else if (!strcmp(argv[i], "--unified") && i + 1 < argc) unifiedOut = argv[++i];
        else if (fa.empty()) fa = argv[i];
        else if (fb.empty()) fb = argv[i];
    }
    if (fb.empty()) {
        fprintf(stderr, "usage: %s A B [--dp] [--quiet] [--unified out.diff]\n", argv[0]);
        return 1;
    }
    try {
        auto A = diff::readLines(fa), B = diff::readLines(fb);
        auto ids = diff::intern(A, B);
        auto t0 = std::chrono::steady_clock::now();
        auto r = useDp ? diff::dp(ids.a, ids.b) : diff::myers(ids.a, ids.b);
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
        if (!quiet)
            for (auto& e : r.script) {
                if (e.op == diff::Op::Keep)        printf("  %s\n", A[e.a].c_str());
                else if (e.op == diff::Op::Delete) printf("\033[31m- %s\033[0m\n", A[e.a].c_str());
                else                               printf("\033[32m+ %s\033[0m\n", B[e.b].c_str());
            }
        fprintf(stderr, "%s: %zu vs %zu lines, D = %d, %.3f ms\n",
                useDp ? "DP" : "Myers", A.size(), B.size(), r.D, ms);
        if (!unifiedOut.empty()) {
            std::ofstream(unifiedOut) << diff::toUnified(r.script, A, B, fa, fb);
            fprintf(stderr, "wrote %s\n", unifiedOut.c_str());
        }
    } catch (std::exception& e) { fprintf(stderr, "error: %s\n", e.what()); return 1; }
}
