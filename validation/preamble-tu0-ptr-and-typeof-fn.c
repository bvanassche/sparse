/*
 * - TU0 definitions with SYM_TYPEOF beneath SYM_PTR (tu0_p, tu0_fn_ptr) must
 *   resolve their SYM_TYPEOF nodes in TU0 so TU1 sees TU0's 4-byte pointee.
 * - Forward static function declarations via typeof(fn_t) (g_fwd1, g_fwd2)
 *   must not be misclassified as TU0 object definitions.
 */
struct sf_tu0 {
	int x;
} __attribute__((address_space(1)));

_Static_assert(sizeof(*tu0_p) == 4, "tu0_p pointee must stay 4");

void use_ok(unsigned int *u32p)
{
	tu0_fn_ptr(u32p);
}

void use_bad(unsigned long long *u64p)
{
	tu0_fn_ptr(u64p);
}

static r_tu0_t g_fwd1(void)
{
	return 1ULL;
}

static r_tu0_t g_fwd2(void)
{
	return 2ULL;
}

_Static_assert(sizeof(g_fwd1()) == 8, "g_fwd1 must be 8");
_Static_assert(sizeof(g_fwd2()) == 8, "g_fwd2 must be 8");

/*
 * check-name: preamble-tu0-ptr-and-typeof-fn
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -include ./preamble-tu0-ptr-and-typeof-fn.inc $file
 *
 * check-error-start
preamble-tu0-ptr-and-typeof-fn.c:20:20: warning: incorrect type in argument 1 (different type sizes)
preamble-tu0-ptr-and-typeof-fn.c:20:20:    expected unsigned int [usertype] *p
preamble-tu0-ptr-and-typeof-fn.c:20:20:    got unsigned long long *u64p
 * check-error-end
 */
