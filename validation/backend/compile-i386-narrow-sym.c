/*
 * Local, parameter, and global storages must carry their symbol ctype so
 * narrow tests such as if (x) and if (++x) reload with movsxb/movzxb rather
 * than reading 32 bits, and emit_select_expr() must use 32-bit registers for
 * test/cmovz so narrow selects do not emit invalid movl ..., %al.
 */
extern signed char g_sc;

int if_local_sc(void)
{
	signed char x;

	x = 0;
	if (x)
		return 1;
	return 0;
}

int if_preinc_sc(void)
{
	signed char x;

	x = -1;
	if (++x)
		return 1;
	return 0;
}

int if_param_sc(signed char a)
{
	if (a)
		return 1;
	return 0;
}

int if_global_sc(void)
{
	if (g_sc)
		return 1;
	return 0;
}

int self_narrow_select(void)
{
	signed char x = (x ? 1 : 2);
	return x;
}

extern long long g_ll;

int if_ll_param(long long a)
{
	if (a)
		return 1;
	return 0;
}

int if_ll_global(void)
{
	if (g_ll)
		return 1;
	return 0;
}

int sel_ll_cond(long long c)
{
	return c ? 1 : 2;
}

int bi8_select_then_cmp(int c, _BitInt(8) a, _BitInt(8) b)
{
	_BitInt(8) r = c ? a : b;
	return (b < a) + (int)r;
}

int bi16_select_then_cmp(int c, _BitInt(16) a, _BitInt(16) b)
{
	_BitInt(16) r = c ? a : b;
	return (b < a) + (int)r;
}

long long sel_ll_const(int c)
{
	return c ? 0x1122334455667788LL : 0x0102030405060708LL;
}

long long widen_s(int x)
{
	return (long long)x;
}

unsigned long long widen_u(unsigned int x)
{
	return (unsigned long long)x;
}

long long sel_ll_val(int c, long long a, long long b)
{
	return c ? a : b;
}

int cast_ll_add(long long x)
{
	return (int)x + 1;
}

_BitInt(8) bi8_cmp_select(_BitInt(8) a, _BitInt(8) b)
{
	int r = (a < b);
	return r ? a : b;
}

int cmp_cast_bi8(int x)
{
	return (unsigned _BitInt(8))x == (unsigned _BitInt(8))5;
}

int cmp_add_bi8(unsigned _BitInt(8) a, unsigned _BitInt(8) b)
{
	return (unsigned _BitInt(8))(a + b) == (unsigned _BitInt(8))5;
}

int cmp_deref_bi8(unsigned _BitInt(8) *p, unsigned _BitInt(8) *q)
{
	return *p == *q;
}

int alias_clobber_u8(unsigned _BitInt(8) a, int x)
{
	int r1 = (a == (unsigned _BitInt(8))1);
	int r2 = !x;
	int r3 = (a == (unsigned _BitInt(8))1);
	return r1 + r2 + r3;
}

int cache_bi8_imm(unsigned _BitInt(8) a)
{
	int r1 = (a == (unsigned _BitInt(8))1);
	a = (unsigned _BitInt(8))2;
	int r2 = (a == (unsigned _BitInt(8))2);
	return r1 + r2;
}

extern unsigned __int128 g_u128;

void store_u128_neg(void)
{
	unsigned __int128 x = -1;
	g_u128 = x;
}

long long sel_ll_ret_cond(long long c)
{
	return c ? c : 0;
}

signed _BitInt(128) g_s128_a = 0x11111111222222223333333344444444wb;
signed _BitInt(128) g_s128_b = 0x55555555666666667777777788888888wb;
signed _BitInt(128) g_s128_dst;

void sel_s128(int c)
{
	g_s128_dst = c ? g_s128_a : g_s128_b;
}

unsigned _BitInt(128) g_u128_a, g_u128_b, g_u128_elvis;

void elvis_u128(void)
{
	g_u128_elvis = g_u128_a ?: g_u128_b;
}

struct sel_empty_t {};

void sel_empty(int c, struct sel_empty_t a, struct sel_empty_t b)
{
	struct sel_empty_t r = c ? a : b;
	(void)r;
}

struct sel_s5 { unsigned char a[5]; };
struct sel_s7 { unsigned char a[7]; };
extern struct sel_s5 g_sel_s5;
extern struct sel_s7 g_sel_s7;

void sel_s5_fn(int c, struct sel_s5 a, struct sel_s5 b)
{
	g_sel_s5 = c ? a : b;
}

void sel_s7_fn(int c, struct sel_s7 a, struct sel_s7 b)
{
	g_sel_s7 = c ? a : b;
}

struct sel_s3 { char a, b, c; };
struct sel_s3 g_sel_s3_a, g_sel_s3_b;

struct sel_s3 sel_s3_fn(int c)
{
	return c ? g_sel_s3_a : g_sel_s3_b;
}

/*
 * check-name: compile-i386-narrow-sym
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^if_local_sc:
 * check-output-contains: ^if_preinc_sc:
 * check-output-contains: ^if_param_sc:
 * check-output-contains: ^if_global_sc:
 * check-output-contains: ^self_narrow_select:
 * check-output-contains: ^if_ll_param:
 * check-output-contains: ^if_ll_global:
 * check-output-contains: ^sel_ll_cond:
 * check-output-contains: ^sel_ll_val:
 * check-output-contains: ^cast_ll_add:
 * check-output-contains: ^bi8_cmp_select:
 * check-output-pattern(13): movsxb[[:space:]].*, %e
 * check-output-excludes: movl[[:space:]].*, %[abcd]l
 * check-output-excludes: movq
 * check-output-excludes: mov[[:space:]]*%e[a-z][a-z], %[a-d][lhx]
 * check-output-contains: ^bi8_select_then_cmp:
 * check-output-contains: ^bi16_select_then_cmp:
 * check-output-contains: ^sel_ll_const:
 * check-output-contains: movl[[:space:]]*\\$1432778632, %edx
 * check-output-contains: movl[[:space:]]*\\$287454020, %edx
 * check-output-contains: ^widen_s:
 * check-output-pattern(2): cltd
 * check-output-contains: ^widen_u:
 * check-output-pattern(2): movl[[:space:]]*\\$0, %edx
 * check-output-pattern(9): movl[[:space:]]*%edx, 4(%esp)
 * check-output-contains: orl[[:space:]]*12(%esp), %eax
 * check-output-contains: ^sel_ll_ret_cond:
 * check-output-contains: ^sel_s128:
 * check-output-contains: movl[[:space:]]*g_s128_a+12,
 * check-output-contains: ^elvis_u128:
 * check-output-contains: orl[[:space:]]*g_u128_a+8,
 * check-output-contains: orl[[:space:]]*g_u128_a+12,
 * check-output-excludes: mov[[:space:]]*%eax, %edx
 * check-output-pattern(26): cmovz
 * check-output-contains: ^sel_empty:
 * check-output-contains: ^sel_s5_fn:
 * check-output-contains: movb[[:space:]]*%dl, 4(%esp)
 * check-output-contains: ^sel_s7_fn:
 * check-output-contains: movw[[:space:]]*%dx, 4(%esp)
 * check-output-contains: movb[[:space:]]*%dl, 6(%esp)
 * check-output-contains: ^sel_s3_fn:
 * check-output-contains: movzxw[[:space:]]*g_sel_s3_a, %e
 * check-output-contains: movzxb[[:space:]]*g_sel_s3_b+2, %e
 * check-output-excludes: movl[[:space:]]*g_sel_s3_
 * check-output-contains: ^cmp_cast_bi8:
 * check-output-contains: ^cmp_add_bi8:
 * check-output-contains: ^cmp_deref_bi8:
 * check-output-contains: ^alias_clobber_u8:
 * check-output-contains: ^cache_bi8_imm:
 * check-output-excludes: already have register %dl
 * check-output-contains: ^store_u128_neg:
 * check-output-contains: movl[[:space:]]*%edx, 12(%esp)
 * check-output-excludes: cmovz[[:space:]].*, %[abcd]l
 * check-output-pattern(3): movsxb[[:space:]]*(%esp), %eax[[:space:]]*# reload register
 */
