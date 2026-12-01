/* Exceed DIAG_STATE_MAX (1023) distinct states; verify one-time warning,
 * preservation of prior state, pop recovery, and multi-TU reset. */
#define P(x) _Pragma(#x)
#define S0(a) P(GCC diagnostic a "-Wdecl")
#define S1(a, b) S0(a) P(GCC diagnostic b "-Wshadow")
#define S2(a, b, c) S1(a, b) P(GCC diagnostic c "-Wcontext")
#define S3(a, b, c, d) S2(a, b, c) P(GCC diagnostic d "-Wunknown-attribute")
#define S4(a, b, c, d, e) S3(a, b, c, d) P(GCC diagnostic e "-Wthread-safety-attributes")
#define S5(a, b, c, d, e, f) S4(a, b, c, d, e) P(GCC diagnostic f "-Wthread-safety-verbose")
#define S6(a, b, c, d, e, f, g) S5(a, b, c, d, e, f) P(GCC diagnostic g "-Wthread-safety-negative")

#define E1(a, b, c, d, e, f) S6(a, b, c, d, e, f, ignored) S6(a, b, c, d, e, f, warning) S6(a, b, c, d, e, f, error)
#define E2(a, b, c, d, e) E1(a, b, c, d, e, ignored) E1(a, b, c, d, e, warning) E1(a, b, c, d, e, error)
#define E3(a, b, c, d) E2(a, b, c, d, ignored) E2(a, b, c, d, warning) E2(a, b, c, d, error)
#define E4(a, b, c) E3(a, b, c, ignored) E3(a, b, c, warning) E3(a, b, c, error)
#define E5(a, b) E4(a, b, ignored) E4(a, b, warning) E4(a, b, error)
#define E6(a) E5(a, ignored) E5(a, warning) E5(a, error)

static int outer_var;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic push
E6(ignored)
/* Overflow warning fires once even if -Weverything is ignored later */
#pragma GCC diagnostic ignored "-Weverything"
E6(warning)
#pragma GCC diagnostic pop
/* Pop restores -Wshadow ignored state */
static int suppressed_after_pop(void) { int outer_var = 1; return outer_var; }
#pragma GCC diagnostic pop
/* Pop restores default state: shadow warning fires in both TUs */
static int warned_after_second_pop(void) { int outer_var = 2; return outer_var; }

/*
 * check-name: pragma-diagnostic-overflow
 * check-command: sparse -Wno-decl -Wshadow $file $file
 *
 * check-error-start
pragma-diagnostic-overflow.c:27:1: warning: diagnostic pragma state limit (1023) exceeded; ignoring further diagnostic state changes
pragma-diagnostic-overflow.c:33:48: warning: symbol 'outer_var' shadows an earlier one
pragma-diagnostic-overflow.c:19:12: originally declared here
pragma-diagnostic-overflow.c:27:1: warning: diagnostic pragma state limit (1023) exceeded; ignoring further diagnostic state changes
pragma-diagnostic-overflow.c:33:48: warning: symbol 'outer_var' shadows an earlier one
pragma-diagnostic-overflow.c:19:12: originally declared here
 * check-error-end
 */
