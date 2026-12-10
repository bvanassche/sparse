/*
 * Typedef deferred_f_modifiers must stay isolated to the typedef's own inner
 * pointer/function type instead of leaking onto outer function declarators
 * such as 'extern defer_fp_nr_t make_fp(void);', while preserving pointer
 * compatibility for 'defer_fp_nr_t *pp' and MOD_BITWISE handling on wrapped
 * deferred typeof typedefs.
 */
static inline void (**get_nr(void))(void)
{
	return 0;
}

typedef typeof(*get_nr()) __attribute__((noreturn)) defer_fp_nr_t;
typedef defer_fp_nr_t __attribute__((pure)) defer_fp_nr_pure_t;

extern defer_fp_nr_t make_fp(void);

extern defer_fp_nr_t *pp;
extern void (__attribute__((noreturn)) **pp)(void);

extern defer_fp_nr_pure_t make_fp_pure(void);

_Static_assert(!__builtin_has_attribute(make_fp, noreturn),
	       "make_fp itself must not inherit noreturn");

int test_call(void)
{
	defer_fp_nr_t f = make_fp();

	_Static_assert(__builtin_has_attribute(f, noreturn),
		       "returned fn ptr must retain noreturn");
	(void)f;
	(void)pp;
	(void)make_fp_pure;
	return 42;
}

static inline int *get_ip(void)
{
	return 0;
}

typedef typeof(*get_ip()) defer_i_t;
typedef defer_i_t __attribute__((bitwise)) defer_bw_t;
_Static_assert(!__builtin_types_compatible_p(defer_bw_t, int),
	       "deferred typeof bitwise creates distinct restricted type");

defer_bw_t get_bw(void)
{
	return (defer_bw_t)0;
}

/*
 * check-name: typeof-deferred-fnptr-typedef-nr
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wbitwise $file
 *
 * check-output-ignore
 * check-output-contains: call\\..*make_fp
 * check-output-contains: ret\\.32 *\\$42
 */
