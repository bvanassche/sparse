static inline int h_unused(void)
{
	return 42;
}

static inline int h_used(void)
{
	return 7;
}

static inline int h_fn(void)
{
	return 0;
}

typedef typeof(*((typeof((void)&h_unused, &h_fn))0)) fn_u_t;
typedef typeof(*((typeof((void)&h_used, &h_fn))0)) fn_used_t;
typedef fn_u_t * __attribute__((noreturn)) fp_u_t;
typedef fn_used_t * __attribute__((noreturn)) fp_used_t;
