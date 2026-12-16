#define __bitwise __attribute__((bitwise))

enum __bitwise eb_bw : bool {
	B0 = 0,
	B1 = 1,
};

constexpr enum eb_bw e1 = B1 & B1;
static_assert(e1 == B1);
constexpr enum eb_bw e2 = e1 & B1;
static_assert(e2 == B1);

enum eb_bw f_eb_bw(enum eb_bw x, enum eb_bw b)
{
	enum eb_bw t = x & ~b;
	return t;
}

/*
 * check-name: enum-bitwise-bool-constexpr
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: setne\\.8
 * check-output-excludes: store\\.1
 * check-output-excludes: setne\\.1
 */
