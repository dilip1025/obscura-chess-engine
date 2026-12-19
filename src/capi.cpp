#include <cstring>
#include <string>

#include "../include/obscura.h"
#include "board.hpp"
#include "eval.hpp"
#include "search.hpp"

using namespace obscura;

namespace {

bool load(Board& board, const char* fen, int variant) {
  if (!fen) return false;
  board.variant = (variant >= 0 && variant <= 2) ? Variant(variant) : STANDARD;
  return board.set_fen(fen);
}

int copy_out(const std::string& s, char* buf, int buflen) {
  if (!buf || buflen <= int(s.size())) return -2;
  std::memcpy(buf, s.c_str(), s.size() + 1);
  return 0;
}

}  // namespace

extern "C" {

const char* obscura_version(void) { return "1.0.0"; }

int obscura_perft(const char* fen, int variant, int depth, unsigned long long* nodes) {
  Board board;
  if (!load(board, fen, variant)) return -1;
  if (nodes) *nodes = board.perft(depth);
  return 0;
}

int obscura_legal_moves(const char* fen, int variant, char* buf, int buflen) {
  Board board;
  if (!load(board, fen, variant)) return -1;
  MoveList list;
  if (!board.variant_lost()) board.legal_moves(list);
  std::string out;
  for (int i = 0; i < list.size; ++i) {
    if (i) out += ' ';
    out += Board::move_to_uci(list.moves[i]);
  }
  return copy_out(out, buf, buflen);
}

int obscura_evaluate(const char* fen, int variant, int* score) {
  Board board;
  if (!load(board, fen, variant)) return -1;
  if (score) *score = evaluate(board);
  return 0;
}

int obscura_best_move(const char* fen, int variant, int depth, int movetime_ms, char* buf, int buflen,
                      int* score) {
  Board board;
  if (!load(board, fen, variant)) return -1;
  if (board.variant_lost()) return -3;
  Searcher searcher(16);
  SearchLimits limits;
  limits.depth = depth > 0 ? depth : 64;
  limits.movetime_ms = movetime_ms > 0 ? movetime_ms : 0;
  if (depth <= 0 && movetime_ms <= 0) limits.depth = 6;
  const SearchResult r = searcher.search(board, limits);
  if (r.best == NO_MOVE) return -3;
  if (score) *score = r.score;
  return copy_out(Board::move_to_uci(r.best), buf, buflen);
}

}  // extern "C"
