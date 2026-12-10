/*
 * An error in a promoted inline external definition evaluated after
 * evaluate_symbol_list() must not leave has_error set and suppress
 * expand-time or linearize-time warnings in other functions.
 */
#define __rcu __attribute__((noderef, address_space(__rcu)))

struct s {
	int v;
};

static inline void helper(struct s *p)
{
	(void)p;
}

static inline void call_helper(struct s __rcu *rp)
{
	helper(rp);
}

int caller(struct s __rcu *rp)
{
	call_helper(rp);
	return rp->v;
}

extern int promoted_err(struct s __rcu *a, struct s *b);
inline int promoted_err(struct s __rcu *a, struct s *b)
{
	return a == b;
}

/*
 * check-name: inline-promoted-error-no-suppress
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
inline-promoted-error-no-suppress.c:31:18: error: incompatible types in comparison expression (different address spaces):
inline-promoted-error-no-suppress.c:31:18:    struct s [noderef] __rcu *
inline-promoted-error-no-suppress.c:31:18:    struct s *
inline-promoted-error-no-suppress.c:19:16: warning: incorrect type in argument 1 (different address spaces)
inline-promoted-error-no-suppress.c:19:16:    expected struct s *p
inline-promoted-error-no-suppress.c:19:16:    got struct s [noderef] __rcu *rp
inline-promoted-error-no-suppress.c:25:16: warning: dereference of noderef expression
 * check-error-end
 */
