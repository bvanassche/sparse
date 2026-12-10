/*
 * Multiple OP_PHISOURCE instructions referencing the same PSEUDO_ARG with
 * distinct target types (pointer vs integer) must not overwrite a shared
 * pseudo->priv slot.
 */
int ext(int);
void sink(void *, long long);

void phi_shared_arg(int c, long long x)
{
	void *p;
	long long y;

	if (c == 0) {
		ext(0);
		p = (void *)x;
		y = 1;
	} else if (c == 1) {
		ext(1);
		p = (void *)0;
		y = x;
	} else {
		ext(2);
		p = (void *)x;
		y = x;
	}
	sink(p, y);
}

/*
 * check-name: llvm-phisrc-shared-arg
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: phi \\([^ ]*\\*\\|ptr\\)
 * check-output-contains: phi i64
 */
