/*
 * Typedef redeclaration propagation must:
 * - Preserve deferred_f_modifiers (such as noreturn) on function-pointer
 *   typedef users.
 * - Preserve typeof_unqual qualifier and address-space stripping across
 *   redeclarations of the underlying typedef.
 * - Preserve reduced alignment through aligned(16) -> aligned(1) -> typeof().
 */
#define __bitwise __attribute__((bitwise))
#define __as1 __attribute__((address_space(1)))
typedef unsigned int __bitwise be32;

extern void (*fp_helper)(void);
typedef typeof(fp_helper) td_fp;
__attribute__((noreturn)) td_fp nr_fp;
typedef typeof(fp_helper) td_fp;

void test_noreturn(be32 b)
{
	switch (0) {
	case 0:
		nr_fp();
		(void)(b + 1);
	}
}

extern const int g_c;
typedef typeof(g_c) td_c;
typedef typeof_unqual(td_c) td_uc;
typeof_unqual(td_c) obj_uc;
_Static_assert(sizeof(td_uc) == sizeof(int) && sizeof(obj_uc) == sizeof(int),
	       "exam const");
typedef typeof(g_c) td_c;

void test_const(void)
{
	td_uc x = 0;
	x = 1;
	obj_uc = 1;
	(void)x;
}

typedef typeof(1) __as1 td_as;
typedef typeof_unqual(td_as) td_uas;
_Static_assert(sizeof(td_uas) == sizeof(int), "exam as");
typedef typeof(1) __as1 td_as;

void test_as(td_uas *p)
{
	int *q = p;
	(void)q;
}

typedef void (*f1)(void) __attribute__((aligned(16)));
typedef f1 __attribute__((aligned(1))) f2;
typedef typeof(f2) f3;
f3 y;
_Static_assert(sizeof(f3) == sizeof(void *), "exam f3");
typedef void (*f1)(void) __attribute__((aligned(16)));

void test_align(void)
{
	_Static_assert(_Alignof(f1) == 16, "f1");
	_Static_assert(_Alignof(f2) == 1, "f2");
	_Static_assert(_Alignof(f3) == 1, "f3");
	_Static_assert(_Alignof(y) == 1, "y");
}

/*
 * check-name: typedef-redecl-typeof-attrs
 * check-command: sparse -std=gnu23 -Wbitwise -Waddress-space -Wno-decl $file
 */
