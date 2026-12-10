#define __rcu __attribute__((noderef, address_space(__rcu)))

struct s {
	int v;
};

inline int bad_cmp(struct s __rcu *a, struct s *b)
{
	return a == b;
}

static inline void *bad_cmp_addr(void)
{
	return (void *)&bad_cmp;
}
