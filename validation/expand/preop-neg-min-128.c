typedef signed _BitInt(128) s128;
typedef signed _BitInt(65) s65;

s128 neg_min_128(void)
{
	s128 min = (s128)((unsigned _BitInt(128))1 << 127);
	return -min;
}

s65 neg_min_65(void)
{
	s65 min = (s65)((unsigned _BitInt(65))1 << 64);
	return -min;
}

/*
 * check-name: preop-neg-min-128
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
expand/preop-neg-min-128.c:7:16: warning: constant integer operation overflow
expand/preop-neg-min-128.c:13:16: warning: constant integer operation overflow
 * check-error-end
 */
