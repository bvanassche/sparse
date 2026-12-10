/*
 * Bitfields accessed through an lvalue (p->f or s.f) must be extracted on
 * loads, and stores, compound assignments and increments must only modify
 * the bits of the field and preserve the neighbouring fields.
 */
struct S {
	unsigned a : 3;
	signed b : 7;
	unsigned long long c : 40;
};

int get_b(struct S *p)
{
	return p->b;
}

unsigned long long get_c(struct S *p)
{
	return p->c;
}

void set_b(struct S *p, int v)
{
	p->b = v;
}

void add_c(struct S *p, unsigned long long v)
{
	p->c += v;
}

int inc_a(struct S *p)
{
	return p->a++;
}

int local_b(struct S *p)
{
	struct S s = *p;

	s.b = 5;
	*p = s;
	return s.b;
}

/*
 * check-name: compile-i386-bitfield-lvalue
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^get_b:
 * check-output-contains: ^get_c:
 * check-output-contains: ^set_b:
 * check-output-contains: ^add_c:
 * check-output-contains: ^inc_a:
 * check-output-contains: ^local_b:
 * check-output-contains: shll[[:space:]]*\\$22,
 * check-output-contains: sarl[[:space:]]*\\$25,
 * check-output-contains: shrdl[[:space:]]*\\$2, %edx, %eax
 * check-output-pattern(2): andl[[:space:]]*\\$1016, %eax
 * check-output-pattern(2): andl[[:space:]]*\\$-1017, %ecx
 * check-output-contains: shldl[[:space:]]*\\$10, %edx, %eax
 * check-output-contains: andl[[:space:]]*\\$-8, %ecx
 */
