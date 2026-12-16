cb_t *p0;

enum __attribute__((aligned(16))) G : unsigned char;

void f0(long long *x)
{
	p0(x);
}

/*
 * check-name: preamble-typedef-visible-typeof
 * check-command: sparse -std=gnu17 -Wno-decl -include preamble-typedef-visible-typeof.inc $file
 */
