/*
 * sym_needs_reexam() must avoid exponential re-traversal of unexamined
 * self-referential struct pointer graphs.
 */
struct rec_node {
	struct rec_node *p1, *p2, *p3, *p4, *p5, *p6;
	int val;
};

int check_rec_bcp(struct rec_node *p)
{
	return __builtin_constant_p(p == (void *)0);
}

/*
 * check-name: reexam-recursive-struct-bcp
 * check-command: sparse -Wno-decl $file
 */
