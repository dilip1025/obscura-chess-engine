# Obscura Chess Engine

A UCI chess engine written from scratch in C++17. It plays standard chess and two variants (**King of the Hill** and **Three-check**), and it ships a C ABI with Python bindings so you can script it from CPython.

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus) ![CMake](https://img.shields.io/badge/build-CMake-064F8C?logo=cmake) ![Python](https://img.shields.io/badge/bindings-Python-3776AB?logo=python) ![License: MIT](https://img.shields.io/badge/license-MIT-green)

## Features

**Board and move generation**
- 0x88 board representation with incremental make/unmake
- Full legal move generation: castling, en passant, under-promotion
- Incremental Zobrist hashing (verified against a full recompute in the tests)
- Verified with **perft** on the six standard test positions (see [Correctness](#correctness))

**Search**
- Iterative deepening negamax with **alpha-beta pruning**
- **Transposition table** with depth-preferred replacement and mate-score adjustment
- Principal variation search, late-move reductions, null-move pruning
- Quiescence search over captures (stand-pat cut-offs)
- Move ordering: TT move → MVV-LVA captures → promotions → killer moves → history heuristic
- Check extension, mate-distance pruning, repetition and 50-move draw detection
- Time management for `wtime/btime/winc/binc`, `movetime`, `depth`, `nodes` and `infinite`

**Evaluation**
- Tapered (middlegame ↔ endgame) material plus piece-square tables
- PSTs are *generated* from geometric rules (centralisation, pawn advancement, king shelter) instead of hard-coded arrays
- Bishop-pair bonus

**Variants** (`setoption name UCI_Variant value ...`)
| Variant | Rule | Engine support |
|---|---|---|
| `chess` | Standard | default |
| `kingofthehill` | A king reaching d4/e4/d5/e5 wins | terminal detection plus a king-centralisation eval term |
| `3check` | Delivering a third check wins | check counters hashed into Zobrist key, check-count eval term |

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

This builds three targets: `obscura` (UCI engine), `libobscura_c` (shared library with the C ABI), and `engine_tests`.

## Usage

### As a UCI engine
Add `build/obscura` to any UCI GUI (Cute Chess, Arena, BanksiaGUI) or talk to it directly:

```text
$ ./build/obscura
uci
id name Obscura 1.0
...
uciok
setoption name UCI_Variant value 3check
position startpos moves e2e4 e7e5
go depth 7
info depth 1 score cp 30 nodes 36 nps 36000 time 0 pv d2d4
...
info depth 7 score cp 25 nodes 208634 nps 1931796 time 108 pv f1c4 d8f6 g1f3 b8c6 e1g1 c6d4 f3d4
bestmove f1c4
```

Extra debugging commands: `d` (print board + FEN), `perft <depth>` (divide), `eval`, `bench [depth]`.

### From Python (CPython via ctypes)

```python
import sys; sys.path.insert(0, "python")
from obscura import Engine, Variant

eng = Engine()
eng.perft(Engine.START_FEN, 4)                    # 197281
eng.legal_moves(Engine.START_FEN)[:5]             # ['a2a3', 'a2a4', ...]
eng.best_move("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1", depth=4)  # ('a1a8', 29999)
eng.best_move("7k/8/8/8/8/4K3/8/8 w - - 0 1", depth=3, variant=Variant.KING_OF_THE_HILL)
```

## Correctness

`engine_tests` checks the node counts below, plus FEN round-tripping, hash consistency, tactical puzzles and the variant rules.

| Position | Depth | Nodes |
|---|---|---|
| Start position | 5 | 4,865,609 |
| Kiwipete | 4 | 4,085,603 |
| Position 3 | 5 | 674,624 |
| Position 4 | 4 | 422,333 |
| Position 5 | 4 | 2,103,487 |
| Position 6 | 4 | 3,894,594 |

## Architecture

```
src/
  types.hpp     pieces, squares, 32-bit packed moves
  board.*       0x88 board, FEN, move generation, make/unmake, Zobrist, perft
  eval.*        tapered evaluation + generated piece-square tables + variant terms
  search.*      iterative deepening, alpha-beta/PVS, TT, quiescence, ordering
  uci.cpp       UCI protocol loop (search runs on a worker thread)
  capi.cpp      extern "C" API (include/obscura.h)
python/obscura  ctypes bindings + pytest suite
tests/          perft + search + variant tests
```

## Roadmap
- Bitboard move generation with magic bitboards
- Texel-tuned evaluation weights
- Chess960 support
- Multi-threaded Lazy SMP search

## License
MIT
