/*
 * C5: lazily evaluated -include (gen0) static inline functions must retain
 * their provenance entries across TUs after ts_prov_clear().
 */
#pragma clang diagnostic warning "-Wthread-safety"

static void test_gen0_prov_tu1(struct gen0_mu *mu, unsigned int i)
{
	int r = gen0_raw_trylock(mu);
	if (gen0_ok_sub_u(r, i))
		gen0_raw_unlock(mu);
}

/*
 * check-name: thread-safety-multi-tu-gen0-prov
 * check-command: sparse -Wno-decl -include ./thread-safety-multi-tu-gen0-prov.h $file ./thread-safety-multi-tu-gen0-prov-b.c
 */
