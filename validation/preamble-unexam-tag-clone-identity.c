/*
 * Reusing an unexamined cached preamble clone after an intra-TU tag_def_gen
 * bump preserves SYM_RESTRICT and SYM_STRUCT identity across declarations.
 */
struct Other o0;

bw_t *p1;
struct S {
	int x;
};
bw_t *p2;

void f_bw(void)
{
	p1 = p2;
}

S_t *sp1;
struct D {
	int x;
};
S_t *sp2;

void f_st(void)
{
	*sp1 = *sp2;
}

/*
 * check-name: preamble-unexam-tag-clone-identity
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-unexam-tag-clone-identity.inc $file
 */
