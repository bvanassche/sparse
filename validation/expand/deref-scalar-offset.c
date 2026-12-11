static constexpr int a = 42;

int ok_deref(void)
{
	return *(&a);
}

int oob_deref(void)
{
	return *(&a + 1);
}

int oob_byte_deref(void)
{
	return *(int *)((const char *)&a + 1);
}

/*
 * check-name: deref-scalar-offset
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$42$
 * check-output-pattern(2): load\\.32
 * check-error-start
expand/deref-scalar-offset.c:10:16: warning: invalid access past the end of 'a' (4 4)
 * check-error-end
 */
