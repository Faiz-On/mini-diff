// diff.hpp - core diff engine: interning, Myers O(ND), LCS DP baseline,
// script verification and unified-diff export. Header-only, no GUI deps.
#pragma once
#include <algorithm>
#include <fstream>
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
inline std::vector<std::string> readLines(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<std::string> lines;
    std::string s;
    while (std::getline(in, s)) {
        if (!s.empty() && s.back() == '\r') s.pop_back();
        lines.push_back(s);
    }
    return lines;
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

// ---------- Myers O(ND) ----------
inline Result myers(const std::vector<int>& A, const std::vector<int>& B,
                    bool record = false) {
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

        for (int d = 0; d <= MAX && D < 0; d++) {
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
inline Result dp(const std::vector<int>& A, const std::vector<int>& B) {
    const int n = (int)A.size(), m = (int)B.size();
    std::vector<int> L((size_t)(n + 1) * (m + 1), 0);
    auto at = [&](int i, int j) -> int& { return L[(size_t)i * (m + 1) + j]; };
    for (int i = n - 1; i >= 0; i--)
        for (int j = m - 1; j >= 0; j--)
            at(i, j) = A[i] == B[j] ? at(i + 1, j + 1) + 1
                                    : std::max(at(i + 1, j), at(i, j + 1));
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
inline std::string toUnified(const std::vector<Edit>& s,
                             const std::vector<std::string>& A,
                             const std::vector<std::string>& B,
                             const std::string& nameA, const std::string& nameB,
                             int context = 3) {
    std::ostringstream out;
    out << "--- " << nameA << "\n+++ " << nameB << "\n";
    const int total = (int)s.size();
    std::vector<int> aBefore(total + 1, 0), bBefore(total + 1, 0);
    std::vector<int> changes;
    for (int i = 0; i < total; i++) {
        aBefore[i + 1] = aBefore[i] + (s[i].a >= 0);
        bBefore[i + 1] = bBefore[i] + (s[i].b >= 0);
        if (s[i].op != Op::Keep) changes.push_back(i);
    }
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

} // namespace diff
