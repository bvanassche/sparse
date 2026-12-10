/*
 * i386 cdecl passes 64-bit arguments in 8 stack bytes, so arguments after a
 * 64-bit parameter must start at +8 bytes rather than overlapping at +4.
 */
long long add_ll_args(long long a, long long b)
{
	return a + b;
}

int after_ll_arg(long long a, int x)
{
	return a ? x : 0;
}

struct empty_arg {};

int after_empty_arg(struct empty_arg e, int b)
{
	(void)e;
	return b;
}

int after_empty_arg2(int a, struct empty_arg e, int b)
{
	(void)e;
	return a + b;
}

/*
 * check-name: compile-i386-arg-offset
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^add_ll_args:
 * check-output-contains: movl[[:space:]]*20(%esp), %edx
 * check-output-contains: movl[[:space:]]*24(%esp), %edx
 * check-output-contains: ^after_ll_arg:
 * check-output-contains: movl[[:space:]]*12(%esp), %eax
 * check-output-contains: ^after_empty_arg:
 * check-output-contains: movl[[:space:]]*4(%esp), %eax
 * check-output-contains: ^after_empty_arg2:
 */
