void *f_live_label(void)
{
	void *p = &&L1;

L1:
	return p;
}

void *f_dead_label(void)
{
	void *p = &&L1;

	return p;
	if (0) {
L1:
		return (void *)0;
	}
}

/*
 * check-name: llvm-label-pruned
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: blockaddress(@f_live_label,
 * check-output-contains: blockaddress(@f_dead_label,
 */
