#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

struct Rec {
	int a[(typeof((struct Rec){0}.a[0]))1];
};
typedef typeof((struct Rec){0}.a) bad_cyc_t;

void test_probe(int x)
{
	typedef unsigned int __bitwise loc_be_t;
	loc_be_t a = 0;
	char buf[8];

	(void)__builtin_object_size(((__force loc_be_t)x && x) ? buf : buf + 1, 0);
	(void)a;
}

/*
 * check-name: bitwise-probe-cycle-and-restrict
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
