signed _BitInt(48) ptr_to_s48(int *p)
{
	return (signed _BitInt(48))p;
}

unsigned _BitInt(48) ptr_to_u48(int *p)
{
	return (unsigned _BitInt(48))p;
}

signed _BitInt(60) ptr_to_s60(int *p)
{
	return (signed _BitInt(60))p;
}

unsigned _BitInt(64) ptr_to_u64_ok(int *p)
{
	return (unsigned _BitInt(64))p;
}

/*
 * check-name: bitint-ptrtu-diag
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
bitint-ptrtu-diag.c:3:36: warning: non size-preserving pointer to integer cast
bitint-ptrtu-diag.c:8:38: warning: non size-preserving pointer to integer cast
bitint-ptrtu-diag.c:13:36: warning: non size-preserving pointer to integer cast
 * check-error-end
 */
