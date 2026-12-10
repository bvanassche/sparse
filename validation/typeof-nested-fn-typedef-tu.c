/*
 * Redeclared function typedefs carrying type_accessed_syms must preserve
 * SYM_FN on ctx.ctype.base_type (so _Alignas, _Thread_local, constexpr,
 * noreturn, and block-scope extern linking work identically), and
 * apply_fn_ptr_modifiers() must clear examined/examined_once on cloned
 * SYM_PTR nodes so deferred noreturn applies after earlier sizeof(fp_raw_t).
 */
_Alignas(16) fn_t bad_align;
_Thread_local fn_t bad_tls;
constexpr fn_t bad_ce;
fn_t nr_fn __attribute__((noreturn));
_Static_assert(__builtin_has_attribute(nr_fn, noreturn), "nr_fn noreturn");

static fp_raw_t p_nr __attribute__((noreturn));
static fp_raw_t p_plain;
_Static_assert(__builtin_has_attribute(p_nr, noreturn), "p_nr noreturn");
_Static_assert(!__builtin_has_attribute(p_plain, noreturn), "p_plain not noreturn");

void caller(void)
{
	fn_t blk_conflict;
	blk_conflict(&h_fn);
}

extern int blk_conflict(double);

/*
 * check-name: typeof-nested-fn-typedef-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-nested-fn-typedef-tu.inc ./typeof-nested-fn-typedef-tu-tu1.inc $file
 *
 * check-error-start
typeof-nested-fn-typedef-tu.c:8:19: error: alignment specified for function 'bad_align'
typeof-nested-fn-typedef-tu.c:9:20: error: function 'bad_tls' cannot be thread-local
typeof-nested-fn-typedef-tu.c:10:16: error: function 'bad_ce' cannot be declared constexpr
typeof-nested-fn-typedef-tu.c:25:12: error: symbol 'blk_conflict' redeclared with different type (incompatible argument 1 (different base types)):
typeof-nested-fn-typedef-tu.c:25:12:    int extern [addressable] [signed] [toplevel] blk_conflict( ... )
typeof-nested-fn-typedef-tu.c:21:14: note: previously declared as:
typeof-nested-fn-typedef-tu.c:21:14:    void extern [usertype] blk_conflict( ... )
 * check-error-end
 */
