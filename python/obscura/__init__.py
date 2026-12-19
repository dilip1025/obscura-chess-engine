"""Python bindings for the Obscura chess engine (ctypes over the C ABI in include/obscura.h).

Build the shared library first (``cmake --build build``), then:

    >>> from obscura import Engine, Variant
    >>> eng = Engine()
    >>> eng.perft(Engine.START_FEN, 3)
    8902
    >>> eng.best_move(Engine.START_FEN, depth=6)
    ('d2d4', 0)
"""
from __future__ import annotations

import ctypes
import os
import sys
from enum import IntEnum
from pathlib import Path

__all__ = ["Engine", "Variant", "ObscuraError"]


class Variant(IntEnum):
    STANDARD = 0
    KING_OF_THE_HILL = 1
    THREE_CHECK = 2


class ObscuraError(RuntimeError):
    pass


_ERRORS = {-1: "invalid FEN", -2: "output buffer too small", -3: "no legal moves (game over)"}


def _library_names() -> list[str]:
    if sys.platform == "win32":
        return ["libobscura_c.dll", "obscura_c.dll"]
    if sys.platform == "darwin":
        return ["libobscura_c.dylib"]
    return ["libobscura_c.so"]


def _find_library() -> str:
    env = os.environ.get("OBSCURA_LIB")
    if env:
        return env
    root = Path(__file__).resolve().parents[2]
    for folder in (root / "build", root / "build" / "Release", Path(__file__).parent):
        for name in _library_names():
            candidate = folder / name
            if candidate.exists():
                return str(candidate)
    raise ObscuraError("Obscura shared library not found; build it with CMake or set OBSCURA_LIB")


class Engine:
    START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

    def __init__(self, library_path: str | None = None) -> None:
        lib = ctypes.CDLL(library_path or _find_library())
        lib.obscura_version.restype = ctypes.c_char_p
        lib.obscura_perft.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_ulonglong)]
        lib.obscura_legal_moves.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
        lib.obscura_evaluate.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
        lib.obscura_best_move.argtypes = [
            ctypes.c_char_p, ctypes.c_int, ctypes.c_int, ctypes.c_int,
            ctypes.c_char_p, ctypes.c_int, ctypes.POINTER(ctypes.c_int),
        ]
        self._lib = lib

    @staticmethod
    def _check(code: int) -> None:
        if code != 0:
            raise ObscuraError(_ERRORS.get(code, f"error code {code}"))

    @property
    def version(self) -> str:
        return self._lib.obscura_version().decode()

    def perft(self, fen: str, depth: int, variant: Variant = Variant.STANDARD) -> int:
        nodes = ctypes.c_ulonglong(0)
        self._check(self._lib.obscura_perft(fen.encode(), int(variant), depth, ctypes.byref(nodes)))
        return nodes.value

    def legal_moves(self, fen: str, variant: Variant = Variant.STANDARD) -> list[str]:
        buf = ctypes.create_string_buffer(4096)
        self._check(self._lib.obscura_legal_moves(fen.encode(), int(variant), buf, len(buf)))
        text = buf.value.decode()
        return text.split() if text else []

    def evaluate(self, fen: str, variant: Variant = Variant.STANDARD) -> int:
        score = ctypes.c_int(0)
        self._check(self._lib.obscura_evaluate(fen.encode(), int(variant), ctypes.byref(score)))
        return score.value

    def best_move(self, fen: str, depth: int = 6, movetime_ms: int = 0,
                  variant: Variant = Variant.STANDARD) -> tuple[str, int]:
        buf = ctypes.create_string_buffer(16)
        score = ctypes.c_int(0)
        self._check(self._lib.obscura_best_move(fen.encode(), int(variant), depth, movetime_ms,
                                                buf, len(buf), ctypes.byref(score)))
        return buf.value.decode(), score.value
