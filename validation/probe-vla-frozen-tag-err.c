/*
 * array_has_vla_size() must use clone_probe_expr_readonly() so probing a
 * frozen reexam array whose size references an unexamined tag does not
 * examine the shared tag under suppress_errors and swallow hard errors.
 */
struct S;
struct BadGen;
struct HolderGen {
	struct BadGen (*p)[2];
};

typedef int arr_gen_t[sizeof(struct S *) +
		      (0 ? (int)sizeof((struct HolderGen){ (int *)0 }) : 0)];

static void freeze_gen(void)
{
	auto v = ((arr_gen_t){ 0 })[0];
	_Static_assert(sizeof(v) > 0, "");
	(void)v;
}

struct BadGen {
	int a[1 << 29];
};

static int probe_generic(int x)
{
	return _Generic(x, arr_gen_t: 1, default: 0);
}

struct BadCe;
struct HolderCe {
	struct BadCe (*p)[2];
};

typedef int arr_ce_t[sizeof(struct S *) +
		     (0 ? (int)sizeof((struct HolderCe){ (int *)0 }) : 0)];

static void freeze_ce(void)
{
	auto v = ((arr_ce_t){ 0 })[0];
	_Static_assert(sizeof(v) > 0, "");
	(void)v;
}

struct BadCe {
	int b : 65;
};

static void probe_constexpr(void)
{
	constexpr arr_ce_t *p = (void *)0;
	(void)p;
}

int trigger_after(void)
{
	return (int)(sizeof(struct BadGen) + sizeof(struct BadCe) +
		     probe_generic(0));
}

/*
 * check-name: probe-vla-frozen-tag-err
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-vla-frozen-tag-err.c:13:61: warning: incorrect type in initializer (different base types)
probe-vla-frozen-tag-err.c:13:61:    expected struct BadGen ( *p )[2]
probe-vla-frozen-tag-err.c:13:61:    got int *
probe-vla-frozen-tag-err.c:37:59: warning: incorrect type in initializer (different base types)
probe-vla-frozen-tag-err.c:37:59:    expected struct BadCe ( *p )[2]
probe-vla-frozen-tag-err.c:37:59:    got int *
probe-vla-frozen-tag-err.c:23:14: error: array is too large
probe-vla-frozen-tag-err.c:47:15: error: bitfield 'b' is wider (65) than its type (int)
 * check-error-end
 */
