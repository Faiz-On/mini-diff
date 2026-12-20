# Test file pairs

Open a pair with `diffpp.exe OLD NEW` (or `mydiff.exe OLD NEW`). Each pair shows one feature.

| Pair | What it shows | What to look for |
|---|---|---|
| `a.txt` / `b.txt` | Smallest possible example | Good for stepping through the edit graph and LCS table |
| `sample_old.cpp` / `sample_new.cpp` | Ordinary code edit | Changed words highlighted inside lines |
| `patience_old.c` / `patience_new.c` | Myers and patience disagree | Myers gives 14 edits but matches the wrong `{`, `}` and function bodies, so the diff is hard to read. Press A for patience: 16 edits, but it shows `square()` moved below `fourth()` cleanly, and the move is detected. The info panel says "2 edits longer". |
| `moved_old.py` / `moved_new.py` | Moved block detection | `load_marks()` moved from the top to the bottom: 7 lines shown as one move, not 8 deletes and 8 inserts |
| `words_old.txt` / `words_new.txt` | Word-level highlights | Single words changed (`table` to `map`, `500` to `5,000`, `B` to `A`). Line 8 is rewritten, so the whole line is marked instead |
| `whitespace_old.js` / `whitespace_new.js` | Ignore whitespace (W) | 14 edits normally (re-indented, tabs, trailing spaces). With W on, only the real change remains: the discount `10` to `15` |
| `lineendings_lf.txt` / `lineendings_crlf.txt` | Line endings | Same text, but LF vs CRLF with no final newline. The app says "the text is the same, but the line endings differ", and the exported patch still turns one file into the other byte for byte |
| `unicode_old.txt` / `unicode_new_日本語.txt` | UTF-8 text and file names | Urdu, Japanese, Russian, emoji and math symbols, and a Japanese file name. Note: Japanese has no spaces, so its changed line is marked as a whole |
| `large_old.txt` / `large_new.txt` | Big, very different files | 6,000 lines, 5,425 edits. Over 1,000 lines, so the edit graph and LCS table are off; over 4,000 edits, so Myers switches to its linear-space version. Patience is about 80x faster here. `mydiff --dp` refuses: the table would need 36 million cells |
