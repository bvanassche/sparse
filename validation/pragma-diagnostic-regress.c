/*
 * Regression tests for _Pragma, #pragma GCC/clang diagnostic,
 * stringification whitespace preservation, wide string tokens,
 * -Wall vs -Wshadow, and -Wcontext fallthrough/conditional pragmas.
 */

/* 1. Stringification must not mutate cached macro token whitespace */
#define M_FOO foo
#define STR(x) #x
static const char s1[] = STR(M_FOO"bar");
static const char s2[] = STR(M_FOO "bar");
_Static_assert(sizeof(s1) == sizeof("M_FOO\"bar\""), "s1");
_Static_assert(sizeof(s2) == sizeof("M_FOO \"bar\""), "s2");

/* 2. Macro-expanded _Pragma parens and # directive inside _Pragma */
#define LP (
#define RP )
_Pragma LP "GCC diagnostic push" RP
_Pragma LP "GCC diagnostic ignored \"-Wdecl\"" RP
void macro_paren_pragma_suppressed(void) {}
_Pragma LP "GCC diagnostic pop" RP

_Pragma("#if 0")
void after_hash_in_pragma(void) {}

/* 3. UTF-16 / UTF-32 string literal tokens (stringify & paste) */
#define XSTR(x) STR(x)
#define PASTE(a, b) a ## b
static const char s_u16[] = STR(u"ab");
static const char s_u32[] = STR(U"cd");
static const char s_p16[] = XSTR(PASTE(u, "ab"));
_Static_assert(sizeof(s_u16) == sizeof("u\"ab\""), "u16 str");
_Static_assert(sizeof(s_u32) == sizeof("U\"cd\""), "u32 str");
_Static_assert(sizeof(s_p16) == sizeof("u\"ab\""), "u16 paste");

/* 4. -Wall pragma must not affect -Wshadow; -Wsparse-all does */
static int outer_sh;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
void wall_suppresses_decl(void) {
	int outer_sh = 1;
	(void)outer_sh;
}
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsparse-all"
void wsparse_all_suppresses_shadow(void) {
	int outer_sh = 2;
	(void)outer_sh;
}
#pragma GCC diagnostic pop

/* 5. -Wcontext void fallthrough & conditional context with pragmas */
static void ctx_acq(void) __attribute__((context(0, 1)));
static void ctx_rel(void) __attribute__((context(1, 0)));

static void ctx_void_fallthrough_warn(void)
{
	ctx_acq();
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
static void ctx_void_fallthrough_ignored(void)
{
	ctx_acq();
}
#pragma GCC diagnostic pop

static void ctx_cond_warn(int c)
{
	if (c)
		ctx_acq();
}

static void ctx_cond_ignored(int c)
{
	if (c) {
		ctx_acq();
	}
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
}
#pragma GCC diagnostic pop

static void use_syms(void)
{
	(void)s_u16; (void)s_u32; (void)s_p16; (void)outer_sh;
	ctx_acq();
	ctx_rel();
}

/*
 * check-name: pragma-diagnostic-regress
 * check-command: sparse -Wdecl -Wshadow -Wcontext $file
 *
 * check-error-start
pragma-diagnostic-regress.c:41:13: warning: symbol 'outer_sh' shadows an earlier one
pragma-diagnostic-regress.c:37:12: originally declared here
pragma-diagnostic-regress.c:24:6: warning: symbol 'after_hash_in_pragma' was not declared. Should it be static?
pragma-diagnostic-regress.c:58:13: warning: context imbalance in 'ctx_void_fallthrough_warn' - wrong count at exit
pragma-diagnostic-regress.c:73:9: warning: context imbalance in 'ctx_cond_warn' - wrong count at exit
 * check-error-end
 */
