/* Obscura C API: a small, stable ABI so the engine can be driven from Python
 * (ctypes / CPython), C, or any language with an FFI.
 *
 * Variants: 0 = standard, 1 = king of the hill, 2 = three-check.
 * Return codes: 0 = ok, -1 = invalid FEN, -2 = buffer too small, -3 = no legal moves.
 */
#ifndef OBSCURA_H
#define OBSCURA_H

#ifdef _WIN32
#define OBSCURA_API __declspec(dllexport)
#else
#define OBSCURA_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

OBSCURA_API const char* obscura_version(void);
OBSCURA_API int obscura_perft(const char* fen, int variant, int depth, unsigned long long* nodes);
OBSCURA_API int obscura_legal_moves(const char* fen, int variant, char* buf, int buflen);
OBSCURA_API int obscura_evaluate(const char* fen, int variant, int* score);
OBSCURA_API int obscura_best_move(const char* fen, int variant, int depth, int movetime_ms, char* buf,
                                  int buflen, int* score);

#ifdef __cplusplus
}
#endif

#endif /* OBSCURA_H */
