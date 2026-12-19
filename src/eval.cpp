#include "eval.hpp"

#include <algorithm>
#include <cstdlib>

namespace obscura {

namespace {

constexpr int VALUE_MG[7] = {0, 100, 320, 330, 500, 950, 0};
constexpr int VALUE_EG[7] = {0, 120, 300, 320, 520, 940, 0};
constexpr int PHASE[7] = {0, 0, 1, 1, 2, 4, 0};
constexpr int MAX_PHASE = 24;

// Piece-square tables are generated from simple geometric rules instead of
// hand-typed arrays: centralisation for minor pieces, advancement for pawns,
// shelter for the king in the middlegame and activity in the endgame.
struct Tables {
  int mg[7][64];
  int eg[7][64];

  Tables() {
    for (int r = 0; r < 8; ++r) {
      for (int f = 0; f < 8; ++f) {
        const int i = r * 8 + f;
        const int dc = (std::abs(2 * f - 7) + std::abs(2 * r - 7)) / 2;  // 1 (centre) .. 7 (corner)
        const bool central_file = f == 3 || f == 4;

        mg[PAWN][i] = r * 5 + (central_file && r >= 2 && r <= 4 ? 12 : 0) - (central_file && r == 1 ? 8 : 0);
        eg[PAWN][i] = r * 12;
        mg[KNIGHT][i] = 28 - 7 * dc;
        eg[KNIGHT][i] = 20 - 5 * dc;
        mg[BISHOP][i] = 14 - 4 * dc;
        eg[BISHOP][i] = 10 - 3 * dc;
        mg[ROOK][i] = (r == 6 ? 20 : 0) + (central_file ? 6 : 0);
        eg[ROOK][i] = r == 6 ? 10 : 0;
        mg[QUEEN][i] = 4 - 2 * dc;
        eg[QUEEN][i] = 10 - 3 * dc;
        mg[KING][i] = r == 0 ? ((f <= 2 || f >= 6) ? 25 : 0) : -20 * r;
        eg[KING][i] = 24 - 8 * dc;
        mg[NO_TYPE][i] = eg[NO_TYPE][i] = 0;
      }
    }
  }
};

const Tables PST;

int centre_distance(int sq) {
  const int f = file_of(sq), r = rank_of(sq);
  const int df = f <= 3 ? 3 - f : f - 4;
  const int dr = r <= 3 ? 3 - r : r - 4;
  return std::max(df, dr);  // 0 on d4/e4/d5/e5, 3 on the rim
}

}  // namespace

int piece_value(int type) { return VALUE_MG[type]; }

int evaluate(const Board& b) {
  int mg[2] = {0, 0}, eg[2] = {0, 0}, bishops[2] = {0, 0};
  int phase = 0;

  for (int sq = 0; sq < 128; ++sq) {
    if (!on_board(sq)) {
      sq += 7;
      continue;
    }
    const int p = b.squares[sq];
    if (!p) continue;
    const int c = color_of(p), t = type_of(p);
    const int idx = c == WHITE ? to64(sq) : (7 - rank_of(sq)) * 8 + file_of(sq);
    mg[c] += VALUE_MG[t] + PST.mg[t][idx];
    eg[c] += VALUE_EG[t] + PST.eg[t][idx];
    phase += PHASE[t];
    if (t == BISHOP) ++bishops[c];
  }
  phase = std::min(phase, MAX_PHASE);

  for (int c = 0; c < 2; ++c) {
    if (bishops[c] >= 2) {
      mg[c] += 30;
      eg[c] += 40;
    }
  }

  int score = ((mg[WHITE] - mg[BLACK]) * phase + (eg[WHITE] - eg[BLACK]) * (MAX_PHASE - phase)) / MAX_PHASE;

  if (b.variant == KING_OF_THE_HILL) {
    for (int c = 0; c < 2; ++c) {
      const int d = 3 - centre_distance(b.king_sq[c]);
      const int bonus = d * d * 40;
      score += c == WHITE ? bonus : -bonus;
    }
  } else if (b.variant == THREE_CHECK) {
    for (int c = 0; c < 2; ++c) {
      const int bonus = b.checks[c] * b.checks[c] * 80;
      score += c == WHITE ? bonus : -bonus;
    }
  }

  return b.side == WHITE ? score : -score;
}

}  // namespace obscura
