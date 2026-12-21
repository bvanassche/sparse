/*
 * Multi-block loop backedges in memops must scan root_bb after the load so
 * post-load stores and clobbering calls are not skipped.
 */
void modify(int *p);

int f_loop_store(int *p, int n)
{
	int s = 0;

	*p = 1;
	for (int i = 0; i < n; i++) {
		s += *p;
		*p = 2;
	}
	return s;
}

int f_loop_call(int *p, int n)
{
	int s = 0;

	*p = 1;
	for (int i = 0; i < n; i++) {
		s += *p;
		modify(p);
	}
	return s;
}

int f_self_phi_clobber(int *p, int c, int n)
{
	int s = 0;

	if (c)
		*p = 1;
	else
		*p = 2;
	do {
		s += *p;
		*p = 3;
		if (c)
			s++;
	} while (--n > 0);
	return s;
}

int f_self_phi_call_clobber(int *p, int c, int n)
{
	int s = 0;

	if (c)
		*p = 1;
	else
		*p = 2;
	do {
		s += *p;
		modify(p);
		if (c)
			s++;
	} while (--n > 0);
	return s;
}

/*
 * check-name: llvm-memops-loop-clobber
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): load i32, ptr %[0-9][0-9]*, align 4
 * check-output-contains: phi i32 \\[ 3, %L13 \\], \\[ 1, %L9 \\], \\[ 2, %L10 \\]
 */
