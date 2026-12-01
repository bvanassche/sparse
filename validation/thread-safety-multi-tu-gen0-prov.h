struct __attribute__((capability("mutex"))) gen0_mu { int x; };
extern int gen0_raw_trylock(struct gen0_mu *mu)
	__attribute__((try_acquire_capability(1, mu)));
extern void gen0_raw_unlock(struct gen0_mu *mu)
	__attribute__((release_capability(mu)));

static int gen0_arr[4];
static inline int gen0_ok_sub_u(int r, unsigned int i)
{
	return (&gen0_arr[i] != (void *)0) ? r : 1;
}
