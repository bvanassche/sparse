static constexpr unsigned char a[4] = { 10, 20, 30, 40 };

int neg_signed_ok(void)
{
	return *((a + 1) + (-1));
}

int unsigned_max_bad(void)
{
	return *((a + 1) + 0xffffffffU);
}

/*
 * check-name: deref-unsigned-offset-32
 * check-command: test-linearize -m32 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$10$
 * check-output-pattern(1): load\\.8
 */
