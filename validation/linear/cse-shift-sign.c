/*
 * CSE must not merge shift instructions that carry incompatible shift-count
 * signedness or width metadata.
 */
unsigned long long f_cse(unsigned long long a, int s)
{
	return (a << s) | (a << (unsigned int)s);
}

/*
 * check-name: cse-shift-sign
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): shl\\.64.*%arg2
 */
