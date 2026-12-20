# Diff++

Compares two text files and finds the fewest line insertions and deletions that turn the old one into the new one, like `git diff`. Written in C++17 with a raylib interface.

- **Diff view:** the two files side by side, with changed parts highlighted and `.patch` export. Click the New side to edit it: the diff updates as you type, and nothing is written until you press Save.
- **Edit graph:** an animation of Myers' algorithm searching for the shortest edit script (files up to 1,000 lines).
- **LCS table:** the dynamic programming table filling in step by step, then the path back through it (files up to 1,000 lines).
- **Benchmark:** times Myers, patience and LCS on generated files, with a chart, a table and CSV export.

## Build

You need MinGW-w64 g++, CMake and Ninja, plus raylib built with the same compiler. CMake looks for raylib in `C:/raylib/raylib` (it needs `src/raylib.h` and `src/libraylib.a`). If yours is elsewhere, add `-DRAYLIB_DIR=...` to the first command.

```powershell
cmake -S src -B build -G Ninja
cmake --build build
```

If `build` was made with another generator, delete it first.

## Run

```powershell
.\build\diffpp.exe test\sample_old.cpp test\sample_new.cpp
.\build\mydiff.exe test\sample_old.cpp test\sample_new.cpp --unified out.diff
.\build\tests.exe
.\build\tests.exe bench
```

`mydiff` also takes `--dp` (use the LCS baseline), `--patience` (use patience diff) and `--quiet` (print only the summary). Press `H` in the app for its shortcuts.

## How it works

| Part | Data structure or algorithm |
|---|---|
| Comparing lines quickly | Hash table that gives each distinct line an integer ID |
| Finding the shortest script | Myers O(ND), with the furthest point per diagonal kept in a vector |
| Recovering the edits | Backtracking through the saved rounds, reversed with a stack |
| Very different files (over 4,000 edits) | Linear-space Myers, which searches from both ends |
| Second diff algorithm, fast on reordered files | Patience diff: hash table, longest increasing subsequence with binary search |
| Finding moved blocks | Hash table from each deleted line to its positions, then extending matches |
| Marking changed words | Myers on the words of a line |
| Find in both files | Knuth-Morris-Pratt |
| Checking the result | LCS dynamic programming, O(NM), on small inputs |

`tests` checks that Myers and the LCS baseline agree on 5,000 random pairs, that every script turns A into B, that undo and redo restore the text, and that exported patches reproduce the new file byte for byte.
