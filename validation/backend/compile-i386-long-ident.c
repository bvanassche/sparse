/*
 * Verify that compile-i386 does not truncate long identifiers in instruction
 * operands and in .local/.comm directives.
 */

#define CAT_(a, b)	a ## b
#define CAT(a, b)	CAT_(a, b)
#define D2(x)		CAT(x, x)
#define D4(x)		D2(D2(x))
#define D16(x)		D4(D4(x))
#define D32(x)		D2(D16(x))
#define LONG(x)		CAT(CAT(long_, D32(abcdefghi)), x)

int LONG(_g_end);
static int LONG(_s_end);

int get_g(void)
{
	return LONG(_g_end);
}

void set_g(int x)
{
	LONG(_g_end) = x;
}

int get_s(void)
{
	return LONG(_s_end);
}

int *addr_g(void)
{
	return &LONG(_g_end) + 1;
}

/*
 * check-name: compile-i386-long-ident
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: movl[[:space:]]*long_[a-i]*_g_end, %eax
 * check-output-contains: movl[[:space:]]*%eax, long_[a-i]*_g_end
 * check-output-contains: movl[[:space:]]*long_[a-i]*_s_end, %eax
 * check-output-contains: movl[[:space:]]*\\$long_[a-i]*_g_end, %eax
 * check-output-contains: \\.local[[:space:]]*long_[a-i]*_s_end$
 * check-output-contains: \\.comm[[:space:]]*long_[a-i]*_s_end,4,4$
 * check-output-contains: \\.comm[[:space:]]*long_[a-i]*_g_end,4,4$
 */
