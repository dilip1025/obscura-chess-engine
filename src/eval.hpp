#pragma once
#include "board.hpp"

namespace obscura {

// Static evaluation in centipawns from the side to move's point of view.
int evaluate(const Board& board);

// Material values used for move ordering (MVV-LVA).
int piece_value(int type);

}  // namespace obscura
