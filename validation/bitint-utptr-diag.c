int *s48_to_ptr(signed _BitInt(48) x)
{
	return (int *)x;
}

int *u48_to_ptr(unsigned _BitInt(48) x)
{
	return (int *)x;
}

int *s48_zero_to_ptr(void)
{
	return (int *)(signed _BitInt(48))0wb;
}

void *s48_to_voidp(signed _BitInt(48) x)
{
	return (void *)x;
}

/*
 * check-name: bitint-utptr-diag
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
bitint-utptr-diag.c:3:23: warning: non size-preserving integer to pointer cast
bitint-utptr-diag.c:8:23: warning: non size-preserving integer to pointer cast
 * check-error-end
 */
