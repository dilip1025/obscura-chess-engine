"""Smoke tests for the Python bindings. Run from the repo root after building:

    python -m pytest python/test_bindings.py
"""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).parent))
from obscura import Engine, ObscuraError, Variant  # noqa: E402


@pytest.fixture(scope="module")
def engine():
    return Engine()


def test_perft_matches_known_values(engine):
    assert engine.perft(Engine.START_FEN, 3) == 8902


def test_legal_moves_from_start(engine):
    moves = engine.legal_moves(Engine.START_FEN)
    assert len(moves) == 20 and "e2e4" in moves


def test_best_move_finds_mate(engine):
    move, score = engine.best_move("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1", depth=4)
    assert move == "a1a8" and score > 29000


def test_king_of_the_hill(engine):
    move, _ = engine.best_move("7k/8/8/8/8/4K3/8/8 w - - 0 1", depth=3, variant=Variant.KING_OF_THE_HILL)
    assert move in {"e3d4", "e3e4"}


def test_invalid_fen_raises(engine):
    with pytest.raises(ObscuraError):
        engine.perft("not a fen", 1)
