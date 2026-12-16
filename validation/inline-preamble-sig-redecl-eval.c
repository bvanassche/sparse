struct __attribute__((packed, address_space(1))) sf {
	int x;
};

static inline int h_late(void);
static inline long long h_rec(int n);
inline long long c99_fn(void);

int tu2_f(void)
{
	return h_late() + (int)h_rec(1) + (int)c99_fn() + outer_ext();
}

_Static_assert(sizeof(g_ext_var) == 8, "g_ext_var refreshed in TU2");

/*
 * check-name: inline-preamble-sig-redecl-eval
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-sig-redecl-eval.inc ./inline-preamble-sig-redecl-eval-tu1.inc $file
 */
