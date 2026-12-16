struct Inner {
	int m;
	const int cm;
	int arr[2];
	int __attribute__((noderef)) *pm;
};

struct Outer {
	struct Inner in;
	int m;
};

#ifdef __CHECKER__
static struct Inner __attribute__((noderef)) *p_nd;
static struct Inner __attribute__((address_space(1))) *p_as;
static struct Inner __attribute__((nocast)) *p_nc;
static const struct Inner *p_const;
static struct Inner *p_plain;
static struct Outer __attribute__((noderef)) *op_nd;

_Static_assert(__builtin_has_attribute(p_nd->m, noderef), "arrow noderef");
_Static_assert(__builtin_has_attribute((*p_nd).m, noderef), "deref dot noderef");
_Static_assert(__builtin_has_attribute(p_nd[0].m, noderef), "subscript dot noderef");
_Static_assert(__builtin_has_attribute((p_nd->m), noderef), "parens arrow noderef");
_Static_assert(__builtin_has_attribute(op_nd->in.m, noderef), "nested noderef");
_Static_assert(__builtin_has_attribute(p_nd->arr[0], noderef), "arr elem noderef");
_Static_assert(__builtin_has_attribute(p_as->m, address_space), "arrow address_space");
_Static_assert(__builtin_has_attribute(p_nc->m, nocast), "arrow nocast");

_Static_assert(!__builtin_has_attribute(p_plain->pm, noderef), "ptr member not noderef");
_Static_assert(!__builtin_has_attribute(p_const->m, const), "const struct member not const");
_Static_assert(__builtin_has_attribute(p_const->cm, const), "const field is const");
#endif

int check_deref_attrs(void)
{
#ifdef __CHECKER__
	return __builtin_has_attribute(p_nd->m, noderef) +
	       __builtin_has_attribute(p_as->m, address_space) +
	       __builtin_has_attribute(p_nc->m, nocast);
#else
	return 3;
#endif
}

/*
 * check-name: builtin-has-attribute-deref
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$3
 */
