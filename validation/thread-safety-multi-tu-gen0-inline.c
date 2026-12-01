/*
 * Uncalled -include (gen-0) static inline functions suppress non-thread-safety
 * diagnostics while still emitting thread-safety warnings after all TUs run.
 */
int g0_unused_tu;

/*
 * check-name: thread-safety-multi-tu-gen0-inline-uncalled
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-inline.h $file
 *
 * check-error-start
thread-safety-multi-tu-gen0-inline.c: note: in included file (through builtin):
./thread-safety-multi-tu-gen0-inline.h:19:1: warning: mutex 'g0_global_mu' is still held at the end of function
./thread-safety-multi-tu-gen0-inline.h:18:19: note: mutex acquired here
 * check-error-end
 */
