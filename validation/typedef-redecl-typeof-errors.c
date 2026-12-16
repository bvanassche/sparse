/*
 * Redeclaring a typeof() typedef must preserve was_typeof provenance on
 * SYM_NODE and SYM_BITFIELD users so void/constexpr/_Thread_local/_Alignas
 * errors and bitfield diagnostics are not silently dropped.
 */
extern int helper_fn(void);

typedef typeof((void)0) td_v;
typedef typeof(1) td_i;
typedef typeof(helper_fn) td_f;

td_v bad_void_var;
constexpr td_i bad_ce_noinit;
constexpr td_f bad_ce_fn;
_Thread_local td_f bad_tls_fn;
_Alignas(16) td_f bad_alignas_fn;

struct S {
	td_i b1 : 1;
	td_i b2 : 2;
};

void block_tls_fn(void)
{
	_Thread_local td_i bad_tls;
	(void)bad_tls;
}

typedef typeof((void)0) td_v;
typedef typeof(1) td_i;
typedef typeof(helper_fn) td_f;

/*
 * check-name: typedef-redecl-typeof-errors
 * check-command: sparse -std=gnu23 -Wone-bit-signed-bitfield -Wdefault-bitfield-sign -Wno-decl $file
 *
 * check-error-start
typedef-redecl-typeof-errors.c:12:6: error: void declaration
typedef-redecl-typeof-errors.c:13:16: error: constexpr variable 'bad_ce_noinit' without initializer
typedef-redecl-typeof-errors.c:14:16: error: function 'bad_ce_fn' cannot be declared constexpr
typedef-redecl-typeof-errors.c:25:28: error: thread-local variable 'bad_tls' at block scope must be 'static' or 'extern'
typedef-redecl-typeof-errors.c:15:20: error: function 'bad_tls_fn' cannot be thread-local
typedef-redecl-typeof-errors.c:16:19: error: alignment specified for function 'bad_alignas_fn'
typedef-redecl-typeof-errors.c:19:20: error: dubious one-bit signed bitfield
typedef-redecl-typeof-errors.c:20:20: warning: dubious bitfield without explicit `signed' or `unsigned'
 * check-error-end
 */
