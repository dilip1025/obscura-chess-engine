#include "search.hpp"

#include <algorithm>
#include <cstring>

#include "eval.hpp"

namespace obscura {

namespace {
constexpr int MAX_PLY = 120;

int64_t elapsed_ms(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
}
}  // namespace

Searcher::Searcher(size_t tt_mb) { resize_tt(tt_mb); }

void Searcher::resize_tt(size_t mb) {
  size_t entries = std::max<size_t>(1, mb) * 1024 * 1024 / sizeof(TTEntry);
  size_t pow2 = 1;
  while (pow2 * 2 <= entries) pow2 *= 2;
  tt_.assign(pow2, TTEntry{});
  tt_mask_ = pow2 - 1;
}

void Searcher::clear() {
  std::fill(tt_.begin(), tt_.end(), TTEntry{});
  std::memset(killers_, 0, sizeof(killers_));
  std::memset(history_, 0, sizeof(history_));
}

Searcher::TTEntry* Searcher::probe(uint64_t key) {
  TTEntry* e = &tt_[key & tt_mask_];
  return e->key == key ? e : nullptr;
}

void Searcher::store(uint64_t key, Move move, int score, int depth, Bound bound, int ply) {
  TTEntry& e = tt_[key & tt_mask_];
  if (e.key == key && e.depth > depth && bound != BOUND_EXACT) return;  // keep deeper info
  // Mate scores are stored relative to this node, not the root.
  if (score > MATE_BOUND) score += ply;
  else if (score < -MATE_BOUND) score -= ply;
  if (move != NO_MOVE || e.key != key) e.move = move;
  e.key = key;
  e.score = int16_t(score);
  e.depth = int8_t(depth);
  e.bound = bound;
}

void Searcher::check_limits() {
  if (max_nodes_ && nodes_ >= max_nodes_) stop = true;
  if (hard_limit_ms_ && elapsed_ms(start_) >= hard_limit_ms_) stop = true;
}

void Searcher::order(Board& b, MoveList& list, int* scores, Move tt_move, int ply) const {
  for (int i = 0; i < list.size; ++i) {
    const Move m = list.moves[i];
    int s = 0;
    if (m == tt_move) {
      s = 1'000'000;
    } else if (move_flags(m) & F_CAPTURE) {
      const int victim = (move_flags(m) & F_EP) ? PAWN : type_of(b.squares[move_to(m)]);
      const int attacker = type_of(b.squares[move_from(m)]);
      s = 100'000 + 10 * piece_value(victim) - piece_value(attacker);
    } else if (move_promo(m)) {
      s = 95'000 + move_promo(m);
    } else if (ply < 128 && m == killers_[ply][0]) {
      s = 90'000;
    } else if (ply < 128 && m == killers_[ply][1]) {
      s = 80'000;
    } else {
      s = history_[b.squares[move_from(m)]][move_to(m)];
    }
    scores[i] = s;
  }
}

static Move pick_next(MoveList& list, int* scores, int start) {
  int best = start;
  for (int i = start + 1; i < list.size; ++i)
    if (scores[i] > scores[best]) best = i;
  std::swap(list.moves[start], list.moves[best]);
  std::swap(scores[start], scores[best]);
  return list.moves[start];
}

int Searcher::quiesce(Board& b, int alpha, int beta, int ply) {
  ++nodes_;
  if ((nodes_ & 2047) == 0) check_limits();
  if (stop) return 0;
  if (b.variant_lost()) return -MATE + ply;

  const int stand_pat = evaluate(b);
  if (ply >= MAX_PLY) return stand_pat;
  if (stand_pat >= beta) return stand_pat;
  if (stand_pat > alpha) alpha = stand_pat;

  MoveList list;
  b.generate(list, true);
  int scores[256];
  order(b, list, scores, NO_MOVE, ply);
  int best = stand_pat;
  for (int i = 0; i < list.size; ++i) {
    const Move m = pick_next(list, scores, i);
    if (!b.make(m)) continue;
    const int score = -quiesce(b, -beta, -alpha, ply + 1);
    b.unmake();
    if (stop) return 0;
    if (score > best) {
      best = score;
      if (score > alpha) {
        alpha = score;
        if (alpha >= beta) break;
      }
    }
  }
  return best;
}

int Searcher::negamax(Board& b, int depth, int alpha, int beta, int ply, bool allow_null) {
  if (ply > 0) {
    if (b.variant_lost()) return -MATE + ply;
    if (b.halfmove >= 100 || b.is_repetition()) return 0;
    // Mate-distance pruning.
    alpha = std::max(alpha, -MATE + ply);
    beta = std::min(beta, MATE - ply - 1);
    if (alpha >= beta) return alpha;
  }
  if ((nodes_ & 2047) == 0) check_limits();
  if (stop) return 0;
  if (ply >= MAX_PLY) return evaluate(b);

  const bool in_check = b.in_check(b.side);
  if (in_check) ++depth;  // check extension
  if (depth <= 0) return quiesce(b, alpha, beta, ply);
  ++nodes_;

  const bool pv_node = beta - alpha > 1;
  Move tt_move = NO_MOVE;
  if (TTEntry* e = probe(b.hash)) {
    tt_move = e->move;
    if (ply > 0 && !pv_node && e->depth >= depth) {
      int s = e->score;
      if (s > MATE_BOUND) s -= ply;
      else if (s < -MATE_BOUND) s += ply;
      if (e->bound == BOUND_EXACT) return s;
      if (e->bound == BOUND_LOWER && s >= beta) return s;
      if (e->bound == BOUND_UPPER && s <= alpha) return s;
    }
  }

  // Null-move pruning (disabled in variants where tempo is everything).
  if (allow_null && !pv_node && !in_check && depth >= 3 && ply > 0 && b.variant == STANDARD &&
      b.has_non_pawn_material(b.side) && evaluate(b) >= beta) {
    b.make_null();
    const int score = -negamax(b, depth - 3, -beta, -beta + 1, ply + 1, false);
    b.unmake_null();
    if (stop) return 0;
    if (score >= beta && score < MATE_BOUND) return score;
  }

  MoveList list;
  b.generate(list);
  int scores[256];
  order(b, list, scores, tt_move, ply);

  const int orig_alpha = alpha;
  int best = -INF, legal = 0;
  Move best_move = NO_MOVE;
  for (int i = 0; i < list.size; ++i) {
    const Move m = pick_next(list, scores, i);
    const int moving_piece = b.squares[move_from(m)];
    if (!b.make(m)) continue;
    ++legal;

    int score;
    if (legal == 1) {
      score = -negamax(b, depth - 1, -beta, -alpha, ply + 1, true);
    } else {
      // Principal variation search with a late-move reduction for quiet moves.
      const bool quiet = !(move_flags(m) & F_CAPTURE) && !move_promo(m);
      int reduction = (quiet && depth >= 3 && legal > 4 && !in_check && !b.in_check(b.side)) ? 1 : 0;
      score = -negamax(b, depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, true);
      if (score > alpha && reduction) score = -negamax(b, depth - 1, -alpha - 1, -alpha, ply + 1, true);
      if (score > alpha && score < beta) score = -negamax(b, depth - 1, -beta, -alpha, ply + 1, true);
    }
    b.unmake();
    if (stop) return 0;

    if (score > best) {
      best = score;
      best_move = m;
      if (ply == 0) root_best_ = m;
      if (score > alpha) {
        alpha = score;
        if (alpha >= beta) {
          if (!(move_flags(m) & F_CAPTURE) && ply < 128) {
            if (killers_[ply][0] != m) {
              killers_[ply][1] = killers_[ply][0];
              killers_[ply][0] = m;
            }
            int& h = history_[moving_piece][move_to(m)];
            h = std::min(h + depth * depth, 50'000);
          }
          break;
        }
      }
    }
  }

  if (!legal) return in_check ? -MATE + ply : 0;

  const Bound bound = best >= beta ? BOUND_LOWER : (best > orig_alpha ? BOUND_EXACT : BOUND_UPPER);
  store(b.hash, best_move, best, depth, bound, ply);
  return best;
}

std::vector<Move> Searcher::extract_pv(Board& b, int max_len) {
  std::vector<Move> pv;
  int made = 0;
  while (int(pv.size()) < max_len) {
    TTEntry* e = probe(b.hash);
    if (!e || e->move == NO_MOVE) break;
    MoveList legal;
    b.legal_moves(legal);
    bool found = false;
    for (int i = 0; i < legal.size; ++i) found |= legal.moves[i] == e->move;
    if (!found || !b.make(e->move)) break;
    pv.push_back(e->move);
    ++made;
    if (b.is_repetition() || b.variant_lost()) break;
  }
  while (made--) b.unmake();
  return pv;
}

SearchResult Searcher::search(Board& board, const SearchLimits& limits,
                              const std::function<void(const SearchInfo&)>& on_info) {
  start_ = std::chrono::steady_clock::now();
  nodes_ = 0;
  max_nodes_ = limits.max_nodes;
  stop = false;
  std::memset(killers_, 0, sizeof(killers_));
  for (auto& row : history_)
    for (int& h : row) h /= 8;

  int64_t soft_limit = 0;
  hard_limit_ms_ = 0;
  if (limits.movetime_ms > 0) {
    hard_limit_ms_ = limits.movetime_ms;
    soft_limit = limits.movetime_ms;
  } else if (!limits.infinite) {
    const int64_t time = board.side == WHITE ? limits.wtime : limits.btime;
    const int64_t inc = board.side == WHITE ? limits.winc : limits.binc;
    if (time >= 0) {
      const int moves_left = limits.movestogo > 0 ? limits.movestogo : 30;
      int64_t alloc = time / moves_left + inc * 3 / 4;
      alloc = std::max<int64_t>(10, std::min(alloc, time - 50));
      hard_limit_ms_ = alloc;
      soft_limit = alloc / 2;
    }
  }

  SearchResult result;
  MoveList root_moves;
  board.legal_moves(root_moves);
  if (root_moves.size == 0) return result;
  result.best = root_moves.moves[0];

  const int max_depth = std::clamp(limits.depth, 1, MAX_PLY - 10);
  for (int depth = 1; depth <= max_depth; ++depth) {
    root_best_ = NO_MOVE;
    const int score = negamax(board, depth, -INF, INF, 0, false);
    // An interrupted iteration is discarded; the previous depth's move stands.
    if (stop && depth > 1) break;
    if (root_best_ != NO_MOVE) result.best = root_best_;
    result.score = score;
    result.depth = depth;
    result.nodes = nodes_;

    if (on_info) {
      SearchInfo info;
      info.depth = depth;
      info.score = score;
      info.nodes = nodes_;
      info.time_ms = elapsed_ms(start_);
      info.pv = extract_pv(board, depth);
      if (info.pv.empty() || info.pv[0] != result.best) info.pv.insert(info.pv.begin(), result.best);
      on_info(info);
    }
    if (stop) break;
    if (std::abs(score) > MATE_BOUND && depth >= 2 && (MATE - std::abs(score)) < depth) break;
    if (soft_limit && elapsed_ms(start_) >= soft_limit) break;
  }
  result.nodes = nodes_;
  return result;
}

}  // namespace obscura
