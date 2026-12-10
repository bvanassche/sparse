/*
 * Negative zero (-0.0) of any floating-point width (float, double,
 * long double, _Float128) must evaluate as false in if, ?:, while,
 * do-while, and ! conditions by masking off the sign bit.
 */
int if_f(float x)
{
	if (x)
		return 1;
	return 0;
}

int if_d(double x)
{
	if (x)
		return 1;
	return 0;
}

int if_ld(long double x)
{
	if (x)
		return 1;
	return 0;
}

int if_f128(_Float128 x)
{
	if (x)
		return 1;
	return 0;
}

int sel_d(double x, int a, int b)
{
	return x ? a : b;
}

int while_ld(long double x)
{
	while (x)
		return 1;
	return 0;
}

int dowhile_f128(_Float128 x)
{
	int r = 0;

	do {
		r++;
		if (r > 1)
			break;
	} while (x);
	return r;
}

int not_d(double x)
{
	return !x;
}

int not_ld(long double x)
{
	return !x;
}

/*
 * check-name: compile-i386-float-cond
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^if_f:
 * check-output-contains: ^if_d:
 * check-output-contains: ^if_ld:
 * check-output-contains: ^if_f128:
 * check-output-contains: ^sel_d:
 * check-output-contains: ^while_ld:
 * check-output-contains: ^dowhile_f128:
 * check-output-contains: ^not_d:
 * check-output-contains: ^not_ld:
 * check-output-pattern(6): andl[[:space:]]*\\$2147483647,
 * check-output-pattern(3): andl[[:space:]]*\\$32767,
 * check-output-contains: setnz[[:space:]]*%
 */
