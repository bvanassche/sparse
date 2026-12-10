int *bitint_ptr_sub_neg(int *p)
{
	return p + (-1wb);
}

int *bitint_ptr_add_uneg(int *p)
{
	_BitInt(4) x = 15wb;

	(void)x;
	return p + (-1uwb);
}

/*
 * check-name: bitint-ptr-add
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: add\\.64 *%r[0-9]* <- %arg1, \\$-4$
 * check-output-contains: add\\.64 *%r[0-9]* <- %arg1, \\$4$
 */
