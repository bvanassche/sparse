/*
 * Probing __builtin_object_size() arg1 must not leak noderef or
 * __builtin_warning diagnostics in unevaluated contexts or duplicate live
 * warnings, and checking arguments of an unevaluated __builtin_object_size()
 * call must keep unevaluated_expr_depth incremented so VM/VLA pointer targets
 * and compile-time unevaluated builtins do not prematurely freeze aggregate
 * layouts.
 */
extern char buf[32];

unsigned long dead_sizeof(int __attribute__((noderef)) *np)
{
	return sizeof(__builtin_object_size(buf, __builtin_constant_p(*np)));
}

unsigned long dead_cond(int __attribute__((noderef)) *np)
{
	return 0 ? __builtin_object_size(buf, *np) : 0;
}

unsigned long dead_bwarn(void)
{
	return sizeof(__builtin_object_size(buf, __builtin_warning(1, "dead")));
}

unsigned long live_bcp(int __attribute__((noderef)) *np)
{
	return __builtin_object_size(buf, __builtin_constant_p(*np));
}

__SIZE_TYPE__ test_bos_vla_cl(int n)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	auto r = 0 ? __builtin_object_size(
		(char (*)[((struct box1){ .pad = 1, .e = (enum e1)2 }).e + n]){ (void *)0 }, 0) : 0;
	_Static_assert(sizeof(r) > 0, "r1");
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box1) == 16 && sizeof(struct box1) == 32, "bos_cl_dead");
	return r;
}

__SIZE_TYPE__ test_bos_direct_freeze(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	auto r = __builtin_object_size(&((struct box2){ .pad = 1, .e = (enum e2)2 }), 0);
	_Static_assert(sizeof(r) > 0, "r2");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 16 && sizeof(struct box2) == 32, "bos_direct");
	return r;
}

__SIZE_TYPE__ test_bos_nested_uneval_builtins(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	auto r = __builtin_object_size(
		__builtin_choose_expr(1,
			&((struct box3){ .pad = __builtin_constant_p(1), .e = (enum e3)2 }),
			(void *)0), 0);
	_Static_assert(sizeof(r) > 0, "r3");
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box3) == 16 && sizeof(struct box3) == 32, "bos_nested");
	return r;
}

/*
 * check-name: builtin-bos-uneval-freeze
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-error-start
builtin-bos-uneval-freeze.c:28:65: warning: dereference of noderef expression
 * check-error-end
 */
