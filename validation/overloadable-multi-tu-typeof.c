/* C25: TU 1 shadows -include declarations with overloadable functions */
extern double mt_plain_f(double x) __attribute__((overloadable));
extern double mt_pos_f(double x) __attribute__((overloadable));

static void test_tu1(void)
{
	_Static_assert(_Generic(mt_plain_f(1), int: 1, default: 0), "tu1 int");
	_Static_assert(_Generic(mt_plain_f(1.0), double: 1, default: 0), "tu1 double");
}

/*
 * check-name: overloadable-multi-tu-typeof
 * check-command: sparse -std=c23 -Wno-decl -include ./overloadable-multi-tu-typeof.h $file ./overloadable-multi-tu-typeof-b.c
 */
