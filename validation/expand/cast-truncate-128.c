long long fn_bi_trunc_hi100(void)
{
	return (long long)((_BitInt(128))1 << 100);
}

long long fn_bi_trunc_hi64(void)
{
	return (long long)(((_BitInt(128))1 << 64) + 1);
}

long long fn_bi_trunc_neg_hi64(void)
{
	return (long long)((_BitInt(128))-1 - ((_BitInt(128))1 << 64));
}

unsigned long long fn_bi_utrunc_hi64(void)
{
	return (unsigned long long)(((_BitInt(128))1 << 64) + 1);
}

int trunc_int_40(void)
{
	return (int)((__int128)1 << 40);
}

long long no_trunc_neg1(void)
{
	return (long long)((_BitInt(128))-1);
}

unsigned long long no_utrunc_u64max(void)
{
	return (unsigned long long)(((unsigned _BitInt(128))1 << 64) - 1);
}

/*
 * check-name: cast-truncate-128
 * check-command: sparse -m64 -std=c23 -Wcast-truncate -Wno-decl $file
 *
 * check-error-start
expand/cast-truncate-128.c:3:44: warning: cast truncates bits from constant value (10000000000000000000000000 becomes 0)
expand/cast-truncate-128.c:8:52: warning: cast truncates bits from constant value (10000000000000001 becomes 1)
expand/cast-truncate-128.c:13:45: warning: cast truncates bits from constant value (fffffffffffffffeffffffffffffffff becomes ffffffffffffffff)
expand/cast-truncate-128.c:18:61: warning: cast truncates bits from constant value (10000000000000001 becomes 1)
expand/cast-truncate-128.c:23:34: warning: cast truncates bits from constant value (10000000000 becomes 0)
 * check-error-end
 */
