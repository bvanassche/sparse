#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

static inline be32 bad_inline_bw(int x)
{
	return x;
}

static be32 dead_if_float_comma(int x)
{
	if (0.0)
		return bad_inline_bw(x);
	if ((1, 0))
		return bad_inline_bw(x);
	if (1 / 0)
		return (be32)x;
	return (be32)0;
}

/*
 * check-name: dead-if-float-comma-bitwise
 * check-command: sparse -Wbitwise -Wno-decl $file
 *
 * check-error-start
expand/dead-if-float-comma-bitwise.c:16:25: warning: cast to restricted be32
expand/dead-if-float-comma-bitwise.c:15:15: warning: division by zero
 * check-error-end
 */
