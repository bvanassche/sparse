int f_ld(long double x)
{
	return !!x;
}

int f_f64x(_Float64x x)
{
	return !!x;
}

/*
 * check-name: compile-i386-x87-bool-128
 * check-command: compile --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): movl[[:space:]]*24(%esp), %edx
 * check-output-pattern(2): andl[[:space:]]*\\$32767, %edx
 * check-output-excludes: 28(%esp)
 */
