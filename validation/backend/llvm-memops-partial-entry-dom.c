/*
 * Folding a local load on a partial entry path must not substitute a
 * PSEUDO_REG defined in a branch that does not strictly dominate the load.
 */
struct S {
	int x;
	int y;
};

int f_noub(int c, int a)
{
	struct S s;

	if (c)
		s.x = a + 1;
	if (c)
		return s.x;
	return 0;
}

int f_dom_entry(int c, int a)
{
	struct S s;
	int v = a + 1;

	if (c)
		s.x = v;
	if (c)
		return s.x;
	return 0;
}

/*
 * check-name: llvm-memops-partial-entry-dom
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @f_noub
 * check-output-contains: define i32 @f_dom_entry
 */
