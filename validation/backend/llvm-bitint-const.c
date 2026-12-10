/*
 * Verify signed _BitInt(N) constants narrower than their ABI storage width
 * are sign-extended to the LLVM integer storage type in global initializers
 * and instruction immediates, while unsigned _BitInt(N) constants stay
 * zero-extended.
 */

static _BitInt(7) g_s7 = -1;
static unsigned _BitInt(7) g_u7 = -1;
static _BitInt(17) g_s17 = -1;
static _BitInt(48) g_s48 = -1;

struct s_bi {
	_BitInt(7) a;
	_BitInt(17) b;
};

static struct s_bi g_s = { -1, -1 };

void set_s7(void)
{
	g_s7 = -1;
}

int cmp_s7(_BitInt(7) x)
{
	return x == (_BitInt(7))-1;
}

int read_all(void)
{
	return (int)g_s7 + (int)g_u7 + (int)g_s17 + (int)g_s48 +
	       (int)g_s.a + (int)g_s.b;
}

/*
 * check-name: llvm-bitint-const
 * check-command: sparse-llvm-dis -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_s7 = private global i8 -1,
 * check-output-contains: @g_u7 = private global i8 127,
 * check-output-contains: @g_s17 = private global i32 -1,
 * check-output-contains: @g_s48 = private global i64 -1,
 * check-output-contains: @g_s = private global %struct\\.s_bi { i8 -1, i32 -1 },
 * check-output-contains: store i8 -1, \\(i8\\*\\|ptr\\) @g_s7,
 * check-output-contains: %0 = trunc i8 %ARG1\\. to i7
 * check-output-contains: %1 = sext i7 %0 to i8
 * check-output-contains: icmp eq i8 %1, -1
 */
