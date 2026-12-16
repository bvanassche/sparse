/*
 * Comma expressions are not integer constant expressions, so array_has_vla_size()
 * must treat comma-tainted array bounds (both collapsed and deferred) as
 * variably modified types in C23 constexpr declarations.
 */
struct Inc;

static void f(void)
{
	constexpr int (*p)[(sizeof(struct Inc), 4)] = nullptr;
	constexpr int (*q)[(1, 4)] = nullptr;
	(void)p;
	(void)q;
}

/*
 * check-name: c23-constexpr-vla-probe-err
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-vla-probe-err.c:10:29: error: cannot size expression
c23-constexpr-vla-probe-err.c:10:23: error: constexpr variable 'p' cannot have variably modified type
c23-constexpr-vla-probe-err.c:11:23: error: constexpr variable 'q' cannot have variably modified type
 * check-error-end
 */
