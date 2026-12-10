/*
 * Exercise switch break outside a loop (and inside a loop), register reuse
 * when the same operand appears twice in select/binop, unsupported float
 * expressions/returns, non-standard scalar widths, and nested array
 * initializers without crashing or leaking.
 */
extern void sink(int x);

int switch_no_loop(int a)
{
	int r = 0;

	switch (a) {
	case 0:
		r = 1;
		break;
	case 1:
		r = 2;
		break;
	default:
		r = 3;
		break;
	}
	return r;
}

int switch_in_loop(int n)
{
	int sum = 0;
	int i;

	for (i = 0; i < n; i++) {
		switch (i) {
		case 0:
			sum = sum + 1;
			break;
		case 1:
			continue;
		default:
			sum = sum + 2;
			break;
		}
	}
	return sum;
}

int select_same(int c, int x)
{
	int y = c ? x : x;
	return y + y;
}

void float_cast(double d)
{
	int x = (int)(d + 1.5);
	sink(x);
}

double ret_float(void)
{
	return 1.5;
}

__int128 g128 = 1;

int binop_128(__int128 x)
{
	return (int)(x + 1);
}

_BitInt(8) binop_bi8(_BitInt(8) a, _BitInt(8) b)
{
	return a + b;
}

_BitInt(16) binop_bi16(_BitInt(16) a, _BitInt(16) b)
{
	return a + b;
}

int nested_arr[2][2] = { [0 ... 1] = { 1, 2 } };

struct bf_s {
	int a:3;
	int b:3;
	unsigned int u1:1;
	unsigned int u2:1;
	int c:12;
	int d:12;
	unsigned int uc:12;
	unsigned int ud:12;
};

void copy_bf(struct bf_s *s)
{
	s->a = s->b;
	s->u1 = s->u2;
	s->c = s->d;
	s->uc = s->ud;
	s->a = 3;
}

int switch_schar_neg(void)
{
	switch ((signed char)-1) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int switch_short_neg(void)
{
	switch ((short)-1) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int switch_uchar_ff(void)
{
	switch ((unsigned char)-1) {
	case 255:
		return 1;
	default:
		return 0;
	}
}

extern signed char g_sc;

int lnot_narrow(struct bf_s *s)
{
	return !s->a + !s->uc + !g_sc;
}

short cast_schar_short(void)
{
	return (short)g_sc;
}

struct empty_s {};

struct empty_s copy_empty(struct empty_s a)
{
	struct empty_s b;
	b = a;
	return b;
}

extern void void_fn(void);

void void_ternary(int c)
{
	c ? void_fn() : void_fn();
}

/* Narrow casts, unary ~, and loop tests must reload with movsx/movzx. */
int if_cast_short(void)
{
	if ((short)g_sc)
		return 1;
	return 0;
}

int while_cast_short(void)
{
	while ((short)g_sc)
		return 1;
	return 0;
}

extern _BitInt(8) g_bi8;

int if_not_bi8(void)
{
	if (~g_bi8)
		return 1;
	return 0;
}

int eq_not_bi8(void)
{
	return (~g_bi8) == (~g_bi8);
}

/* Non-byte-multiple casts and narrow divides must not overlap stack slots. */
struct bf_widen_s {
	unsigned int u1:1;
	unsigned int u7:7;
	unsigned int u12:12;
	unsigned int u20:20;
};

void bf_widen(struct bf_widen_s *p)
{
	p->u7 = p->u1;
	p->u12 = p->u1;
	p->u20 = p->u1;
}

_BitInt(8) div_bi8(_BitInt(8) a, _BitInt(8) b)
{
	return a / b;
}

/* Signed 17..31-bit bitfields and _BitInt(N) must sign-extend to 32 bits. */
struct bf20_s {
	int a:20;
};

int switch_bf20_neg(struct bf20_s *s)
{
	switch (s->a = -1) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int switch_bi3_neg(void)
{
	switch ((_BitInt(3))-1) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int switch_bi12_neg(void)
{
	switch ((_BitInt(12))-1) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int switch_bi20_neg(void)
{
	switch ((_BitInt(20))-1) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int switch_ubi12_max(void)
{
	switch ((unsigned _BitInt(12))-1) {
	case 4095:
		return 1;
	default:
		return 0;
	}
}

int loop_param_sc(signed char a)
{
	int c;

	c = 0;
	while (a) {
		c = c + 1;
		a = 0;
	}
	return c;
}

/* Non-power-of-two and > 32-bit aggregate copies use chunked moves. */
struct s3 { char a[3]; };
struct s5 { char a[5]; };

int copy_s3_guard(void)
{
	struct s3 x;
	signed char guard;
	struct s3 y;

	guard = 42;
	x = y;
	return guard;
}

void copy_s5(void)
{
	struct s5 x;
	struct s5 y;

	x = y;
}

/* Narrowing casts in loop conditions test the narrower cast type. */
extern _BitInt(16) g_bi16;

int while_narrow_not_bi16(void)
{
	while ((signed char)(~g_bi16))
		return 1;
	return 0;
}

int dowhile_narrow_not_bi16(void)
{
	int c;

	c = 0;
	do {
		c = c + 1;
		if (c > 3)
			break;
	} while ((signed char)(~g_bi16));
	return c;
}

/* Narrow post-increment carries its ctype onto the saved stack slot. */
int if_postinc_sc(void)
{
	signed char x;

	x = 0;
	if (x++)
		return 1;
	return 0;
}

/* Narrowing loop casts must not elide movsx via register cache. */
extern int g_int;
extern unsigned char g_uc;

int while_narrow_not_int(void)
{
	while ((signed char)(~g_int))
		return 1;
	return 0;
}

int while_narrow_not_uc(void)
{
	while ((signed char)(~g_uc))
		return 1;
	return 0;
}

int dowhile_narrow_not_uc(void)
{
	int c;

	c = 0;
	do {
		c = c + 1;
		if (c > 3)
			break;
	} while ((signed char)(~g_uc));
	return c;
}

int while_narrow_then_full(void)
{
	int x;

	x = ~g_int;
	while ((signed char)x)
		;
	return x;
}

unsigned int div_not_ubi8(unsigned _BitInt(8) a, unsigned _BitInt(8) b)
{
	return (unsigned int)((unsigned _BitInt(8))(~a) / b);
}

short store_short_str(void)
{
	short s = 0;
	s = (short)(unsigned long)"hi";
	return s;
}

/* Chunked copies and post-inc must not write past STOR_PSEUDO slots. */
void inc_ll(void)
{
	long long x;

	x = 1LL;
	x++;
}

void deref_s5(struct s5 *p, struct s5 *q)
{
	*p = *q;
}

/* > 32-bit STOR_VALUE copies use chunked 32-bit moves with sign-ext. */
extern long long g_ll;
extern __int128 side_i128(void);
extern __int128 g_i128;
extern _BitInt(48) side_bi48(void);
extern _BitInt(48) g_bi48;
extern _BitInt(128) side_bi128(void);
extern _BitInt(128) g_bi128;

int self_stmt_ll(void)
{
	long long x = ({ (void)x; 1LL; });
	return (int)x;
}

void assign_ll_imm(void)
{
	g_ll = 0x123456789abcdef0LL;
}

void store_cond_i128_neg(int c)
{
	__int128 x;

	x = c ? side_i128() : (__int128)-1;
	g_i128 = x;
}

void store_cond_bi48_neg(int c)
{
	_BitInt(48) x;

	x = c ? side_bi48() : (_BitInt(48))-1;
	g_bi48 = x;
}

void store_cond_bi128_neg(int c)
{
	_BitInt(128) x;

	x = c ? side_bi128() : (_BitInt(128))-1;
	g_bi128 = x;
}

int div_cast_bi8_right(unsigned _BitInt(8) a, int big)
{
	return (int)(a / (unsigned _BitInt(8))big);
}

int cmp_str_bi8(unsigned _BitInt(8) a)
{
	return a == (unsigned _BitInt(8))(unsigned long)"hi";
}

int cmp_str_bi8_lhs(unsigned _BitInt(8) a)
{
	return (unsigned _BitInt(8))(unsigned long)"hi" == a;
}

void store_i128_pos_u64(void)
{
	__int128 x = 0xffffffffffffffffULL;
	g_i128 = x;
}

extern signed _BitInt(7) g_bi7;
extern signed _BitInt(12) g_bi12;
extern signed _BitInt(24) g_bi24;

void store_neg_bi_mem(void)
{
	g_bi7 = -3;
	g_bi12 = -1000;
	g_bi24 = -100000;
}

int cmp_neg_bi(void)
{
	return (g_bi7 == (signed _BitInt(7))-3) +
	       (g_bi12 == (signed _BitInt(12))-1000) +
	       (g_bi24 == (signed _BitInt(24))-100000);
}

/*
 * check-name: compile-i386-edge
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^switch_no_loop:
 * check-output-contains: ^switch_in_loop:
 * check-output-pattern(3): jmp[[:space:]]*\\.L2[[:space:]]*# 'break'
 * check-output-pattern(2): jmp[[:space:]]*\\.L7[[:space:]]*# 'break'
 * check-output-contains: jmp[[:space:]]*\\.L5[[:space:]]*# 'continue'
 * check-output-excludes: jmp[[:space:]]*\\.L4[[:space:]]*# 'break'
 * check-output-contains: ^select_same:
 * check-output-contains: ^float_cast:
 * check-output-contains: ^ret_float:
 * check-output-contains: ^binop_128:
 * check-output-contains: ^binop_bi8:
 * check-output-contains: ^binop_bi16:
 * check-output-excludes: add[bwq][[:space:]].*, %e
 * check-output-contains: ^copy_bf:
 * check-output-contains: ^copy_s3_guard:
 * check-output-contains: ^copy_s5:
 * check-output-contains: ^while_narrow_not_bi16:
 * check-output-contains: ^dowhile_narrow_not_bi16:
 * check-output-contains: ^if_postinc_sc:
 * check-output-contains: ^while_narrow_not_int:
 * check-output-contains: ^while_narrow_not_uc:
 * check-output-contains: ^dowhile_narrow_not_uc:
 * check-output-contains: ^while_narrow_then_full:
 * check-output-pattern(8): movl[[:space:]]*(%esp), %eax[[:space:]]*# return
 * check-output-contains: ^div_not_ubi8:
 * check-output-contains: ^div_cast_bi8_right:
 * check-output-contains: ^cmp_str_bi8:
 * check-output-contains: ^cmp_str_bi8_lhs:
 * check-output-contains: cmpb[[:space:]]*%cl, %dl
 * check-output-excludes: cmpb[[:space:]]*\\$\\.L
 * check-output-excludes: movl[[:space:]]*\\$\\.L[0-9]*, %d[lx]
 * check-output-contains: ^store_i128_pos_u64:
 * check-output-contains: movl[[:space:]]*\\$0, g_i128+8
 * check-output-contains: ^store_neg_bi_mem:
 * check-output-contains: movb[[:space:]]*\\$-3, g_bi7
 * check-output-contains: movw[[:space:]]*\\$-1000, g_bi12
 * check-output-contains: movl[[:space:]]*\\$-100000, g_bi24
 * check-output-contains: ^cmp_neg_bi:
 * check-output-contains: cmpb[[:space:]]*\\$-3, %
 * check-output-contains: cmpw[[:space:]]*\\$-1000, %
 * check-output-contains: cmpl[[:space:]]*\\$-100000, %
 * check-output-contains: ^g128:
 * check-output-contains: \\.quad[[:space:]]*1$
 * check-output-contains: \\.quad[[:space:]]*0$
 * check-output-contains: movzxb[[:space:]]*(%esp), %eax
 * check-output-contains: movzxb[[:space:]]*16(%esp), %ecx
 * check-output-contains: ^store_short_str:
 * check-output-excludes: movw[[:space:]]*\\$\\.L
 * check-output-contains: ^inc_ll:
 * check-output-contains: ^deref_s5:
 * check-output-contains: ^self_stmt_ll:
 * check-output-contains: ^assign_ll_imm:
 * check-output-contains: ^store_cond_i128_neg:
 * check-output-contains: ^store_cond_bi48_neg:
 * check-output-contains: ^store_cond_bi128_neg:
 * check-output-contains: movsxb[[:space:]].*, %eax
 * check-output-contains: movzxb[[:space:]].*, %eax
 * check-output-contains: movsxw[[:space:]].*, %eax
 * check-output-contains: movzxw[[:space:]].*, %eax
 * check-output-contains: andl[[:space:]]*\\$-8, %ecx
 * check-output-pattern(6): movl[[:space:]]*\\$-1, %eax
 * check-output-contains: movl[[:space:]]*\\$255, %eax
 * check-output-contains: movl[[:space:]]*\\$4095, %eax
 * check-output-contains: movw[[:space:]]*%ax,
 * check-output-contains: movsxw[[:space:]]*(%esp), %eax[[:space:]]*# loop pre condition
 * check-output-contains: movsxb[[:space:]]*12(%esp), %eax[[:space:]]*# loop pre condition
 * check-output-contains: movsxb[[:space:]]*(%esp), %eax[[:space:]]*# loop pre condition
 * check-output-pattern(5): movsxb[[:space:]].*, %eax[[:space:]]*# loop pre condition
 * check-output-pattern(2): movsxb[[:space:]].*, %eax[[:space:]]*# loop post condition
 * check-output-contains: movsxb[[:space:]]*1(%esp), %eax[[:space:]]*# reload register
 * check-output-contains: movb[[:space:]].*, %dl
 * check-output-pattern(2): subl[[:space:]]*\\$12, %esp
 * check-output-pattern(10): movl[[:space:]]*\\$4294967295, [0-9][0-9]*(%esp)
 * check-output-excludes: movsxb[[:space:]].*, %dl
 * check-output-excludes: movl[[:space:]]*(%esp), %eax[[:space:]]*# loop pre condition
 * check-output-excludes: movl[[:space:]]*1(%esp), %eax[[:space:]]*# reload register
 * check-output-excludes: movl[[:space:]]*\\$1048575, %eax
 * check-output-excludes: mov[bw][[:space:]].*, %eax
 * check-output-excludes: mov[bw][[:space:]]*%e
 * check-output-excludes: movb[[:space:]]*%al, 8(%esp)[[:space:]]*# \\.\\.\\.\\. end copy
 * check-output-excludes: movq[[:space:]].*, %eax
 * check-output-excludes: movq[[:space:]]*%eax
 * check-output-excludes: movq[[:space:]]*\\$
 * check-error-start
backend/compile-i386-edge.c:55:27: warning: floating point support is not implemented
backend/compile-i386-edge.c:61:16: warning: floating point support is not implemented
backend/compile-i386-edge.c:81:38: warning: nested array initializer not implemented
 * check-error-end
 */
