/* Companion TU 2 for thread-safety-multi-tu-gen0-prov.c */
#pragma clang diagnostic warning "-Wthread-safety"

static void test_gen0_prov_tu2(struct gen0_mu *mu, unsigned int i)
{
	int r = gen0_raw_trylock(mu);
	if (gen0_ok_sub_u(r, i))
		gen0_raw_unlock(mu);
}

/*
 * check-name: thread-safety-multi-tu-gen0-prov-b
 * check-command: sparse -Wno-decl -include ./thread-safety-multi-tu-gen0-prov.h $file
 */
