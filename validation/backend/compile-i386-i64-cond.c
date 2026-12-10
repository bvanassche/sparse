/*
 * 64-bit conditions in if, ?:, while, and do-while must combine both 32-bit
 * halves with orl (clearing the register cache so subsequent uses reload the
 * unmodified low word instead of lo | hi), avoid emitting out-of-range 64-bit
 * immediates, and guard NULL loop-condition storage (e.g. 64-bit doubles).
 */
int if_ll(long long c)
{
	if (c)
		return 1;
	return 0;
}

int if_ll_const(void)
{
	if (0x100000000LL)
		return 1;
	return 0;
}

int cond_ll(long long c, int a, int b)
{
	return c ? a : b;
}

int while_ll(long long c)
{
	while (c)
		return 1;
	return 0;
}

int dowhile_ll(long long c)
{
	int r = 0;

	do {
		r = 1;
		break;
	} while (c);
	return r;
}

long long if_ret_c(long long c)
{
	if (c)
		return c;
	return 0;
}

int if_ret_lo(long long c)
{
	if (c)
		return (int)c;
	return -1;
}

long long while_ret_c(long long c)
{
	while (c)
		return c;
	return 0;
}

long long dowhile_ret_c(long long c)
{
	do {
	} while (c);
	return c;
}

void while_double_null(void)
{
	while (1.0)
		break;
}

void dowhile_double_null(void)
{
	do {
		break;
	} while (1.0);
}

/*
 * check-name: compile-i386-i64-cond
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^if_ll:
 * check-output-contains: ^if_ll_const:
 * check-output-contains: ^cond_ll:
 * check-output-contains: ^while_ll:
 * check-output-contains: ^dowhile_ll:
 * check-output-contains: ^if_ret_c:
 * check-output-contains: ^if_ret_lo:
 * check-output-contains: ^while_ret_c:
 * check-output-contains: ^dowhile_ret_c:
 * check-output-contains: ^while_double_null:
 * check-output-contains: ^dowhile_double_null:
 * check-output-pattern(1): [[:space:]]orl[[:space:]]*\\$1, %eax
 * check-output-pattern(8): [[:space:]]orl[[:space:]]*[0-9][0-9]*(%esp), %eax
 * check-output-pattern(3): movl[[:space:]]*4(%esp), %eax[[:space:]]*# return low
 * check-output-pattern(1): movl[[:space:]]*4(%esp), %eax[[:space:]]*# return$
 * check-output-excludes: already have register %eax
 * check-output-excludes: \\$4294967296
 * check-error-start
backend/compile-i386-i64-cond.c:74:16: warning: floating point support is not implemented
backend/compile-i386-i64-cond.c:82:18: warning: floating point support is not implemented
 * check-error-end
 */
