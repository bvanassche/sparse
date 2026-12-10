/*
 * Bare EXPR_SYMBOL in the evaluated AST represents the address of a symbol
 * (&sym, array decay, function decay), whereas variable access is wrapped in
 * EXPR_PREOP('*'). Ensure global symbols yield $sym and locals yield leal.
 */
struct s5 { char a[5]; };
extern struct s5 g_s5;
extern int g_arr[4];

struct s5 *addr_global(void)
{
	struct s5 *p = &g_s5;

	return p;
}

int read_global_arr(void)
{
	return g_arr[2];
}

int read_via_local_addr(void)
{
	int x = 123;
	int *p = &x;

	return *p;
}

extern int g_a, g_b;

int *mut_global_ptr_assign(void)
{
	int *p = &g_a;

	p = &g_b;
	return p;
}

int *mut_global_ptr_inc(void)
{
	int *p = &g_a;

	p++;
	return p;
}

int *addr_of_global_ptr(void)
{
	int *p = &g_a;
	int **pp = &p;

	return *pp;
}

int sel_narrow_global_addr(void)
{
	return ((short)(unsigned long)&g_a) ? 1 : 2;
}

short store_short_addr(void)
{
	short s = 0;

	s = (short)(unsigned long)&g_a;
	return s;
}

signed char store_char_addr(void)
{
	signed char c = 0;

	c = (signed char)(unsigned long)&g_a;
	return c;
}

int gx, gy;
int *gp = &gx;

void assign_gp(void)
{
	gp = &gy;
}

void inc_gp(void)
{
	gp++;
}

int cmp_rhs_bi8(unsigned _BitInt(8) a)
{
	return a == (unsigned _BitInt(8))(unsigned long)&g_a;
}

int cmp_rhs_bi16(unsigned _BitInt(16) a)
{
	return a == (unsigned _BitInt(16))(unsigned long)&g_a;
}

int cmp_lhs_bi8(unsigned _BitInt(8) a)
{
	return (unsigned _BitInt(8))(unsigned long)&g_a == a;
}

int cmp_lhs_bi16(unsigned _BitInt(16) a)
{
	return (unsigned _BitInt(16))(unsigned long)&g_a == a;
}

int cache_ptr_addr(int c)
{
	int *p = c ? &gx : &gy;

	p = &gy;
	return p == &gy;
}

/*
 * check-name: compile-i386-addressof
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^addr_global:
 * check-output-contains: ^read_global_arr:
 * check-output-contains: ^read_via_local_addr:
 * check-output-contains: \\$g_s5
 * check-output-contains: \\$g_arr
 * check-output-contains: ^mut_global_ptr_assign:
 * check-output-contains: ^mut_global_ptr_inc:
 * check-output-contains: ^addr_of_global_ptr:
 * check-output-contains: ^sel_narrow_global_addr:
 * check-output-pattern(2): leal[[:space:]].*, %eax
 * check-output-contains: ^store_short_addr:
 * check-output-contains: ^store_char_addr:
 * check-output-contains: ^assign_gp:
 * check-output-contains: ^inc_gp:
 * check-output-contains: ^cmp_rhs_bi8:
 * check-output-contains: ^cmp_rhs_bi16:
 * check-output-contains: ^cmp_lhs_bi8:
 * check-output-contains: ^cmp_lhs_bi16:
 * check-output-contains: ^cache_ptr_addr:
 * check-output-excludes: already have register %edx
 * check-output-excludes: movw[[:space:]]*\\$g_a
 * check-output-excludes: movb[[:space:]]*\\$g_a
 * check-output-excludes: cmp[bw][[:space:]]*\\$g_a
 * check-output-excludes: movl[[:space:]]*\\$g_a, %d[lx]
 * check-output-excludes: mov[bwlq][[:space:]].*, \\$g
 * check-output-excludes: inc[bwlq][[:space:]]*\\$g
 * check-output-excludes: mov[sz]x[bw][[:space:]]*\\$g_
 */
