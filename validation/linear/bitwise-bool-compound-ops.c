/*
 * Bitwise & / &= with ~b and ^= ~0 on bool-underlying bitwise types must
 * evaluate at promoted int width rather than booleanizing ~b or ~0 first.
 */
#define __bitwise __attribute__((bitwise))

typedef bool __bitwise bw_bool;
enum __bitwise eb_bw : bool { EBW0, EBW1 };

bw_bool f_andnot_assign(bw_bool x, bw_bool b)
{
	x &= ~b;
	return x;
}

bw_bool f_andnot(bw_bool x, bw_bool b)
{
	return x & ~b;
}

bw_bool f_xornot0_assign(bw_bool x)
{
	x ^= ~0;
	return x;
}

enum eb_bw e_andnot_assign(enum eb_bw x, enum eb_bw b)
{
	x &= ~b;
	return x;
}

enum eb_bw e_andnot(enum eb_bw x, enum eb_bw b)
{
	return x & ~b;
}

/*
 * check-name: bitwise-bool-compound-ops
 * check-command: test-linearize -std=gnu23 -Wno-bitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(4): not\\.32
 * check-output-pattern(4): and\\.32
 * check-output-contains: ret\\.1[[:space:]]*\\$1
 * check-output-excludes: not\\.1
 */
