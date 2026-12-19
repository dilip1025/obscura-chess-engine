#pragma once
#include <cstdint>

namespace obscura {

enum Color : int { WHITE = 0, BLACK = 1 };
enum PieceType : int { NO_TYPE = 0, PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum Variant : int { STANDARD = 0, KING_OF_THE_HILL = 1, THREE_CHECK = 2 };

constexpr int EMPTY = 0;

// Pieces are encoded as (color << 3) | type, so they fit in 4 bits.
constexpr int make_piece(int color, int type) { return (color << 3) | type; }
constexpr int type_of(int piece) { return piece & 7; }
constexpr int color_of(int piece) { return piece >> 3; }

// 0x88 board: square = rank * 16 + file. Off-board squares have bit 0x88 set.
constexpr bool on_board(int sq) { return (sq & 0x88) == 0; }
constexpr int rank_of(int sq) { return sq >> 4; }
constexpr int file_of(int sq) { return sq & 7; }
constexpr int to64(int sq) { return (sq >> 4) * 8 + (sq & 7); }

// Move layout: from (7 bits) | to (7 bits) | promotion type (3 bits) | flags.
using Move = uint32_t;
constexpr Move NO_MOVE = 0;
enum MoveFlag : uint32_t { F_CAPTURE = 1, F_EP = 2, F_CASTLE = 4, F_DOUBLE = 8 };

constexpr Move make_move(int from, int to, int promo = 0, uint32_t flags = 0) {
  return uint32_t(from) | (uint32_t(to) << 7) | (uint32_t(promo) << 14) | (flags << 17);
}
constexpr int move_from(Move m) { return m & 0x7F; }
constexpr int move_to(Move m) { return (m >> 7) & 0x7F; }
constexpr int move_promo(Move m) { return (m >> 14) & 0x7; }
constexpr uint32_t move_flags(Move m) { return m >> 17; }

struct MoveList {
  Move moves[256];
  int size = 0;
  void add(Move m) { moves[size++] = m; }
};

constexpr int MATE = 30000;
constexpr int MATE_BOUND = MATE - 512;
constexpr int INF = 32000;

}  // namespace obscura
