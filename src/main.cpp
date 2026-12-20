// main.cpp - command-line front end (text mode). The raylib GUI uses the same diff.hpp.
#include <chrono>
#include <cstdio>
#include "algorithms.hpp"

std::vector<std::string> utf8Args(int argc, char** argv);   // args.cpp
static const double DP_MAX_CELLS = 25e6;                    // --dp table limit, about 100 MB

int main(int argc, char** argv) {
    const std::vector<std::string> args = utf8Args(argc, argv);
    std::vector<std::string> files;
    std::string unifiedOut, bad;
    bool useDp = false, usePatience = false, quiet = false;
    for (size_t i = 1; i < args.size(); i++) {
        const std::string& a = args[i];
        if (a == "--dp") useDp = true;
        else if (a == "--patience") usePatience = true;
        else if (a == "--quiet") quiet = true;
        else if (a == "--unified") {
            if (i + 1 < args.size()) unifiedOut = args[++i];
            else bad = "--unified needs a file name";
        }
        else if (a.size() > 1 && a[0] == '-') bad = "unknown option " + a;
        else files.push_back(a);
    }
    if (useDp && usePatience) bad = "choose --dp or --patience, not both";
    if (bad.empty() && files.size() != 2) bad = "expected two files";
    if (!bad.empty()) {
        fprintf(stderr, "error: %s\nusage: mydiff A B [--dp | --patience] [--quiet] [--unified out.diff]\n", bad.c_str());
        return 1;
    }
    const std::string &fa = files[0], &fb = files[1];
    try {
        const diff::TextFile ta = diff::readFile(fa), tb = diff::readFile(fb);
        const auto &A = ta.lines, &B = tb.lines;
        if (useDp && (double)(A.size() + 1) * (B.size() + 1) > DP_MAX_CELLS)
            throw std::runtime_error("these files are too large for --dp, whose table needs N x M cells");
        auto ids = diff::intern(A, B);
        auto t0 = std::chrono::steady_clock::now();
        auto r = useDp ? diff::dp(ids.a, ids.b) : usePatience ? diff::patience(ids.a, ids.b) : diff::myers(ids.a, ids.b);
        double ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
        if (!quiet)
            for (auto& e : r.script) {
                if (e.op == diff::Op::Keep)        printf("  %s\n", A[e.a].c_str());
                else if (e.op == diff::Op::Delete) printf("\033[31m- %s\033[0m\n", A[e.a].c_str());
                else                               printf("\033[32m+ %s\033[0m\n", B[e.b].c_str());
            }
        fflush(stdout);
        fprintf(stderr, "%s: %zu vs %zu lines, D = %d, %.3f ms\n",
                useDp ? "DP" : usePatience ? "Patience" : "Myers", A.size(), B.size(), r.D, ms);
        if (r.D == 0 && diff::rawLines(ta) != diff::rawLines(tb))
            fprintf(stderr, "note: the text is the same, but the line endings differ\n");
        if (!unifiedOut.empty()) {
            diff::writeFile(unifiedOut, diff::exactPatch(ta, tb, fa, fb, 3, usePatience ? diff::patience : diff::Solver()));
            fprintf(stderr, "wrote %s\n", unifiedOut.c_str());
        }
    } catch (std::bad_alloc&) { fprintf(stderr, "error: not enough memory\n"); return 1;
    } catch (std::exception& e) { fprintf(stderr, "error: %s\n", e.what()); return 1; }
}
