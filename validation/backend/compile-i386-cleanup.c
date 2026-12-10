extern int g;
extern short gshort;
extern signed char gchar;
extern unsigned char guchar;
int gi = 7;
static int gs;
const char *gstr = "global_hi";
extern void sink(const char *s);

static inline char *inlined_static(void)
{
	static char *sp = (char *)&sp + 1;

	return sp;
}

int f1(int a)
{
	const char *s = "hello";
	static const char *ls = "local_str";
	static char larr[] = "local_arr";
	static int lx = 42;
	int x = g ? 1 : 2;
	int y;
	short sh;
	signed char ch;
	unsigned char uch;
	int self = self + 1;

	y = g;
	sh = gshort;
	ch = gchar;
	uch = guchar;
	sink(s);
	sink(s);
	sink(gstr);
	sink(ls);
	sink(larr);
	sink(inlined_static());
	return x + y + sh + ch + uch + lx + self + gi + gs + a;
}

int f2(int b)
{
	extern int g;
	int c = g ? 3 : 4;
	int d = 1;

	sink(gstr);
	sink(inlined_static());
	return b + c + d + d;
}

void f_str_align(void)
{
	sink("0123456789abcdef0123456789abcdef");
}

int f_narrow_use(void)
{
	short a;
	signed char b;
	unsigned char u;

	a = gshort;
	b = gchar;
	u = guchar;
	return a + b + u;
}

extern int inc_cnt(void);

void *f_self_addr(void)
{
	void *p = inc_cnt() ? (void *)&p : (void *)0;
	return p;
}

static inline int inlined_static_val(void)
{
	static int s = 42;
	return s;
}

static inline void inlined_static_inc(int *out)
{
	static int cnt;
	cnt = cnt + 1;
	*out = cnt;
}

extern void sink_int(int x);

int f_inline_static_twice(int *a, int *b)
{
	inlined_static_inc(a);
	inlined_static_inc(b);
	sink_int(inlined_static_val());
	return inlined_static_val();
}

static inline void inlined_static_cond_inc(int *out)
{
	static int cnt_cond = 10;
	cnt_cond = cnt_cond + 1;
	*out = cnt_cond;
}

void f_inline_static_cond(int c, int *a, int *b)
{
	if (c)
		inlined_static_cond_inc(a);
	inlined_static_cond_inc(b);
}

enum test_enum { TE_A = 1, TE_B = 42 };
enum test_enum g_enum_init = TE_B;
enum test_enum g_enum_bss;
typedef unsigned int __attribute__((bitwise)) test_u32_t;
test_u32_t g_bw_init = (__attribute__((force)) test_u32_t)0x1234;
test_u32_t g_bw_bss;

int f_enum_bitwise(void)
{
	return (int)g_enum_init + (int)g_enum_bss +
	       (int)(__attribute__((force)) unsigned int)g_bw_init +
	       (int)(__attribute__((force)) unsigned int)g_bw_bss;
}

/*
 * check-name: compile-i386-cleanup
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^f1:
 * check-output-contains: ^f2:
 * check-output-contains: ^f_str_align:
 * check-output-contains: ^f_self_addr:
 * check-output-contains: ^f_inline_static_twice:
 * check-output-contains: ^f_inline_static_cond:
 * check-output-contains: \\.long[[:space:]]*10
 * check-output-contains: \\.long[[:space:]]*42
 * check-output-contains: ^f_enum_bitwise:
 * check-output-contains: ^g_enum_init:
 * check-output-contains: \\.comm[[:space:]]*g_enum_bss,4,4
 * check-output-contains: ^g_bw_init:
 * check-output-contains: \\.comm[[:space:]]*g_bw_bss,4,4
 * check-output-pattern(1): call[[:space:]]*inc_cnt
 * check-output-contains: \\.string[[:space:]]*"hello"
 * check-output-contains: \\.string[[:space:]]*"global_hi"
 * check-output-contains: \\.string[[:space:]]*"local_str"
 * check-output-contains: \\.string[[:space:]]*"local_arr"
 * check-output-contains: \\.string[[:space:]]*"0123456789abcdef0123456789abcdef"
 * check-output-contains: movsxw[[:space:]]*gshort, %eax
 * check-output-contains: movw[[:space:]]*%ax,
 * check-output-contains: movsxb[[:space:]]*gchar, %eax
 * check-output-contains: movzxb[[:space:]]*guchar, %eax
 * check-output-contains: movb[[:space:]]*%al,
 * check-output-contains: pushl[[:space:]]*\\$\\.L
 * check-output-contains: call[[:space:]]*sink
 * check-output-contains: movl[[:space:]]*g,
 * check-output-excludes: movl[[:space:]]*\\$42, \\$42
 * check-output-excludes: movw[[:space:]]*%eax
 * check-output-excludes: movb[[:space:]]*%eax
 * check-output-excludes: subl[[:space:]]*\\$37, %esp
 * check-output-excludes: <noident>
 */
