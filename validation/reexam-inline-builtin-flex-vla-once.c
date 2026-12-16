struct sf;

struct flex {
	int n;
	int d[];
};

static inline void inl_flex(struct flex a[2])
{
	(void)a;
}

static inline void inl_vla(int n, int a[n])
{
	(void)a;
}

auto probe_val = __builtin_constant_p(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, address_space),
	(inl_flex((void *)0), inl_vla(1, (void *)0), 1), 0));
_Static_assert(sizeof(probe_val) > 0, "force parse eval");

struct sf {
	int x;
} __attribute__((address_space(1)));

void caller(int n)
{
	inl_flex((void *)0);
	inl_vla(n, (void *)0);
}

/*
 * check-name: re-examining uneval builtin args on inline decayed array does not duplicate warnings
 * check-command: sparse -std=gnu23 -Wflexible-array-array -Wvla -Wno-decl $file
 *
 * check-error-start
reexam-inline-builtin-flex-vla-once.c:8:42: warning: array of flexible structures
reexam-inline-builtin-flex-vla-once.c:13:41: warning: Variable length array is used.
 * check-error-end
 */
