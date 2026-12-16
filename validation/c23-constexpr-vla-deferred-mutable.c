/*
 * array_has_vla_size() must use conservative const-only folding so mutable
 * locals inside deferred array bounds are not folded into constant sizes
 * for C23 constexpr declarations.
 */
enum E1 : unsigned char;
struct B1 {
	enum E1 e;
};

static void f(void)
{
	int n = 4;
	constexpr int (*p)[sizeof(struct B1) ? n : n] = nullptr;

	n = 8;
	(void)p;
}

/*
 * check-name: c23-constexpr-vla-deferred-mutable
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-vla-deferred-mutable.c:14:23: error: constexpr variable 'p' cannot have variably modified type
 * check-error-end
 */
