#include "board.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

namespace obscura {

const char* Board::START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

namespace {

constexpr int KNIGHT_OFFSETS[8] = {33, 31, 18, 14, -33, -31, -18, -14};
constexpr int KING_OFFSETS[8] = {1, -1, 16, -16, 15, 17, -15, -17};
constexpr int DIAGONALS[4] = {15, 17, -15, -17};
constexpr int ORTHOGONALS[4] = {1, -1, 16, -16};

struct Zobrist {
  uint64_t piece[16][128];
  uint64_t side;
  uint64_t castling[16];
  uint64_t ep[128];
  uint64_t checks[2][4];

  Zobrist() {
    uint64_t state = 0x9E3779B97F4A7C15ULL;
    auto next = [&state]() {
      state ^= state << 13;
      state ^= state >> 7;
      state ^= state << 17;
      return state;
    };
    for (auto& row : piece)
      for (auto& v : row) v = next();
    side = next();
    for (auto& v : castling) v = next();
    for (auto& v : ep) v = next();
    for (auto& row : checks)
      for (auto& v : row) v = next();
  }
};

const Zobrist Z;

struct CastleMask {
  int mask[128];
  CastleMask() {
    for (int& m : mask) m = 15;
    mask[0] = 15 & ~2;    // a1 rook
    mask[7] = 15 & ~1;    // h1 rook
    mask[4] = 15 & ~3;    // e1 king
    mask[112] = 15 & ~8;  // a8 rook
    mask[119] = 15 & ~4;  // h8 rook
    mask[116] = 15 & ~12; // e8 king
  }
};

const CastleMask CASTLE;

std::string square_name(int sq) {
  std::string s;
  s += char('a' + file_of(sq));
  s += char('1' + rank_of(sq));
  return s;
}

}  // namespace

Board::Board() { set_fen(START_FEN); }

void Board::put(int sq, int piece) {
  squares[sq] = piece;
  hash ^= Z.piece[piece][sq];
}

void Board::remove(int sq) {
  hash ^= Z.piece[squares[sq]][sq];
  squares[sq] = EMPTY;
}

uint64_t Board::compute_hash() const {
  uint64_t h = 0;
  for (int sq = 0; sq < 128; ++sq)
    if (on_board(sq) && squares[sq]) h ^= Z.piece[squares[sq]][sq];
  if (side == BLACK) h ^= Z.side;
  h ^= Z.castling[castling];
  if (ep != -1) h ^= Z.ep[ep];
  for (int c = 0; c < 2; ++c) h ^= Z.checks[c][std::min(checks[c], 3)];
  return h;
}

bool Board::set_fen(const std::string& fen) {
  std::istringstream in(fen);
  std::string placement, stm, cast = "-", eps = "-", extra;
  int hm = 0, fm = 1;
  if (!(in >> placement >> stm)) return false;
  in >> cast >> eps;
  if (!(in >> hm)) hm = 0;
  if (!(in >> fm)) fm = 1;
  in >> extra;

  int sq_buf[128];
  std::memset(sq_buf, 0, sizeof(sq_buf));
  int kings[2] = {-1, -1};
  int rank = 7, file = 0;
  static const std::string kPieces = "pnbrqk";
  for (char c : placement) {
    if (c == '/') {
      --rank;
      file = 0;
      continue;
    }
    if (std::isdigit(static_cast<unsigned char>(c))) {
      file += c - '0';
      continue;
    }
    auto idx = kPieces.find(char(std::tolower(static_cast<unsigned char>(c))));
    if (idx == std::string::npos || file > 7 || rank < 0) return false;
    int color = std::isupper(static_cast<unsigned char>(c)) ? WHITE : BLACK;
    int sq = rank * 16 + file;
    sq_buf[sq] = make_piece(color, int(idx) + 1);
    if (idx == 5) kings[color] = sq;
    ++file;
  }
  if (kings[WHITE] < 0 || kings[BLACK] < 0) return false;

  std::memcpy(squares, sq_buf, sizeof(squares));
  king_sq[WHITE] = kings[WHITE];
  king_sq[BLACK] = kings[BLACK];
  side = (stm == "b") ? BLACK : WHITE;
  castling = 0;
  for (char c : cast) {
    if (c == 'K') castling |= 1;
    if (c == 'Q') castling |= 2;
    if (c == 'k') castling |= 4;
    if (c == 'q') castling |= 8;
  }
  ep = -1;
  if (eps.size() == 2 && eps[0] >= 'a' && eps[0] <= 'h' && eps[1] >= '1' && eps[1] <= '8')
    ep = (eps[1] - '1') * 16 + (eps[0] - 'a');
  halfmove = hm;
  fullmove = fm;

  // Optional three-check field: "W+B" checks already delivered (e.g. "1+0").
  checks[WHITE] = checks[BLACK] = 0;
  if (!extra.empty()) {
    std::string s = extra;
    if (s[0] == '+') s = s.substr(1);
    auto plus = s.find('+');
    if (plus != std::string::npos) {
      checks[WHITE] = std::clamp(std::atoi(s.substr(0, plus).c_str()), 0, 3);
      checks[BLACK] = std::clamp(std::atoi(s.substr(plus + 1).c_str()), 0, 3);
    }
  }

  undo_stack_.clear();
  hash_history_.clear();
  hash = compute_hash();
  return true;
}

std::string Board::fen() const {
  static const char kChars[] = " PNBRQK  pnbrqk";
  std::string out;
  for (int rank = 7; rank >= 0; --rank) {
    int empty = 0;
    for (int file = 0; file < 8; ++file) {
      int p = squares[rank * 16 + file];
      if (!p) {
        ++empty;
        continue;
      }
      if (empty) out += char('0' + empty), empty = 0;
      out += kChars[p];
    }
    if (empty) out += char('0' + empty);
    if (rank) out += '/';
  }
  out += side == WHITE ? " w " : " b ";
  std::string c;
  if (castling & 1) c += 'K';
  if (castling & 2) c += 'Q';
  if (castling & 4) c += 'k';
  if (castling & 8) c += 'q';
  out += c.empty() ? "-" : c;
  out += ' ';
  out += ep == -1 ? "-" : square_name(ep);
  out += ' ' + std::to_string(halfmove) + ' ' + std::to_string(fullmove);
  if (variant == THREE_CHECK)
    out += ' ' + std::to_string(checks[WHITE]) + '+' + std::to_string(checks[BLACK]);
  return out;
}

std::string Board::pretty() const {
  static const char kChars[] = ".PNBRQK  pnbrqk";
  std::ostringstream out;
  for (int rank = 7; rank >= 0; --rank) {
    out << (rank + 1) << "  ";
    for (int file = 0; file < 8; ++file) out << kChars[squares[rank * 16 + file]] << ' ';
    out << '\n';
  }
  out << "\n   a b c d e f g h\n\nFEN: " << fen() << '\n';
  return out.str();
}

bool Board::attacked(int sq, int by) const {
  if (by == WHITE) {
    const int pawn = make_piece(WHITE, PAWN);
    if (on_board(sq - 15) && squares[sq - 15] == pawn) return true;
    if (on_board(sq - 17) && squares[sq - 17] == pawn) return true;
  } else {
    const int pawn = make_piece(BLACK, PAWN);
    if (on_board(sq + 15) && squares[sq + 15] == pawn) return true;
    if (on_board(sq + 17) && squares[sq + 17] == pawn) return true;
  }
  const int knight = make_piece(by, KNIGHT);
  for (int off : KNIGHT_OFFSETS) {
    int t = sq + off;
    if (on_board(t) && squares[t] == knight) return true;
  }
  const int king = make_piece(by, KING);
  for (int off : KING_OFFSETS) {
    int t = sq + off;
    if (on_board(t) && squares[t] == king) return true;
  }
  for (int d : DIAGONALS) {
    for (int t = sq + d; on_board(t); t += d) {
      int p = squares[t];
      if (!p) continue;
      if (color_of(p) == by && (type_of(p) == BISHOP || type_of(p) == QUEEN)) return true;
      break;
    }
  }
  for (int d : ORTHOGONALS) {
    for (int t = sq + d; on_board(t); t += d) {
      int p = squares[t];
      if (!p) continue;
      if (color_of(p) == by && (type_of(p) == ROOK || type_of(p) == QUEEN)) return true;
      break;
    }
  }
  return false;
}

void Board::generate(MoveList& list, bool captures_only) const {
  const int us = side, them = us ^ 1;
  for (int s = 0; s < 128; ++s) {
    if (!on_board(s)) {
      s += 7;
      continue;
    }
    const int p = squares[s];
    if (!p || color_of(p) != us) continue;
    const int t = type_of(p);

    if (t == PAWN) {
      const int dir = us == WHITE ? 16 : -16;
      const int start_rank = us == WHITE ? 1 : 6;
      const int promo_rank = us == WHITE ? 7 : 0;
      int to = s + dir;
      if (on_board(to) && !squares[to]) {
        if (rank_of(to) == promo_rank) {
          list.add(make_move(s, to, QUEEN));
          if (!captures_only) {
            list.add(make_move(s, to, ROOK));
            list.add(make_move(s, to, BISHOP));
            list.add(make_move(s, to, KNIGHT));
          }
        } else if (!captures_only) {
          list.add(make_move(s, to));
          if (rank_of(s) == start_rank && !squares[to + dir])
            list.add(make_move(s, to + dir, 0, F_DOUBLE));
        }
      }
      for (int cd : {dir - 1, dir + 1}) {
        to = s + cd;
        if (!on_board(to)) continue;
        const int target = squares[to];
        if (target && color_of(target) == them) {
          if (rank_of(to) == promo_rank) {
            for (int promo : {QUEEN, ROOK, BISHOP, KNIGHT}) list.add(make_move(s, to, promo, F_CAPTURE));
          } else {
            list.add(make_move(s, to, 0, F_CAPTURE));
          }
        } else if (to == ep) {
          list.add(make_move(s, to, 0, F_CAPTURE | F_EP));
        }
      }
      continue;
    }

    if (t == KNIGHT || t == KING) {
      const int* offs = t == KNIGHT ? KNIGHT_OFFSETS : KING_OFFSETS;
      for (int i = 0; i < 8; ++i) {
        int to = s + offs[i];
        if (!on_board(to)) continue;
        const int target = squares[to];
        if (!target) {
          if (!captures_only) list.add(make_move(s, to));
        } else if (color_of(target) == them) {
          list.add(make_move(s, to, 0, F_CAPTURE));
        }
      }
      if (t == KING && !captures_only) {
        const int rook = make_piece(us, ROOK);
        if (us == WHITE && s == 4) {
          if ((castling & 1) && !squares[5] && !squares[6] && squares[7] == rook &&
              !attacked(4, BLACK) && !attacked(5, BLACK))
            list.add(make_move(4, 6, 0, F_CASTLE));
          if ((castling & 2) && !squares[3] && !squares[2] && !squares[1] && squares[0] == rook &&
              !attacked(4, BLACK) && !attacked(3, BLACK))
            list.add(make_move(4, 2, 0, F_CASTLE));
        } else if (us == BLACK && s == 116) {
          if ((castling & 4) && !squares[117] && !squares[118] && squares[119] == rook &&
              !attacked(116, WHITE) && !attacked(117, WHITE))
            list.add(make_move(116, 118, 0, F_CASTLE));
          if ((castling & 8) && !squares[115] && !squares[114] && !squares[113] &&
              squares[112] == rook && !attacked(116, WHITE) && !attacked(115, WHITE))
            list.add(make_move(116, 114, 0, F_CASTLE));
        }
      }
      continue;
    }

    auto slide = [&](const int* dirs) {
      for (int i = 0; i < 4; ++i) {
        for (int to = s + dirs[i]; on_board(to); to += dirs[i]) {
          const int target = squares[to];
          if (!target) {
            if (!captures_only) list.add(make_move(s, to));
            continue;
          }
          if (color_of(target) == them) list.add(make_move(s, to, 0, F_CAPTURE));
          break;
        }
      }
    };
    if (t == BISHOP || t == QUEEN) slide(DIAGONALS);
    if (t == ROOK || t == QUEEN) slide(ORTHOGONALS);
  }
}

void Board::legal_moves(MoveList& list) {
  MoveList pseudo;
  generate(pseudo);
  list.size = 0;
  for (int i = 0; i < pseudo.size; ++i) {
    if (make(pseudo.moves[i])) {
      unmake();
      list.add(pseudo.moves[i]);
    }
  }
}

bool Board::make(Move m) {
  const int from = move_from(m), to = move_to(m), promo = move_promo(m);
  const uint32_t flags = move_flags(m);
  const int us = side, them = us ^ 1;
  const int piece = squares[from];

  Undo u{m, squares[to], castling, ep, halfmove, hash, {checks[0], checks[1]}};
  hash_history_.push_back(hash);

  if (ep != -1) hash ^= Z.ep[ep];
  hash ^= Z.castling[castling];

  if (flags & F_EP) {
    const int cap_sq = to + (us == WHITE ? -16 : 16);
    u.captured = squares[cap_sq];
    remove(cap_sq);
  } else if (squares[to]) {
    remove(to);
  }
  remove(from);
  put(to, promo ? make_piece(us, promo) : piece);

  if (flags & F_CASTLE) {
    const int rf = to > from ? from + 3 : from - 4;
    const int rt = to > from ? from + 1 : from - 1;
    const int rook = squares[rf];
    remove(rf);
    put(rt, rook);
  }
  if (type_of(piece) == KING) king_sq[us] = to;

  castling &= CASTLE.mask[from] & CASTLE.mask[to];
  hash ^= Z.castling[castling];
  ep = (flags & F_DOUBLE) ? (from + to) / 2 : -1;
  if (ep != -1) hash ^= Z.ep[ep];
  halfmove = (type_of(piece) == PAWN || u.captured) ? 0 : halfmove + 1;
  if (us == BLACK) ++fullmove;
  side = them;
  hash ^= Z.side;
  undo_stack_.push_back(u);

  if (attacked(king_sq[us], them)) {
    unmake();
    return false;
  }
  if (variant == THREE_CHECK && attacked(king_sq[them], us)) {
    hash ^= Z.checks[us][std::min(checks[us], 3)];
    ++checks[us];
    hash ^= Z.checks[us][std::min(checks[us], 3)];
  }
  return true;
}

void Board::unmake() {
  const Undo u = undo_stack_.back();
  undo_stack_.pop_back();
  hash_history_.pop_back();
  side ^= 1;
  const int us = side;

  if (u.move != NO_MOVE) {
    const int from = move_from(u.move), to = move_to(u.move);
    const uint32_t flags = move_flags(u.move);
    const int moved = squares[to];
    squares[from] = move_promo(u.move) ? make_piece(us, PAWN) : moved;
    if (flags & F_EP) {
      squares[to] = EMPTY;
      squares[to + (us == WHITE ? -16 : 16)] = u.captured;
    } else {
      squares[to] = u.captured;
    }
    if (flags & F_CASTLE) {
      const int rf = to > from ? from + 3 : from - 4;
      const int rt = to > from ? from + 1 : from - 1;
      squares[rf] = squares[rt];
      squares[rt] = EMPTY;
    }
    if (type_of(squares[from]) == KING) king_sq[us] = from;
    if (us == BLACK) --fullmove;
  }

  castling = u.castling;
  ep = u.ep;
  halfmove = u.halfmove;
  hash = u.hash;
  checks[0] = u.checks[0];
  checks[1] = u.checks[1];
}

void Board::make_null() {
  undo_stack_.push_back(Undo{NO_MOVE, EMPTY, castling, ep, halfmove, hash, {checks[0], checks[1]}});
  hash_history_.push_back(hash);
  if (ep != -1) hash ^= Z.ep[ep];
  ep = -1;
  ++halfmove;
  side ^= 1;
  hash ^= Z.side;
}

void Board::unmake_null() { unmake(); }

bool Board::variant_lost() const {
  if (variant == KING_OF_THE_HILL) {
    const int k = king_sq[side ^ 1];
    return k == 0x33 || k == 0x34 || k == 0x43 || k == 0x44;
  }
  if (variant == THREE_CHECK) return checks[side ^ 1] >= 3;
  return false;
}

bool Board::is_repetition() const {
  const int n = int(hash_history_.size());
  const int stop = std::max(0, n - halfmove);
  for (int i = n - 2; i >= stop; i -= 2)
    if (hash_history_[i] == hash) return true;
  return false;
}

bool Board::has_non_pawn_material(int color) const {
  for (int sq = 0; sq < 128; ++sq) {
    if (!on_board(sq)) continue;
    const int p = squares[sq];
    if (p && color_of(p) == color && type_of(p) != PAWN && type_of(p) != KING) return true;
  }
  return false;
}

std::string Board::move_to_uci(Move m) {
  std::string s = square_name(move_from(m)) + square_name(move_to(m));
  if (move_promo(m)) s += " nbrq"[move_promo(m) - 1];
  return s;
}

Move Board::parse_uci(const std::string& text) {
  MoveList list;
  legal_moves(list);
  for (int i = 0; i < list.size; ++i)
    if (move_to_uci(list.moves[i]) == text) return list.moves[i];
  return NO_MOVE;
}

uint64_t Board::perft(int depth) {
  if (depth == 0) return 1;
  if (variant_lost()) return 0;
  MoveList list;
  generate(list);
  uint64_t nodes = 0;
  for (int i = 0; i < list.size; ++i) {
    if (!make(list.moves[i])) continue;
    nodes += depth == 1 ? 1 : perft(depth - 1);
    unmake();
  }
  return nodes;
}

}  // namespace obscura
