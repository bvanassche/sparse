static constexpr unsigned char a[4] = { 10, 20, 30, 40 };

int neg_signed_ok(void)
{
	return *((a + 1) + (-1));
}

int neg_i128_ok(void)
{
	return *((a + 1) + ((__int128)-1));
}

int unsigned_64_bad(void)
{
	return *((a + 1) + 0xffffffffffffffffUL);
}

int unsigned_128_bad(void)
{
	return *((a + 1) + ((unsigned __int128)-1));
}

/*
 * check-name: deref-unsigned-offset
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.32 *\\$10$
 * check-output-pattern(2): load\\.8
 */
