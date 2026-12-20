// algorithms.hpp - what is built on top of the core engine in diff.hpp:
//   patience()     a third diff algorithm: hash table + longest increasing subsequence
//   findMoves()    blocks of lines that were moved, not rewritten: hash table
//   wordDiff()     the words that changed inside a line: Myers on words
//   Kmp            text search: Knuth-Morris-Pratt
//   randomIds(), mutateIds()   input for the benchmark
// No GUI code.
#pragma once
#include <cctype>
#include <random>
#include <utility>
#include "diff.hpp"

namespace diff
{

    // ---------- patience diff ----------
    // Lines that occur exactly once in both files are reliable anchors. The longest set of anchors
    // whose order is the same in both files is a longest increasing subsequence, found in O(U log U)
    // with binary search. The gaps between the anchors are solved the same way; a gap without anchors
    // goes to Myers. The result is always correct but not always the shortest script.
    // IDs must be >= 0, as intern() makes them.

    // Indices of a longest strictly increasing subsequence. All values must be different.
    inline std::vector<int> longestIncreasing(const std::vector<int> &v)
    {
        std::vector<int> tails; // tails[k] = index of the smallest end of a run of length k + 1
        std::vector<int> before(v.size(), -1);
        for (int i = 0; i < (int)v.size(); i++)
        {
            auto it = std::lower_bound(tails.begin(), tails.end(), v[i], [&](int t, int value)
                                       { return v[t] < value; });
            if (it != tails.begin())
                before[i] = *(it - 1);
            if (it == tails.end())
                tails.push_back(i);
            else
                *it = i;
        }
        std::vector<int> out;
        for (int i = tails.empty() ? -1 : tails.back(); i >= 0; i = before[i])
            out.push_back(i);
        std::reverse(out.begin(), out.end());
        return out;
    }

    inline Result patience(const std::vector<int> &A, const std::vector<int> &B)
    {
        const int n = (int)A.size(), m = (int)B.size();
        int top = 0;
        for (int v : A)
            top = std::max(top, v);
        for (int v : B)
            top = std::max(top, v);
        std::vector<int> inA(top + 1, 0), inB(top + 1, 0), whereB(top + 1, 0); // per line ID, inside the current gap
        std::vector<int> partner(n, -1);                                       // line of B that each line of A is matched with

        struct Box
        {
            int a0, a1, b0, b1;
        };
        std::stack<Box> todo;
        todo.push({0, n, 0, m});
        while (!todo.empty())
        {
            Box q = todo.top();
            todo.pop();
            while (q.a0 < q.a1 && q.b0 < q.b1 && A[q.a0] == B[q.b0])
                partner[q.a0++] = q.b0++;
            while (q.a0 < q.a1 && q.b0 < q.b1 && A[q.a1 - 1] == B[q.b1 - 1])
                partner[--q.a1] = --q.b1;
            if (q.a0 == q.a1 || q.b0 == q.b1)
                continue;

            for (int i = q.a0; i < q.a1; i++)
                inA[A[i]]++;
            for (int j = q.b0; j < q.b1; j++)
            {
                inB[B[j]]++;
                whereB[B[j]] = j;
            }
            std::vector<int> ua, ub; // the anchors: positions in A, and in B
            for (int i = q.a0; i < q.a1; i++)
                if (inA[A[i]] == 1 && inB[A[i]] == 1)
                {
                    ua.push_back(i);
                    ub.push_back(whereB[A[i]]);
                }
            for (int i = q.a0; i < q.a1; i++)
                inA[A[i]] = 0;
            for (int j = q.b0; j < q.b1; j++)
                inB[B[j]] = 0;

            if (ua.empty())
            {
                const Result r = myers(std::vector<int>(A.begin() + q.a0, A.begin() + q.a1),
                                       std::vector<int>(B.begin() + q.b0, B.begin() + q.b1));
                for (auto &e : r.script)
                    if (e.op == Op::Keep)
                        partner[q.a0 + e.a] = q.b0 + e.b;
                continue;
            }
            int a = q.a0, b = q.b0;
            for (int k : longestIncreasing(ub))
            {
                partner[ua[k]] = ub[k];
                todo.push({a, ua[k], b, ub[k]});
                a = ua[k] + 1;
                b = ub[k] + 1;
            }
            todo.push({a, q.a1, b, q.b1});
        }

        Result res;
        res.script.reserve((size_t)n + m);
        for (int i = 0, j = 0; i < n || j < m;)
        {
            if (i < n && partner[i] == j)
            {
                res.script.push_back({Op::Keep, i++, j++});
            }
            else if (i < n && partner[i] < 0)
            {
                res.script.push_back({Op::Delete, i++, -1});
                res.D++;
            }
            else
            {
                res.script.push_back({Op::Insert, -1, j++});
                res.D++;
            }
        }
        return res;
    }

    // ---------- moved blocks ----------
    struct Move
    {
        int a, b, len;
    }; // lines a.. of A were moved to b.. of B

    // Finds runs of deleted lines that were inserted again somewhere else. A hash table gives the
    // deleted lines with the same content as an inserted line; each hit is extended to a whole block.
    // weight[i] = letters and digits in line i of A. Blocks below minWeight (braces, blank lines) are ignored.
    inline std::vector<Move> findMoves(const std::vector<Edit> &script, const std::vector<int> &A, const std::vector<int> &B,
                                       const std::vector<int> &weight, int minWeight = 20)
    {
        const int n = (int)A.size(), m = (int)B.size();
        std::vector<char> del(n, 0), ins(m, 0); // still free to be part of a move
        for (auto &e : script)
        {
            if (e.op == Op::Delete)
                del[e.a] = 1;
            if (e.op == Op::Insert)
                ins[e.b] = 1;
        }
        std::unordered_map<int, std::vector<int>> where;
        for (int i = 0; i < n; i++)
            if (del[i])
                where[A[i]].push_back(i);

        const size_t COMMON = 32; // a line deleted this often does not start a block
        std::vector<Move> found;
        std::unordered_map<int, int> covered; // per diagonal b - a: B lines before this one are in a block
        for (int j = 0; j < m; j++)
        {
            if (!ins[j])
                continue;
            const auto it = where.find(B[j]);
            if (it == where.end() || it->second.size() > COMMON)
                continue;
            for (int i : it->second)
            {
                int &until = covered[j - i];
                if (j < until)
                    continue;
                int a = i, b = j, len = 1;
                while (a > 0 && b > 0 && del[a - 1] && ins[b - 1] && A[a - 1] == B[b - 1])
                {
                    a--;
                    b--;
                    len++;
                }
                while (a + len < n && b + len < m && del[a + len] && ins[b + len] && A[a + len] == B[b + len])
                    len++;
                until = b + len;
                found.push_back({a, b, len});
            }
        }
        std::sort(found.begin(), found.end(), [](const Move &x, const Move &y) { // longest first
            return x.len != y.len ? x.len > y.len : (x.b != y.b ? x.b < y.b : x.a < y.a);
        });
        std::vector<Move> out;
        for (auto &f : found)
            for (int k = 0; k < f.len;)
            { // keep the parts that no longer block has taken
                int e = k, w = 0;
                while (e < f.len && del[f.a + e] && ins[f.b + e])
                {
                    w += weight[f.a + e];
                    e++;
                }
                if (w >= minWeight)
                {
                    out.push_back({f.a + k, f.b + k, e - k});
                    for (int t = k; t < e; t++)
                        del[f.a + t] = ins[f.b + t] = 0;
                }
                k = std::max(e, k + 1);
            }
        return out;
    }

    // Letters and digits in a line (bytes of other alphabets count as letters).
    inline bool wordByte(unsigned char c) { return std::isalnum(c) || c == '_' || c >= 128; }
    inline int lineWeight(const std::string &s)
    {
        int w = 0;
        for (unsigned char c : s)
            w += wordByte(c);
        return w;
    }

    // ---------- changed words inside a line ----------
    struct Piece
    {
        int start, len;
    }; // bytes of the line
    struct WordDiff
    {
        bool similar = false;    // false: too little in common, so the whole line changed
        std::vector<Piece> a, b; // what changed in each line
    };

    // Words, runs of spaces, and single symbols.
    inline std::vector<Piece> splitWords(const std::string &s)
    {
        std::vector<Piece> out;
        auto kind = [](unsigned char c)
        { return wordByte(c) ? 1 : (c == ' ' || c == '\t' ? 2 : 0); };
        for (size_t i = 0; i < s.size();)
        {
            size_t j = i + 1;
            const int k = kind(s[i]);
            while (k != 0 && j < s.size() && kind(s[j]) == k)
                j++;
            out.push_back({(int)i, (int)(j - i)});
            i = j;
        }
        return out;
    }

    inline WordDiff wordDiff(const std::string &la, const std::string &lb)
    {
        WordDiff out;
        const auto pa = splitWords(la), pb = splitWords(lb);
        if (pa.size() > 1500 || pb.size() > 1500)
            return out; // not a line of text any more
        std::vector<std::string> wa, wb;
        for (auto &p : pa)
            wa.push_back(la.substr(p.start, p.len));
        for (auto &p : pb)
            wb.push_back(lb.substr(p.start, p.len));
        const auto ids = intern(wa, wb);
        const auto script = myers(ids.a, ids.b).script;

        auto blank = [](const std::string &w)
        { return w[0] == ' ' || w[0] == '\t'; };
        int kept = 0, sizeA = 0, sizeB = 0; // characters, without spaces
        for (auto &w : wa)
            if (!blank(w))
                sizeA += (int)w.size();
        for (auto &w : wb)
            if (!blank(w))
                sizeB += (int)w.size();
        auto add = [](std::vector<Piece> &v, Piece p, const std::string &line)
        {
            if (!v.empty())
            { // join changes with only spaces between them
                const int end = v.back().start + v.back().len;
                if (line.find_first_not_of(" \t", end) >= (size_t)p.start)
                {
                    v.back().len = p.start + p.len - v.back().start;
                    return;
                }
            }
            v.push_back(p);
        };
        for (auto &e : script)
        {
            if (e.op == Op::Delete)
                add(out.a, pa[e.a], la);
            else if (e.op == Op::Insert)
                add(out.b, pb[e.b], lb);
            else if (!blank(wa[e.a]))
                kept += (int)wa[e.a].size();
        }
        out.similar = kept > 0 && kept * 3 >= std::min(sizeA, sizeB);
        return out;
    }

    // ---------- text search: Knuth-Morris-Pratt ----------
    // fail[k] = length of the longest proper prefix of the pattern that is also a suffix of its first
    // k + 1 characters. After a mismatch the search continues from there and never steps back in the text,
    // so it takes O(text + pattern).
    class Kmp
    {
    public:
        Kmp(const std::string &pattern, bool matchCase) : p(pattern), exact(matchCase), fail(pattern.size(), 0)
        {
            for (char &c : p)
                c = fold(c);
            for (size_t i = 1, k = 0; i < p.size(); i++)
            {
                while (k > 0 && p[i] != p[k])
                    k = fail[k - 1];
                if (p[i] == p[k])
                    k++;
                fail[i] = k;
            }
        }
        // Calls hit(start) for every match, from left to right, without overlaps.
        template <class F>
        void search(const std::string &text, F hit) const
        {
            if (p.empty())
                return;
            size_t k = 0;
            for (size_t i = 0; i < text.size(); i++)
            {
                const char c = fold(text[i]);
                while (k > 0 && c != p[k])
                    k = fail[k - 1];
                if (c == p[k])
                    k++;
                if (k == p.size())
                {
                    hit((int)(i + 1 - k));
                    k = 0;
                }
            }
        }

    private:
        char fold(char c) const { return exact || (unsigned char)c >= 128 ? c : (char)std::tolower((unsigned char)c); }
        std::string p;
        bool exact;
        std::vector<size_t> fail;
    };

    // ---------- benchmark input ----------
    // n random line IDs, mostly different from each other, as in real files.
    inline std::vector<int> randomIds(int n, std::mt19937 &rng)
    {
        std::vector<int> v(n);
        for (int &x : v)
            x = (int)(rng() % (unsigned)std::max(1, 10 * n));
        return v;
    }
    // Makes `edits` single-line changes at random places: half deletes, half inserts of new lines.
    inline std::vector<int> mutateIds(std::vector<int> v, int edits, std::mt19937 &rng)
    {
        int fresh = 0;
        for (int x : v)
            fresh = std::max(fresh, x + 1);
        for (int i = 0; i < edits; i++)
        {
            if (i % 2 == 0 && !v.empty())
                v.erase(v.begin() + rng() % v.size());
            else
                v.insert(v.begin() + rng() % (v.size() + 1), fresh++);
        }
        return v;
    }

} // namespace diff
