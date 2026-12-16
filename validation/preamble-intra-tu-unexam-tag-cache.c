/*
 * find_preamble_tag_clone() must reuse an unexamined cached clone when
 * tag_def_gen advances within the same TU rather than evicting it and
 * splitting SYM_RESTRICT identity across declarations.
 */
bw_t *p1;

void use_before(void)
{
	(void)get_bw;
	(void)p1;
}

struct S {
	int x;
};

bw_t *p2;

bw_t f(void)
{
	bw_t a = get_bw();

	p1 = p2;
	return a;
}

/*
 * check-name: preamble-intra-tu-unexam-tag-cache
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-intra-tu-unexam-tag-cache.inc $file
 */
