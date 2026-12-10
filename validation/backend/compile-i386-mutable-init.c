/*
 * Constant-initialized local variables that are subsequently assigned,
 * incremented, or have their address taken must be backed by a stack slot
 * rather than bound directly to a STOR_VALUE immediate.
 */
extern int g_flag;

int inc_init_local(void)
{
	int c = 0;

	do {
		c = c + 1;
		if (c > 3)
			break;
	} while (g_flag);
	return c;
}

int postinc_init_local(void)
{
	int x = 1;

	x++;
	return x;
}

int assign_init_local(int v)
{
	int r = 0;

	if (v)
		r = 2;
	return r;
}

int g_alias_v = 10;

int alias_param(int a)
{
	int b = a;

	b = 99;
	return a;
}

int alias_src_mod(int a)
{
	int b = a;

	a = 99;
	return b;
}

int alias_global(void)
{
	int b = g_alias_v;

	b = 99;
	return g_alias_v;
}

extern void sink_str(const char *s);

void local_str_arr_long(void)
{
	static char larr[] = "local_arr";

	sink_str(larr);
}

int local_str_arr_short(void)
{
	char arr[] = "hi";

	return arr[0];
}

int alias_cast(int x)
{
	int a = x + 1;
	unsigned int b = a;
	b = 99;
	return (int)b * 1000 + a;
}

int alias_preinc(int x)
{
	int a = x + 1;
	int b = ++a;
	b = 99;
	return a;
}

int alias_assign(int x)
{
	int a = x + 1;
	int c;
	int b = (c = a);
	b = 99;
	return a;
}

int narrow_local_bi8(unsigned _BitInt(8) a)
{
	unsigned _BitInt(8) c = (unsigned _BitInt(8))(a + 1);
	return c == (unsigned _BitInt(8))1;
}

int div_local_bi8(unsigned _BitInt(8) b)
{
	unsigned _BitInt(8) c = (unsigned _BitInt(8))(b + 1);
	return (int)((unsigned _BitInt(8))10 / c);
}

int alias_self_init(void)
{
	int r = 0;
	int a = ({ a = 10; unsigned int b = (unsigned int)a; a = 20; r = (int)b; a; });
	return r + a;
}

/*
 * check-name: compile-i386-mutable-init
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^inc_init_local:
 * check-output-contains: ^postinc_init_local:
 * check-output-contains: ^assign_init_local:
 * check-output-contains: ^alias_param:
 * check-output-contains: ^alias_src_mod:
 * check-output-contains: ^alias_global:
 * check-output-contains: ^alias_cast:
 * check-output-contains: ^alias_preinc:
 * check-output-contains: ^alias_assign:
 * check-output-contains: ^narrow_local_bi8:
 * check-output-contains: ^div_local_bi8:
 * check-output-contains: ^alias_self_init:
 * check-output-pattern(3): subl[[:space:]]*\\$16, %esp
 * check-output-excludes: movl[[:space:]]*\\$99, g_alias_v
 * check-output-pattern(2): movl[[:space:]]*\\$99, (%esp)
 * check-output-pattern(2): movl[[:space:]]*\\$99, 4(%esp)
 * check-output-pattern(2): movl[[:space:]]*\\$99, 8(%esp)
 * check-output-contains: movb[[:space:]]*4(%esp), %dl
 * check-output-contains: movzxb[[:space:]]*4(%esp), %ecx
 * check-output-contains: ^local_str_arr_long:
 * check-output-contains: ^local_str_arr_short:
 * check-output-excludes: mov[bwlq][[:space:]].*, \\$
 * check-output-excludes: movl[[:space:]].*, %[abcd]l
 * check-output-excludes: movq
 * check-output-excludes: inc[bwlq][[:space:]]*\\$
 */
