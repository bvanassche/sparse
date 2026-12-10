/*
 * Typedefs carrying type_accessed_syms must defer mode(...) and typeof(T)
 * inside unused static inline functions without replaying unused helpers,
 * must replay accessed helpers when actually used, and
 * type_needs_typeof_defer_rec() must allow revisiting structs at higher
 * ptr_budget so field ordering does not cause premature evaluation.
 */
static inline void unused_mode_redecl(void)
{
	T_unused_redecl __attribute__((mode(HI))) b;
	(void)b;
}

static inline void unused_typeof_redecl(void)
{
	typeof(T_unused_redecl) x;
	(void)x;
}

static inline void unused_mode_ext(void)
{
	T_unused_ext __attribute__((mode(HI))) b;
	(void)b;
}

static inline void unused_typeof_ext(void)
{
	typeof(T_unused_ext) x;
	(void)x;
}

int use_replayed_mode_and_typeof(void)
{
	T_used __attribute__((mode(HI))) a = 1;
	typeof(T_used) b = 2;
	return (int)a + b;
}

/*
 * check-name: typeof-nested-defer-replay-tu
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./typeof-nested-defer-replay-tu.inc ./typeof-nested-defer-replay-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^use_replayed_mode_and_typeof:
 * check-output-contains: ^h_used:
 * check-output-excludes: ^h_unused:
 */
