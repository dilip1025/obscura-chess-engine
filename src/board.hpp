#pragma once
#include <string>
#include <vector>

#include "types.hpp"

namespace obscura {

struct Undo {
  Move move;
  int captured;
  int castling;
  int ep;
  int halfmove;
  uint64_t hash;
  int checks[2];
};

class Board {
 public:
  static const char* START_FEN;

  int squares[128];
  int side = WHITE;
  int castling = 0;  // bits: 1 = K, 2 = Q, 4 = k, 8 = q
  int ep = -1;       // en-passant target square, or -1
  int halfmove = 0;
  int fullmove = 1;
  int king_sq[2] = {4, 116};
  int checks[2] = {0, 0};  // checks delivered by each colour (three-check)
  Variant variant = STANDARD;
  uint64_t hash = 0;

  Board();

  bool set_fen(const std::string& fen);
  std::string fen() const;
  std::string pretty() const;

  bool attacked(int sq, int by) const;
  bool in_check(int color) const { return attacked(king_sq[color], color ^ 1); }

  // Pseudo-legal generation; make() rejects moves that leave the king in check.
  void generate(MoveList& list, bool captures_only = false) const;
  void legal_moves(MoveList& list);

  bool make(Move m);
  void unmake();
  void make_null();
  void unmake_null();

  // True when the side to move has already lost by a variant rule
  // (opponent king reached the centre, or opponent delivered three checks).
  bool variant_lost() const;
  bool is_repetition() const;
  bool has_non_pawn_material(int color) const;
  uint64_t compute_hash() const;

  static std::string move_to_uci(Move m);
  Move parse_uci(const std::string& text);
  uint64_t perft(int depth);

 private:
  std::vector<Undo> undo_stack_;
  std::vector<uint64_t> hash_history_;
  void put(int sq, int piece);
  void remove(int sq);
};

}  // namespace obscura
