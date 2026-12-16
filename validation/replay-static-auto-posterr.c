typedef unsigned int __attribute__((bitwise)) be32_t;

static inline const int *get_p(void)
{
	static const auto p = &(static const int){ (be32_t)1 };
	return p;
}

static inline int get_x(void)
{
	static const auto x = (be32_t)1 + 1;
	return x;
}

int err_fn(void)
{
	(void)undef_id;
	return *get_p() + get_x();
}

int live_fn(void)
{
	return *get_p() + get_x();
}

/*
 * check-name: replay-static-auto-posterr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
replay-static-auto-posterr.c:17:15: error: undefined identifier 'undef_id'
replay-static-auto-posterr.c:5:53: warning: cast to restricted be32_t
replay-static-auto-posterr.c:5:53: warning: incorrect type in initializer (different base types)
replay-static-auto-posterr.c:5:53:    expected int static const
replay-static-auto-posterr.c:5:53:    got restricted be32_t [usertype]
replay-static-auto-posterr.c:11:32: warning: cast to restricted be32_t
replay-static-auto-posterr.c:11:32: warning: restricted be32_t degrades to integer
 * check-error-end
 */
