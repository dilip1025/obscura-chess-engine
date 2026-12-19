// UCI front-end for Obscura. Works with any UCI GUI (Cute Chess, Arena, BanksiaGUI)
// and adds a few debugging commands: `d`, `perft N`, `bench [depth]`, `eval`.
#include <algorithm>
#include <chrono>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "board.hpp"
#include "eval.hpp"
#include "search.hpp"

using namespace obscura;

namespace {

std::mutex out_mutex;

void send(const std::string& line) {
  std::lock_guard<std::mutex> lock(out_mutex);
  std::cout << line << std::endl;
}

std::string score_string(int score) {
  if (score > MATE_BOUND) return "mate " + std::to_string((MATE - score + 1) / 2);
  if (score < -MATE_BOUND) return "mate " + std::to_string(-(MATE + score) / 2);
  return "cp " + std::to_string(score);
}

void print_info(const SearchInfo& info) {
  std::ostringstream out;
  const int64_t ms = std::max<int64_t>(1, info.time_ms);
  out << "info depth " << info.depth << " score " << score_string(info.score) << " nodes " << info.nodes
      << " nps " << (info.nodes * 1000 / ms) << " time " << info.time_ms << " pv";
  for (Move m : info.pv) out << ' ' << Board::move_to_uci(m);
  send(out.str());
}

Variant parse_variant(std::string name) {
  std::transform(name.begin(), name.end(), name.begin(), ::tolower);
  if (name == "kingofthehill" || name == "koth") return KING_OF_THE_HILL;
  if (name == "3check" || name == "threecheck") return THREE_CHECK;
  return STANDARD;
}

void handle_position(Board& board, std::istringstream& in) {
  std::string token, fen;
  in >> token;
  if (token == "startpos") {
    fen = Board::START_FEN;
    in >> token;  // optional "moves"
  } else if (token == "fen") {
    while (in >> token && token != "moves") fen += token + ' ';
  } else {
    return;
  }
  if (!board.set_fen(fen)) {
    send("info string invalid fen, using startpos");
    board.set_fen(Board::START_FEN);
  }
  while (in >> token) {
    const Move m = board.parse_uci(token);
    if (m == NO_MOVE) {
      send("info string illegal move " + token);
      break;
    }
    board.make(m);
  }
}

SearchLimits parse_go(std::istringstream& in) {
  SearchLimits limits;
  std::string token;
  while (in >> token) {
    if (token == "depth") in >> limits.depth;
    else if (token == "movetime") in >> limits.movetime_ms;
    else if (token == "wtime") in >> limits.wtime;
    else if (token == "btime") in >> limits.btime;
    else if (token == "winc") in >> limits.winc;
    else if (token == "binc") in >> limits.binc;
    else if (token == "movestogo") in >> limits.movestogo;
    else if (token == "nodes") in >> limits.max_nodes;
    else if (token == "infinite") limits.infinite = true;
  }
  return limits;
}

void perft_divide(Board& board, int depth) {
  const auto start = std::chrono::steady_clock::now();
  MoveList list;
  board.legal_moves(list);
  uint64_t total = 0;
  for (int i = 0; i < list.size; ++i) {
    board.make(list.moves[i]);
    const uint64_t n = depth > 1 ? board.perft(depth - 1) : 1;
    board.unmake();
    total += n;
    send(Board::move_to_uci(list.moves[i]) + ": " + std::to_string(n));
  }
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
  send("\nNodes searched: " + std::to_string(total) + " (" + std::to_string(ms) + " ms)");
}

void bench(int depth) {
  static const char* kPositions[] = {
      "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
      "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
      "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
      "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
      "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
  };
  Searcher searcher(16);
  uint64_t nodes = 0;
  const auto start = std::chrono::steady_clock::now();
  for (const char* fen : kPositions) {
    Board board;
    board.set_fen(fen);
    SearchLimits limits;
    limits.depth = depth;
    const SearchResult r = searcher.search(board, limits);
    nodes += r.nodes;
    send(std::string(fen) + "  ->  " + Board::move_to_uci(r.best) + " (" + score_string(r.score) + ")");
  }
  const auto ms = std::max<int64_t>(
      1, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
  send(std::to_string(nodes) + " nodes " + std::to_string(nodes * 1000 / ms) + " nps");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "bench") {
    bench(argc > 2 ? std::atoi(argv[2]) : 6);
    return 0;
  }

  Board board;
  Searcher searcher(16);
  std::thread worker;
  auto stop_search = [&]() {
    if (worker.joinable()) {
      searcher.stop = true;
      worker.join();
    }
  };

  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;

    if (cmd == "uci") {
      send("id name Obscura 1.0");
      send("id author B Dilip");
      send("option name Hash type spin default 16 min 1 max 1024");
      send("option name UCI_Variant type combo default chess var chess var kingofthehill var 3check");
      send("uciok");
    } else if (cmd == "isready") {
      send("readyok");
    } else if (cmd == "setoption") {
      std::string token, name, value;
      in >> token >> name;  // "name" <id>
      while (in >> token && token != "value") name += ' ' + token;
      in >> value;
      stop_search();
      if (name == "Hash") searcher.resize_tt(std::max(1, std::atoi(value.c_str())));
      if (name == "UCI_Variant") board.variant = parse_variant(value);
    } else if (cmd == "ucinewgame") {
      stop_search();
      searcher.clear();
      board.set_fen(Board::START_FEN);
    } else if (cmd == "position") {
      stop_search();
      handle_position(board, in);
    } else if (cmd == "go") {
      stop_search();
      std::string peek;
      std::istringstream copy(line);
      copy >> peek >> peek;
      if (peek == "perft") {
        int depth = 1;
        copy >> depth;
        perft_divide(board, depth);
        continue;
      }
      const SearchLimits limits = parse_go(in);
      worker = std::thread([&searcher, limits, snapshot = board]() mutable {
        const SearchResult r = searcher.search(snapshot, limits, print_info);
        send("bestmove " + (r.best == NO_MOVE ? std::string("0000") : Board::move_to_uci(r.best)));
      });
    } else if (cmd == "perft") {
      int depth = 1;
      in >> depth;
      stop_search();
      perft_divide(board, depth);
    } else if (cmd == "bench") {
      int depth = 6;
      in >> depth;
      stop_search();
      bench(depth);
    } else if (cmd == "stop") {
      stop_search();
    } else if (cmd == "d") {
      send(board.pretty());
    } else if (cmd == "eval") {
      send("static eval (side to move): " + std::to_string(evaluate(board)) + " cp");
    } else if (cmd == "quit") {
      break;
    }
  }
  stop_search();
  return 0;
}
