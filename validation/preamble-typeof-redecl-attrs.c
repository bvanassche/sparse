/*
 * Redeclared preamble typeof() typedefs must not be eagerly resolved at parse
 * time via a stack-local temporary in declaration_specifiers(): they must
 * preserve const, noderef, and aligned(16) AND defer _Generic evaluation until
 * after later TU declarations such as enum __bitwise E.
 */
extern eg_t gx;
enum __attribute__((bitwise)) E : unsigned char;

_Static_assert(sizeof(gx) == sizeof(long),
	       "eg_t must defer _Generic until after enum __bitwise E");

void test_attrs(t_nd2 *p)
{
	t_nd2 v = (enum E)0;
	_Static_assert(_Alignof(v) == 16, "aligned(16) must be preserved");
	v = (enum E)0;
	(void)*p;
}

/*
 * check-name: preamble-typeof-redecl-attrs
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-typeof-redecl-attrs.inc $file
 *
 * check-error-start
preamble-typeof-redecl-attrs.c:17:9: error: assignment to const expression
preamble-typeof-redecl-attrs.c:18:16: warning: dereference of noderef expression
 * check-error-end
 */
