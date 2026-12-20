// diff.hpp - core diff engine: interning, Myers O(ND), LCS DP baseline,
// script verification and unified-diff export. Header-only, no GUI deps.
#pragma once
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <stack>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace diff {

enum class Op : char { Keep = ' ', Delete = '-', Insert = '+' };

// a = index into file A (-1 for Insert), b = index into file B (-1 for Delete)
struct Edit { Op op; int a; int b; };

// One point the Myers search touched, in full edit-graph coordinates
// (x along A, y along B), tagged with the round d that reached it.
struct Visit { int x, y, d; };

struct Result {
    std::vector<Edit> script;   // edits in forward order
    int D = 0;                  // number of inserts + deletes
    std::vector<Visit> visited; // filled only when record == true
};

// ---------- input ----------
// The comparison works on lines without their line endings; what was stripped is
// remembered so that exported patches can reproduce the files byte for byte.
struct TextFile {
    std::vector<std::string> lines;   // text only, no "\n" or "\r\n"
    std::vector<char> cr;             // cr[i] = 1 when line i ended with "\r\n"
    bool finalNewline = true;         // false when the last line has no "\n"
};

// Paths are UTF-8 everywhere in this project (Windows needs the conversion).
inline TextFile readFile(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    TextFile f;
    std::string s;
    while (std::getline(in, s)) {
        f.finalNewline = !in.eof();   // getline hit the end of the file before a "\n"
        const bool cr = !s.empty() && s.back() == '\r';
        if (cr) s.pop_back();
        f.cr.push_back(cr);
        f.lines.push_back(s);
    }
    return f;
}

inline void writeFile(const std::string& path, const std::string& text) {
    std::ofstream out(std::filesystem::u8path(path), std::ios::binary);   // binary: no "\n" -> "\r\n"
    out << text;
    out.close();
    if (!out) throw std::runtime_error("cannot write " + path);
}

// The file's exact contents, the inverse of readFile().
inline std::string fileText(const TextFile& f) {
    std::string out;
    for (size_t i = 0; i < f.lines.size(); i++) {
        out += f.lines[i];
        if (i + 1 < f.lines.size() || f.finalNewline) out += f.cr[i] ? "\r\n" : "\n";
    }
    return out;
}

// Exact lines for patches: "\r" is kept, and a last line without a newline carries the
// marker that the unified format puts after it. Equal strings mean equal bytes in the file.
static const char* const NO_NEWLINE = "\n\\ No newline at end of file";
inline std::vector<std::string> rawLines(const TextFile& f) {
    std::vector<std::string> out = f.lines;
    for (size_t i = 0; i < out.size(); i++) if (f.cr[i]) out[i] += '\r';
    if (!f.finalNewline && !out.empty()) out.back() += NO_NEWLINE;
    return out;
}

// ---------- hash table: line -> integer ID ----------
struct Interned { std::vector<int> a, b; };

inline Interned intern(const std::vector<std::string>& A,
                       const std::vector<std::string>& B) {
    std::unordered_map<std::string, int> ids;
    ids.reserve((A.size() + B.size()) * 2 + 1);
    auto id = [&](const std::string& s) {
        return ids.emplace(s, (int)ids.size()).first->second;
    };
    Interned out;
    out.a.reserve(A.size());
    out.b.reserve(B.size());
    for (auto& s : A) out.a.push_back(id(s));
    for (auto& s : B) out.b.push_back(id(s));
    return out;
}

// ---------- Myers in linear space (for very different files) ----------
// myers() below saves the frontier of every round, about 4*D*D bytes. When D is large this
// version takes over: it searches from both ends at once, finds a point in the middle of an
// optimal path, and solves the two halves separately. It is still optimal, and needs only
// O(N + M) memory. IDs must be >= 0, as intern() makes them.
inline Result myersLinear(const std::vector<int>& A, const std::vector<int>& B) {
    const int n = (int)A.size(), m = (int)B.size();
    std::vector<char> del(n, 0), ins(m, 0);

    // A line that never occurs in the other file cannot be kept, so settle it right away.
    int top = 0;
    for (int v : A) top = std::max(top, v);
    for (int v : B) top = std::max(top, v);
    std::vector<char> inA(top + 1, 0), inB(top + 1, 0);
    for (int v : A) inA[v] = 1;
    for (int v : B) inB[v] = 1;
    std::vector<int> ia, ib;                       // positions still to be compared
    for (int i = 0; i < n; i++) if (inB[A[i]]) ia.push_back(i); else del[i] = 1;
    for (int j = 0; j < m; j++) if (inA[B[j]]) ib.push_back(j); else ins[j] = 1;
    auto same = [&](int i, int j) { return A[ia[i]] == B[ib[j]]; };

    struct Box { int a0, a1, b0, b1; };
    std::stack<Box> todo;
    todo.push({0, (int)ia.size(), 0, (int)ib.size()});
    std::vector<int> F, R;                         // furthest x per diagonal: forward, reverse
    const int NONE = -1;                           // diagonal not reached inside the box
    while (!todo.empty()) {
        Box q = todo.top(); todo.pop();
        while (q.a0 < q.a1 && q.b0 < q.b1 && same(q.a0, q.b0)) { q.a0++; q.b0++; }
        while (q.a0 < q.a1 && q.b0 < q.b1 && same(q.a1 - 1, q.b1 - 1)) { q.a1--; q.b1--; }
        const int N = q.a1 - q.a0, M = q.b1 - q.b0;
        if (N == 0 || M == 0) {
            for (int i = q.a0; i < q.a1; i++) del[ia[i]] = 1;
            for (int j = q.b0; j < q.b1; j++) ins[ib[j]] = 1;
            continue;
        }
        const int delta = N - M, off = M + 1;      // diagonals run from -M to N
        F.assign(N + M + 3, NONE);
        R.assign(N + M + 3, NONE);
        auto furthest = [&](const std::vector<int>& V, int d, int k) {
            if (d == 0) return 0;
            int x = NONE, down = V[off + k + 1], right = V[off + k - 1];
            if (down != NONE && down - k <= M) x = down;
            if (right != NONE && right < N) x = std::max(x, right + 1);
            return x;
        };
        int sx = 0, sy = 0;
        for (int d = 0, found = 0; !found; d++) {
            int lo = -d, hi = d;                   // stay inside the box, keep the parity of d
            if (lo < -M) lo = -M + ((d - M) & 1);
            if (hi > N)  hi = N - ((d - N) & 1);
            for (int k = lo; k <= hi && !found; k += 2) {
                int x = furthest(F, d, k);
                if (x != NONE)
                    while (x < N && x - k < M && same(q.a0 + x, q.b0 + x - k)) x++;
                F[off + k] = x;
                const int r = delta - k;           // the same diagonal, seen from the end
                if ((delta & 1) && x != NONE && std::abs(r) <= d - 1 && R[off + r] != NONE && x + R[off + r] >= N) {
                    sx = x; sy = x - k; found = 1;
                }
            }
            for (int k = lo; k <= hi && !found; k += 2) {
                int x = furthest(R, d, k);
                if (x != NONE)
                    while (x < N && x - k < M && same(q.a1 - 1 - x, q.b1 - 1 - (x - k))) x++;
                R[off + k] = x;
                const int f = delta - k;
                if (!(delta & 1) && x != NONE && std::abs(f) <= d && F[off + f] != NONE && x + F[off + f] >= N) {
                    sx = N - x; sy = M - (x - k); found = 1;
                }
            }
        }
        todo.push({q.a0, q.a0 + sx, q.b0, q.b0 + sy});
        todo.push({q.a0 + sx, q.a1, q.b0 + sy, q.b1});
    }

    Result res;
    for (int i = 0, j = 0; i < n || j < m;) {
        if (i < n && del[i])      { res.script.push_back({Op::Delete, i++, -1}); res.D++; }
        else if (j < m && ins[j]) { res.script.push_back({Op::Insert, -1, j++}); res.D++; }
        else                      { res.script.push_back({Op::Keep, i++, j++}); }
    }
    return res;
}

// ---------- Myers O(ND) ----------
static const int TRACE_MAX = 4000;   // rounds whose frontiers are saved: at most about 64 MB

inline Result myers(const std::vector<int>& A, const std::vector<int>& B,
                    bool record = false, int traceMax = TRACE_MAX) {
    Result res;
    const int n = (int)A.size(), m = (int)B.size();

    // optimisation: strip common prefix and suffix
    int pre = 0;
    while (pre < n && pre < m && A[pre] == B[pre]) pre++;
    int suf = 0;
    while (suf < n - pre && suf < m - pre && A[n - 1 - suf] == B[m - 1 - suf]) suf++;

    const int N = n - pre - suf, M = m - pre - suf, MAX = N + M;

    // The stack receives edits last-to-first; popping gives forward order.
    std::stack<Edit> st;
    for (int i = 0; i < suf; i++) st.push({Op::Keep, n - 1 - i, m - 1 - i});

    if (MAX > 0) {
        std::vector<int> V(2 * MAX + 3, 0);   // frontier: furthest x per diagonal k
        const int off = MAX + 1;
        std::vector<std::vector<int>> trace;  // trace[d] = V[-d..d] after round d
        int D = -1;

        for (int d = 0; d <= MAX && d <= traceMax && D < 0; d++) {
            for (int k = -d; k <= d; k += 2) {
                int x;
                if (k == -d || (k != d && V[off + k - 1] < V[off + k + 1]))
                    x = V[off + k + 1];       // move down  (insert)
                else
                    x = V[off + k - 1] + 1;   // move right (delete)
                int y = x - k;
                if (record && x <= N && y <= M)
                    res.visited.push_back({x + pre, y + pre, d});
                while (x < N && y < M && A[pre + x] == B[pre + y]) { x++; y++; }
                if (record && x <= N && y <= M)
                    res.visited.push_back({x + pre, y + pre, d});
                V[off + k] = x;
                if (x >= N && y >= M) { D = d; break; }
            }
            trace.emplace_back(V.begin() + off - d, V.begin() + off + d + 1);
        }
        if (D < 0) return myersLinear(A, B);        // too many rounds to save
        res.D = D;

        // backtrack from (N, M) using the saved frontiers
        int x = N, y = M;
        for (int d = D; d > 0; d--) {
            const auto& v = trace[d - 1];
            auto get = [&](int kk) { return v[kk + (d - 1)]; };
            int k = x - y;
            bool fromInsert = (k == -d || (k != d && get(k - 1) < get(k + 1)));
            int pk = fromInsert ? k + 1 : k - 1;
            int px = get(pk), py = px - pk;
            int mx = fromInsert ? px : px + 1;      // point right after the edit
            int my = fromInsert ? py + 1 : py;
            while (x > mx && y > my) {              // the snake (matching lines)
                st.push({Op::Keep, pre + x - 1, pre + y - 1});
                x--; y--;
            }
            if (fromInsert) st.push({Op::Insert, -1, pre + py});
            else            st.push({Op::Delete, pre + px, -1});
            x = px; y = py;
        }
        while (x > 0) {                             // initial snake at d = 0
            st.push({Op::Keep, pre + x - 1, pre + y - 1});
            x--; y--;
        }
    }

    for (int i = pre - 1; i >= 0; i--) st.push({Op::Keep, i, i});

    res.script.reserve(st.size());
    while (!st.empty()) { res.script.push_back(st.top()); st.pop(); }
    return res;
}

// ---------- LCS dynamic programming baseline, O(NM) ----------
// at(i, j) = length of the longest common subsequence of A[i..] and B[j..].
// The table takes 4*(N+1)*(M+1) bytes, so callers check the input size first.
struct LcsTable {
    int n = 0, m = 0;
    std::vector<int> cells;
    int& at(int i, int j) { return cells[(size_t)i * (m + 1) + j]; }
    int at(int i, int j) const { return cells[(size_t)i * (m + 1) + j]; }
};
inline LcsTable lcsTable(const std::vector<int>& A, const std::vector<int>& B) {   // filled from the last cell back
    LcsTable t;
    t.n = (int)A.size(); t.m = (int)B.size();
    t.cells.assign((size_t)(t.n + 1) * (t.m + 1), 0);
    for (int i = t.n - 1; i >= 0; i--)
        for (int j = t.m - 1; j >= 0; j--)
            t.at(i, j) = A[i] == B[j] ? t.at(i + 1, j + 1) + 1
                                      : std::max(t.at(i + 1, j), t.at(i, j + 1));
    return t;
}
// Walks from cell (0, 0) to the end and reads the script off the table.
inline Result lcsPath(const LcsTable& t, const std::vector<int>& A, const std::vector<int>& B) {
    const int n = t.n, m = t.m;
    auto at = [&](int i, int j) { return t.at(i, j); };
    Result res;
    int i = 0, j = 0;
    while (i < n && j < m) {
        if (A[i] == B[j])                    { res.script.push_back({Op::Keep, i, j}); i++; j++; }
        else if (at(i + 1, j) >= at(i, j + 1)) { res.script.push_back({Op::Delete, i, -1}); i++; res.D++; }
        else                                 { res.script.push_back({Op::Insert, -1, j}); j++; res.D++; }
    }
    while (i < n) { res.script.push_back({Op::Delete, i++, -1}); res.D++; }
    while (j < m) { res.script.push_back({Op::Insert, -1, j++}); res.D++; }
    return res;
}
inline Result dp(const std::vector<int>& A, const std::vector<int>& B) { return lcsPath(lcsTable(A, B), A, B); }

// ---------- verification ----------
// Applies the script to A and returns the resulting lines. Throws if the
// script is inconsistent with A or B (wrong indices, "kept" lines differ).
inline std::vector<std::string> apply(const std::vector<Edit>& script,
                                      const std::vector<std::string>& A,
                                      const std::vector<std::string>& B) {
    std::vector<std::string> out;
    size_t ai = 0, bi = 0;
    for (auto& e : script) {
        if (e.op == Op::Delete) {
            if (e.a != (int)ai || ai >= A.size()) throw std::runtime_error("bad delete");
            ai++;
        } else if (e.op == Op::Insert) {
            if (e.b != (int)bi || bi >= B.size()) throw std::runtime_error("bad insert");
            out.push_back(B[bi++]);
        } else {
            if (e.a != (int)ai || e.b != (int)bi || ai >= A.size() || bi >= B.size() ||
                A[ai] != B[bi]) throw std::runtime_error("bad keep");
            out.push_back(A[ai]); ai++; bi++;
        }
    }
    if (ai != A.size()) throw std::runtime_error("script did not consume all of A");
    return out;
}

// ---------- unified diff export ----------
// Pass rawLines() here to get a patch that reproduces the file exactly.
// Returns an empty string when there is nothing to change.
inline std::string toUnified(const std::vector<Edit>& s,
                             const std::vector<std::string>& A,
                             const std::vector<std::string>& B,
                             const std::string& nameA, const std::string& nameB,
                             int context = 3) {
    std::ostringstream out;
    const int total = (int)s.size();
    std::vector<int> aBefore(total + 1, 0), bBefore(total + 1, 0);
    std::vector<int> changes;
    for (int i = 0; i < total; i++) {
        aBefore[i + 1] = aBefore[i] + (s[i].a >= 0);
        bBefore[i + 1] = bBefore[i] + (s[i].b >= 0);
        if (s[i].op != Op::Keep) changes.push_back(i);
    }
    if (changes.empty()) return "";
    out << "--- " << nameA << "\n+++ " << nameB << "\n";
    size_t c = 0;
    while (c < changes.size()) {
        int lo = std::max(0, changes[c] - context);
        int hi = std::min(total, changes[c] + 1 + context);
        size_t last = c;
        while (last + 1 < changes.size() && changes[last + 1] - context <= hi) {
            last++;
            hi = std::min(total, changes[last] + 1 + context);
        }
        int aLen = aBefore[hi] - aBefore[lo], bLen = bBefore[hi] - bBefore[lo];
        out << "@@ -" << (aLen ? aBefore[lo] + 1 : aBefore[lo]) << "," << aLen
            << " +" << (bLen ? bBefore[lo] + 1 : bBefore[lo]) << "," << bLen << " @@\n";
        for (int i = lo; i < hi; i++) {
            const Edit& e = s[i];
            out << (char)e.op << (e.op == Op::Insert ? B[e.b] : A[e.a]) << "\n";
        }
        c = last + 1;
    }
    return out.str();
}

// A last line without a newline cannot be "kept" next to one that has it (this happens when
// whitespace is ignored): the patch has to replace that line.
inline std::vector<Edit> splitNewlineEdits(const std::vector<Edit>& s, const std::vector<std::string>& rawA,
                                           const std::vector<std::string>& rawB) {
    auto bare = [](const std::string& l) { return l.find('\n') != std::string::npos; };
    std::vector<Edit> out;
    for (auto& e : s) {
        if (e.op == Op::Keep && bare(rawA[e.a]) != bare(rawB[e.b])) {
            out.push_back({Op::Delete, e.a, -1});
            out.push_back({Op::Insert, -1, e.b});
        } else out.push_back(e);
    }
    return out;
}

// Byte-exact patch from file a to file b, whatever their line endings.
using Solver = std::function<Result(const std::vector<int>&, const std::vector<int>&)>;
inline std::string exactPatch(const TextFile& a, const TextFile& b, const std::string& nameA,
                              const std::string& nameB, int context = 3, const Solver& solve = nullptr) {
    const auto ra = rawLines(a), rb = rawLines(b);
    const auto ids = intern(ra, rb);
    return toUnified((solve ? solve(ids.a, ids.b) : myers(ids.a, ids.b)).script, ra, rb, nameA, nameB, context);
}

} // namespace diff
