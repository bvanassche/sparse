void use_dbl(double x);
void use_ld(long double x);
void use_q(_Float128 x);

void test_diff_fmt(void)
{
	use_dbl(0.0);
	use_dbl(-0.0);
	use_q((_Float128)1.5);
	use_ld(1.5L);
	use_q((_Float128)1.5);
	use_ld(1.5L);
}

/*
 * check-name: cse-setfval-format-ppc64
 * check-command: test-linearize -std=c23 -Wno-decl --arch=ppc64 $file
 *
 * check-output-ignore
 * check-output-pattern(1): setfval\\.64 .*<- 0\\.0
 * check-output-pattern(1): setfval\\.64 .*<- -0\\.0
 * check-output-pattern(2): setfval\\.128 .*<- 1\\.5
 * check-output-pattern(2): call[[:space:]]*use_q,
 * check-output-pattern(2): call[[:space:]]*use_ld,
 */
