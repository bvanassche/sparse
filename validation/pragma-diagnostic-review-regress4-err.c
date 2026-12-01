/* Unterminated comments and inner string literals in _Pragma(...) */
_Pragma("GCC diagnostic push /* unterminated")
_Pragma("GCC diagnostic ignored \"-Wdecl\" /* unterminated")
_Pragma("/* unterminated")
_Pragma("once /* unterminated")
_Pragma("GCC diagnostic ignored \"-Wdecl")
_Pragma("GCC diagnostic ignored \"-Wdecl\\")
_Pragma("GCC diagnostic ignored \"-Wdecl\" \"unterm")

/*
 * check-name: pragma-diagnostic-review-regress4-err
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
pragma-diagnostic-review-regress4-err.c:2:1: error: unterminated comment in _Pragma
pragma-diagnostic-review-regress4-err.c:3:1: error: unterminated comment in _Pragma
pragma-diagnostic-review-regress4-err.c:4:1: error: unterminated comment in _Pragma
pragma-diagnostic-review-regress4-err.c:5:1: error: unterminated comment in _Pragma
pragma-diagnostic-review-regress4-err.c:6:1: error: unterminated string literal in _Pragma
pragma-diagnostic-review-regress4-err.c:7:1: error: unterminated string literal in _Pragma
pragma-diagnostic-review-regress4-err.c:8:1: error: unterminated string literal in _Pragma
 * check-error-end
 */
