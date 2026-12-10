/*
 * handle_bitfield() must defer SYM_RESTRICT wrapping a deferred typeof()
 * rather than failing at parse time with "unknown type 10", and must not
 * prematurely evaluate unused static inline helpers.
 */
static inline unsigned int h_unused(void)
{
	int *p = 1;
	return (unsigned int)!p;
}

struct s_u {
	typeof(0u) __attribute__((bitwise)) a : 3;
};

struct s_d {
	typeof(1.0) __attribute__((bitwise)) b : 3;
};

typedef typeof(0u) __attribute__((bitwise)) bw_t;
struct s_td {
	bw_t c : 3;
};

static inline int unused_bf(void)
{
	struct local_bf {
		typeof((void)&h_unused, 0u) __attribute__((bitwise)) d : 3;
	} x;
	return (int)sizeof(x);
}

/*
 * check-name: typeof-bitwise-bitfield
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-bitwise-bitfield.c:13:47: error: invalid bitfield specifier for type restricted unsigned int.
typeof-bitwise-bitfield.c:17:46: error: invalid modifier
typeof-bitwise-bitfield.c:22:16: error: invalid bitfield specifier for type restricted bw_t.
typeof-bitwise-bitfield.c:28:72: error: invalid bitfield specifier for type restricted unsigned int.
 * check-error-end
 */
