// editor.hpp - the text-editing logic behind the New pane: caret, selection, undo/redo.
// No GUI code here; gui.cpp feeds it keys and draws the result, tests.cpp exercises it.
#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>
#include "diff.hpp"

namespace diff {

static const int TAB_COLS = 4;                       // a tab is shown as this many columns

// Screen columns: tabs take TAB_COLS, control characters none, a UTF-8 character one.
inline int charCols(unsigned char c) {
    if (c == '\t') return TAB_COLS;
    return c < 32 || (c & 0xC0) == 0x80 ? 0 : 1;
}
inline int colOfByte(const std::string& s, int byte) {
    int c = 0;
    for (int i = 0; i < byte && i < (int)s.size(); i++) c += charCols((unsigned char)s[i]);
    return c;
}
inline int nextChar(const std::string& s, int i) {
    if (i < (int)s.size()) i++;
    while (i < (int)s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
    return i;
}
inline int prevChar(const std::string& s, int i) {
    if (i > 0) i--;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
    return i;
}
inline int byteOfCol(const std::string& s, float col) {   // nearest character boundary
    int i = 0;
    float c = 0;
    while (i < (int)s.size()) {
        const float w = (float)charCols((unsigned char)s[i]);
        if (col < c + w / 2) break;
        c += w;
        i = nextChar(s, i);
    }
    return i;
}

struct Pos { int line = 0, col = 0; };               // col is a byte offset
inline bool operator==(Pos a, Pos b) { return a.line == b.line && a.col == b.col; }
inline bool operator!=(Pos a, Pos b) { return !(a == b); }
inline bool operator<(Pos a, Pos b) { return a.line != b.line ? a.line < b.line : a.col < b.col; }

// "removed" lines starting at line "first" were replaced by "added" new ones
struct LineChange { int first, removed, added; };

class Editor {
public:
    Pos caret, anchor;                               // the selection lies between them
    std::vector<LineChange> changes;                 // not yet seen by the diff; the GUI empties it

    void bind(TextFile* file) {
        f = file;
        caret = anchor = Pos{};
        changes.clear(); hist.clear();
        at = saved = 0; want = -1;
        size_t cr = 0;
        for (char c : f->cr) cr += c != 0;
        defCR = cr * 2 > f->cr.size();               // new lines follow the file's own style
        tabs = false;
        for (auto& l : f->lines) if (!l.empty() && l[0] == '\t') { tabs = true; break; }
    }
    bool dirty() const { return at != saved; }
    void markSaved() { saved = at; }
    bool hasSelection() const { return caret != anchor; }
    Pos selFrom() const { return std::min(caret, anchor); }
    Pos selTo() const { return std::max(caret, anchor); }
    const std::string& line(int i) const {
        static const std::string none;
        return i >= 0 && i < (int)f->lines.size() ? f->lines[i] : none;
    }
    std::string selected() const { return text(selFrom(), selTo()); }

    // ---- editing ----
    void insert(const std::string& raw, bool typing = false) {
        std::string t;                               // clipboard text: "\r\n" and "\r" become "\n"
        for (size_t i = 0; i < raw.size(); i++) {
            if (raw[i] == '\r') { t += '\n'; if (i + 1 < raw.size() && raw[i + 1] == '\n') i++; }
            else if (raw[i] != '\0') t += raw[i];
        }
        if (t.empty() && !hasSelection()) return;
        edit(selFrom(), selTo(), t, typing && !hasSelection());
    }
    void newline() {                                 // keeps the indentation
        const Pos p = selFrom();
        const std::string& l = line(p.line);
        size_t k = 0;
        while (k < (size_t)p.col && k < l.size() && (l[k] == ' ' || l[k] == '\t')) k++;
        insert("\n" + l.substr(0, k));
    }
    void tab() { insert(tabs ? std::string("\t") : std::string(TAB_COLS - colOfByte(line(selFrom().line), selFrom().col) % TAB_COLS, ' ')); }
    void backspace(bool word) {
        if (!hasSelection()) anchor = word ? wordLeft(caret) : left(caret);
        if (hasSelection()) edit(selFrom(), selTo(), "", false);
    }
    void del(bool word) {
        if (!hasSelection()) anchor = word ? wordRight(caret) : right(caret);
        if (hasSelection()) edit(selFrom(), selTo(), "", false);
    }
    bool undo() {
        if (at == 0) return false;
        const Step& s = hist[--at];
        replace(s.from, endOf(s.from, s.added), s.removed, &s.removedCR, s.emptyBefore);
        caret = s.caret; anchor = s.anchor; want = -1;
        return true;
    }
    bool redo() {
        if (at == (int)hist.size()) return false;
        const Step& s = hist[at++];
        caret = anchor = replace(s.from, endOf(s.from, s.removed), s.added, nullptr, s.emptyAfter);
        want = -1;
        return true;
    }

    // ---- caret movement (extend = keep the anchor, i.e. Shift is held) ----
    void moveTo(Pos p, bool extend) { caret = clampPos(p); if (!extend) anchor = caret; want = -1; }
    void moveLeft(bool word, bool extend) {
        if (hasSelection() && !extend) { moveTo(selFrom(), false); return; }
        moveTo(word ? wordLeft(caret) : left(caret), extend);
    }
    void moveRight(bool word, bool extend) {
        if (hasSelection() && !extend) { moveTo(selTo(), false); return; }
        moveTo(word ? wordRight(caret) : right(caret), extend);
    }
    void moveLines(int n, bool extend) {             // remembers the column across short lines
        const int w = want >= 0 ? want : colOfByte(line(caret.line), caret.col);
        const int l = std::clamp(caret.line + n, 0, lastLine());
        moveTo(Pos{l, byteOfCol(line(l), (float)w)}, extend);
        want = w;
    }
    void home(bool extend) {                         // first the indentation, then column 0
        const std::string& l = line(caret.line);
        int k = 0;
        while (k < (int)l.size() && (l[k] == ' ' || l[k] == '\t')) k++;
        moveTo(Pos{caret.line, caret.col == k ? 0 : k}, extend);
    }
    void end(bool extend) { moveTo(Pos{caret.line, (int)line(caret.line).size()}, extend); }
    void top(bool extend) { moveTo(Pos{0, 0}, extend); }
    void bottom(bool extend) { moveTo(Pos{lastLine(), (int)line(lastLine()).size()}, extend); }
    void selectAll() { anchor = Pos{0, 0}; bottom(true); }
    void selectWord(Pos p) {
        p = clampPos(p);
        const std::string& l = line(p.line);
        int a = p.col, b = p.col;
        while (a > 0 && isWord(l[a - 1])) a--;
        while (b < (int)l.size() && isWord(l[b])) b++;
        if (a == b) b = nextChar(l, b);
        anchor = Pos{p.line, a}; caret = Pos{p.line, b}; want = -1;
    }

private:
    struct Step {
        Pos from, caret, anchor;
        std::string removed, added;
        std::vector<char> removedCR;                 // line endings of the removed line breaks
        bool emptyBefore, emptyAfter;                // the file had no lines at all
    };
    TextFile* f = nullptr;
    std::vector<Step> hist;                          // hist[0..at) is applied
    int at = 0, saved = 0, want = -1;
    bool defCR = false, tabs = false;

    static bool isWord(char c) { return std::isalnum((unsigned char)c) || c == '_' || ((unsigned char)c & 0x80); }
    int lastLine() const { return std::max(0, (int)f->lines.size() - 1); }
    Pos clampPos(Pos p) const {
        p.line = std::clamp(p.line, 0, lastLine());
        p.col = std::clamp(p.col, 0, (int)line(p.line).size());
        return p;
    }
    Pos left(Pos p) const {
        if (p.col > 0) return Pos{p.line, prevChar(line(p.line), p.col)};
        return p.line > 0 ? Pos{p.line - 1, (int)line(p.line - 1).size()} : p;
    }
    Pos right(Pos p) const {
        if (p.col < (int)line(p.line).size()) return Pos{p.line, nextChar(line(p.line), p.col)};
        return p.line < lastLine() ? Pos{p.line + 1, 0} : p;
    }
    Pos wordLeft(Pos p) const {
        if (p.col == 0) return left(p);
        const std::string& l = line(p.line);
        while (p.col > 0 && !isWord(l[p.col - 1])) p.col--;
        while (p.col > 0 && isWord(l[p.col - 1])) p.col--;
        return p;
    }
    Pos wordRight(Pos p) const {
        const std::string& l = line(p.line);
        const int n = (int)l.size();
        if (p.col >= n) return right(p);
        while (p.col < n && isWord(l[p.col])) p.col++;
        while (p.col < n && !isWord(l[p.col])) p.col++;
        return p;
    }
    std::string text(Pos a, Pos b) const {
        if (a.line == b.line) return line(a.line).substr(a.col, b.col - a.col);
        std::string t = line(a.line).substr(a.col);
        for (int i = a.line + 1; i < b.line; i++) t += "\n" + line(i);
        return t + "\n" + line(b.line).substr(0, b.col);
    }
    static Pos endOf(Pos a, const std::string& t) {
        for (char c : t) { if (c == '\n') { a.line++; a.col = 0; } else a.col++; }
        return a;
    }

    void edit(Pos a, Pos b, const std::string& t, bool typing) {
        Step s{a, caret, anchor, text(a, b), t, {}, f->lines.empty(), false};
        for (int i = a.line; i < b.line; i++) s.removedCR.push_back(f->cr[i]);
        const bool unsavedPoint = saved > at;        // the saved state is about to leave the history
        hist.resize(at);
        if (unsavedPoint) saved = -1;
        caret = anchor = replace(a, b, t, nullptr, !s.removed.empty());
        want = -1;
        s.emptyAfter = f->lines.empty();
        // typed characters join the previous step, so that one undo removes a word
        if (typing && at > 0 && at != saved && t != " " && t != "\n") {
            Step& p = hist[at - 1];
            if (p.removed.empty() && !p.added.empty() && p.added.back() != '\n' && joinable && endOf(p.from, p.added) == a) {
                p.added += t;
                p.emptyAfter = s.emptyAfter;
                return;
            }
        }
        joinable = typing;
        hist.push_back(std::move(s));
        at++;
    }
    bool joinable = false;

    // Replaces [a, b) by t and returns the position after it. crs gives the endings of the line
    // breaks in t. A file reduced to one empty line becomes a file without lines if mayEmpty.
    Pos replace(Pos a, Pos b, const std::string& t, const std::vector<char>* crs, bool mayEmpty) {
        auto &L = f->lines;
        auto &C = f->cr;
        const bool wasEmpty = L.empty();
        if (wasEmpty) { L.push_back(""); C.push_back(defCR); a = b = Pos{}; }
        const std::string tail = L[b.line].substr(b.col);
        const char tailCR = C[b.line];
        std::vector<std::string> nl(1, L[a.line].substr(0, a.col));
        for (char c : t) { if (c == '\n') nl.emplace_back(); else nl.back() += c; }
        const int added = (int)nl.size(), removed = b.line - a.line + 1;
        const Pos e{a.line + added - 1, (int)nl.back().size()};
        nl.back() += tail;
        std::vector<char> nc(added, defCR);
        if (crs) for (int i = 0; i + 1 < added && i < (int)crs->size(); i++) nc[i] = (*crs)[i];
        nc.back() = tailCR;
        const int same = std::min(added, removed);   // reuse slots, then grow or shrink once
        for (int i = 0; i < same; i++) { L[a.line + i] = std::move(nl[i]); C[a.line + i] = nc[i]; }
        if (added > removed) {
            L.insert(L.begin() + a.line + same, std::make_move_iterator(nl.begin() + same), std::make_move_iterator(nl.end()));
            C.insert(C.begin() + a.line + same, nc.begin() + same, nc.end());
        } else if (removed > added) {
            L.erase(L.begin() + a.line + same, L.begin() + a.line + removed);
            C.erase(C.begin() + a.line + same, C.begin() + a.line + removed);
        }
        LineChange ch{a.line, wasEmpty ? 0 : removed, added};
        Pos out = e;
        if (mayEmpty && L.size() == 1 && L[0].empty()) { L.clear(); C.clear(); ch.added = 0; out = Pos{}; }
        changes.push_back(ch);
        return out;
    }
};

// Updates a script after lines of B changed, without searching again. The result is a correct
// script but maybe not the shortest; the GUI uses it until the real diff has been recomputed.
inline std::vector<Edit> patchScript(const std::vector<Edit>& s, LineChange c) {
    std::vector<Edit> out;
    out.reserve(s.size() + c.added + c.removed);
    const int end = c.first + c.removed;
    bool done = false;
    auto emit = [&] {
        for (int i = 0; i < c.added && !done; i++) out.push_back({Op::Insert, -1, c.first + i});
        done = true;
    };
    for (Edit e : s) {
        if (e.b >= end) { emit(); e.b += c.added - c.removed; out.push_back(e); }
        else if (e.b >= c.first) { if (e.op == Op::Keep) out.push_back({Op::Delete, e.a, -1}); }
        else out.push_back(e);
    }
    emit();
    return out;
}

} // namespace diff
