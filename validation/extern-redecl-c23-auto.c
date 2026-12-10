/*
 * C23 auto and constexpr initializers can be evaluated when examining the
 * type of a symbol that references them, so a context-dependent expression
 * in such an initializer makes the symbol context-dependent.
 */
static inline int blk_c23_auto_va_start_inline(int n, ...)
{
	__builtin_va_list ap;
	auto local = ({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; });
	extern typeof(local) b_c23_auto;
	extern typeof(local) b_c23_auto;

	return b_c23_auto;
}

int call_blk_c23_auto_va_start_inline(void)
{
	return blk_c23_auto_va_start_inline(1, 2);
}

static inline int blk_c23_direct_va_start(int n, ...)
{
	__builtin_va_list ap;
	auto local = (__builtin_c23_va_start(ap), 0);
	extern typeof(local) b_c23_va;
	extern typeof(local) b_c23_va;

	__builtin_va_end(ap);
	return b_c23_va;
}

static inline int blk_c23_constexpr_va_start(int n, ...)
{
	__builtin_va_list ap;
	constexpr int c = sizeof((__builtin_c23_va_start(ap), 1));
	extern typeof(c) b_c23_ce;
	extern const int b_c23_ce;

	(void)n;
	(void)ap;
	return b_c23_ce;
}

int call_blk_c23_constexpr_va_start(void)
{
	return blk_c23_constexpr_va_start(1, 2);
}

static inline int blk_c23_constexpr_stmt_array(int n, ...)
{
	static constexpr int c =
		sizeof(({ __builtin_va_list ap; __builtin_va_start(ap, n);
			  __builtin_va_end(ap); 1; }));
	extern int b_c23_ce_arr[c];
	extern int b_c23_ce_arr[sizeof(int)];

	(void)n;
	return b_c23_ce_arr[0];
}

int call_blk_c23_constexpr_stmt_array(void)
{
	return blk_c23_constexpr_stmt_array(1, 2);
}

/*
 * check-name: extern-redecl-c23-auto
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
