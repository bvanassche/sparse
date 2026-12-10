/*
 * Verify nested typeof(typeof(...)) defers examining pointee types for
 * pointer arithmetic, __sizeof_ptr__, and polymorphic atomic builtins inside
 * unused inline functions, avoiding premature diagnostics from referenced
 * inline helpers.
 */

static inline int unused_helper(void)
{
	int __attribute__((address_space(1))) *x = (void *)0;
	return *(int *)x;
}

struct pointee {
	char a[sizeof(&unused_helper)];
};

extern struct pointee *p, *q;
extern struct pointee **pp;

static inline void unused_fn(void)
{
	typeof(typeof(p + 1)) a1;
	typeof(typeof(p - q)) a2;
	typeof(typeof(++p)) a3;
	typeof(typeof(p++)) a4;
	typeof(typeof(p += 1)) a5;
	typeof(typeof(p -= 1)) a6;
	typeof(typeof(__sizeof_ptr__(p))) a7;
	typeof(typeof(__sizeof_ptr__(struct pointee *))) a8;
	typeof(typeof(*__atomic_load_n(pp, 0))) a9;
	typeof(typeof(__atomic_load_n(pp, 0))) a10;

	(void)a1; (void)a2; (void)a3; (void)a4; (void)a5;
	(void)a6; (void)a7; (void)a8; (void)a9; (void)a10;
}

/*
 * check-name: typeof-nested-ptr-arith
 * check-command: sparse -Wno-decl $file
 */
