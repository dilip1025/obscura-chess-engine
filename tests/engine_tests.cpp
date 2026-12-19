// Correctness tests: perft node counts on the standard test suite, FEN round
// trips, hash consistency, tactical search checks, and variant rules.
#include <cstdlib>
#include <iostream>
#include <string>

#include "../src/board.hpp"
#include "../src/search.hpp"

using namespace obscura;

static int failures = 0;

#define CHECK(cond, msg)                                     \
  do {                                                       \
    if (!(cond)) {                                           \
      std::cerr << "FAIL: " << msg << std::endl;             \
      ++failures;                                            \
    } else {                                                 \
      std::cout << "ok   " << msg << std::endl;              \
    }                                                        \
  } while (0)

struct PerftCase {
  const char* name;
  const char* fen;
  int depth;
  uint64_t nodes;
};

static const PerftCase kPerft[] = {
    {"startpos", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609ULL},
    {"kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603ULL},
    {"position 3", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624ULL},
    {"position 4", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333ULL},
    {"position 5", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487ULL},
    {"position 6", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594ULL},
};

static std::string best_move(const char* fen, Variant v, int depth, int* score = nullptr) {
  Board b;
  b.variant = v;
  b.set_fen(fen);
  Searcher s(8);
  SearchLimits limits;
  limits.depth = depth;
  SearchResult r = s.search(b, limits);
  if (score) *score = r.score;
  return Board::move_to_uci(r.best);
}

int main() {
  for (const auto& c : kPerft) {
    Board b;
    b.set_fen(c.fen);
    const uint64_t n = b.perft(c.depth);
    CHECK(n == c.nodes, std::string("perft ") + c.name + " depth " + std::to_string(c.depth) + " = " +
                            std::to_string(n) + " (expected " + std::to_string(c.nodes) + ")");
  }

  {
    Board b;
    b.set_fen(kPerft[1].fen);
    CHECK(b.fen() == kPerft[1].fen, "FEN round trip");
    const uint64_t before = b.hash;
    MoveList list;
    b.legal_moves(list);
    bool consistent = true;
    for (int i = 0; i < list.size; ++i) {
      b.make(list.moves[i]);
      consistent &= b.hash == b.compute_hash();
      b.unmake();
    }
    CHECK(consistent && b.hash == before, "incremental Zobrist hash matches full recompute");
  }

  {
    int score = 0;
    const std::string m = best_move("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1", STANDARD, 4, &score);
    CHECK(m == "a1a8" && score > MATE_BOUND, "finds back-rank mate in one (" + m + ")");
  }
  {
    const std::string m = best_move("4k3/8/8/3q4/8/8/3R4/3K4 w - - 0 1", STANDARD, 4);
    CHECK(m == "d2d5", "wins the hanging queen (" + m + ")");
  }
  {
    int score = 0;
    const std::string m = best_move("7k/8/8/8/8/4K3/8/8 w - - 0 1", KING_OF_THE_HILL, 3, &score);
    const bool centre = m == "e3d4" || m == "e3e4";
    CHECK(centre && score > MATE_BOUND, "king of the hill: walks to the centre (" + m + ")");
  }
  {
    int score = 0;
    const std::string m =
        best_move("rnbqkbnr/ppp2ppp/8/3pp3/4P3/5Q2/PPPP1PPP/RNB1KBNR w KQkq - 0 3 2+0", THREE_CHECK, 3, &score);
    CHECK(score > MATE_BOUND, "three-check: delivers the third check (" + m + ")");
  }
  {
    Board b;
    b.variant = KING_OF_THE_HILL;
    b.set_fen("7k/8/8/8/4K3/8/8/8 b - - 0 1");
    CHECK(b.variant_lost(), "king of the hill: king on e4 ends the game");
  }

  std::cout << (failures ? "\nSOME TESTS FAILED\n" : "\nALL TESTS PASSED\n");
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
