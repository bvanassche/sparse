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

int dead_then_live(void)
{
	if (0)
		return *get_p() + get_x();
	return *get_p() + get_x();
}

/*
 * check-name: replay-static-auto-dead-if
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
replay-static-auto-dead-if.c:5:53: warning: cast to restricted be32_t
replay-static-auto-dead-if.c:5:53: warning: incorrect type in initializer (different base types)
replay-static-auto-dead-if.c:5:53:    expected int static const [addressable]
replay-static-auto-dead-if.c:5:53:    got restricted be32_t [usertype]
replay-static-auto-dead-if.c:11:32: warning: cast to restricted be32_t
replay-static-auto-dead-if.c:11:32: warning: restricted be32_t degrades to integer
 * check-error-end
 */
