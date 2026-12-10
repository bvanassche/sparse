/*
 * Expanding a TU1-local inline definition during preamble evaluation or type
 * examination must record the preamble callee symbol while isolating both
 * eval_access_tracker and type_access_tracker so TU1-local accesses neither
 * leak into TU2 nor prevent TU2's own definition from being replayed.
 */
static inline int h_fwd_bad_in_tu2(void)
{
	int *p = 1;
	return *p;
}

static inline int helper_fwd(void)
{
	return 4;
}

static inline int h_rev_bad_in_tu2(void)
{
	int *p = 1;
	return *p;
}

static inline int helper_rev(void)
{
	return sizeof(&h_rev_bad_in_tu2) ? 4 : 4;
}

int (*tu2_fwd_fn(void))(void) { return outer_fwd; }
int tu2_fwd_sz(void) { return (int)sizeof(struct S_vla_fwd); }
int (*tu2_rev_fn(void))(void) { return outer_rev; }
int tu2_rev_sz(void) { return (int)sizeof(struct S_vla_rev); }

/*
 * check-name: inline-tu-expand-access-isolation
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./inline-tu-expand-access-isolation.inc ./inline-tu-expand-access-isolation-tu1.inc $file
 *
 * check-error-start
inline-tu-expand-access-isolation.c:20:18: warning: incorrect type in initializer (different base types)
inline-tu-expand-access-isolation.c:20:18:    expected int *p
inline-tu-expand-access-isolation.c:20:18:    got int
 * check-error-end
 */
