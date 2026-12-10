/*
 * Promoting a -include preamble extern inline __attribute__((gnu_inline))
 * definition in a TU must emit -Wdecl for both first-use promotion and
 * multi-TU promotion after an earlier unpromoted TU, while keeping unpromoted
 * uses quiet.
 */
static int (*tu2_p1)(void) = gi_pre_single;
inline __attribute__((gnu_inline)) int gi_pre_single(void);

static int (*tu2_p2)(void) = gi_pre_tu2_promo;
inline __attribute__((gnu_inline)) int gi_pre_tu2_promo(void);

static int (*tu2_p3)(void) = gi_pre_unpromoted;

static int (*tu2_p4)(void) = gi_pre_blk_ext;
inline __attribute__((gnu_inline)) int gi_pre_blk_ext(void);

static int (*tu2_p5)(void) = gi_pre_declared;
inline __attribute__((gnu_inline)) int gi_pre_declared(void);

/*
 * check-name: gnu-inline-wdecl-promo-include
 * check-command: sparse -Wdecl -include ./gnu-inline-wdecl-promo-include.inc ./gnu-inline-wdecl-promo-include-tu1.inc $file
 *
 * check-error-start
gnu-inline-wdecl-promo-include.c: note: in included file (through builtin):
./gnu-inline-wdecl-promo-include.inc:1:47: warning: symbol 'gi_pre_single' was not declared. Should it be static?
./gnu-inline-wdecl-promo-include.inc:6:47: warning: symbol 'gi_pre_tu2_promo' was not declared. Should it be static?
./gnu-inline-wdecl-promo-include.inc:22:47: warning: symbol 'gi_pre_blk_ext' was not declared. Should it be static?
 * check-error-end
 */
