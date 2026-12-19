#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

#include "board.hpp"

namespace obscura {

struct SearchLimits {
  int depth = 64;
  int64_t movetime_ms = 0;
  int64_t wtime = -1, btime = -1, winc = 0, binc = 0;
  int movestogo = 0;
  bool infinite = false;
  uint64_t max_nodes = 0;
};

struct SearchInfo {
  int depth = 0;
  int score = 0;
  uint64_t nodes = 0;
  int64_t time_ms = 0;
  std::vector<Move> pv;
};

struct SearchResult {
  Move best = NO_MOVE;
  int score = 0;
  int depth = 0;
  uint64_t nodes = 0;
};

class Searcher {
 public:
  explicit Searcher(size_t tt_mb = 16);

  void resize_tt(size_t mb);
  void clear();

  // Iterative-deepening alpha-beta search. `on_info` is called after each completed depth.
  SearchResult search(Board& board, const SearchLimits& limits,
                      const std::function<void(const SearchInfo&)>& on_info = {});

  std::atomic<bool> stop{false};

 private:
  enum Bound : uint8_t { BOUND_NONE = 0, BOUND_EXACT, BOUND_LOWER, BOUND_UPPER };
  struct TTEntry {
    uint64_t key = 0;
    Move move = NO_MOVE;
    int16_t score = 0;
    int8_t depth = -1;
    uint8_t bound = BOUND_NONE;
  };

  int negamax(Board& b, int depth, int alpha, int beta, int ply, bool allow_null);
  int quiesce(Board& b, int alpha, int beta, int ply);
  void order(Board& b, MoveList& list, int* scores, Move tt_move, int ply) const;
  void check_limits();
  std::vector<Move> extract_pv(Board& b, int max_len);
  TTEntry* probe(uint64_t key);
  void store(uint64_t key, Move move, int score, int depth, Bound bound, int ply);

  std::vector<TTEntry> tt_;
  size_t tt_mask_ = 0;
  Move killers_[128][2] = {};
  int history_[16][128] = {};
  uint64_t nodes_ = 0;
  uint64_t max_nodes_ = 0;
  int64_t hard_limit_ms_ = 0;
  std::chrono::steady_clock::time_point start_;
  Move root_best_ = NO_MOVE;
};

}  // namespace obscura
