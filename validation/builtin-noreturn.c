static int f_abort(int c)
{
	if (c) {
		__builtin_abort();
		return 10;
	}
	return 1;
}

static int f_exit(int c)
{
	if (c) {
		__builtin_exit(1);
		return 20;
	}
	return 2;
}

static int f_trap(int c)
{
	if (c) {
		__builtin_trap();
		return 30;
	}
	return 3;
}

static int f_unreach(int c)
{
	if (c) {
		__builtin_unreachable();
		return 40;
	}
	return 4;
}

extern void __builtin_abort(void);

static int f_abort_redecl(int c)
{
	if (c) {
		__builtin_abort();
		return 50;
	}
	return 5;
}

/*
 * check-name: builtin-noreturn
 * check-command: test-linearize $file
 *
 * check-output-ignore
 * check-output-contains: call .*__builtin_abort
 * check-output-contains: call .*__builtin_exit
 * check-output-contains: call .*__builtin_trap
 * check-output-pattern(5): unreachable
 * check-output-excludes: \\$10
 * check-output-excludes: \\$20
 * check-output-excludes: \\$30
 * check-output-excludes: \\$40
 * check-output-excludes: \\$50
 */
