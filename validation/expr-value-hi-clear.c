struct Empty {};
struct Outer {
	struct {
		int a;
		int b;
	} s[2];
};

static char c;
extern int nonconst;

_Static_assert(((void *)0 ? 1 : 2) == 2, "null ptr ternary");
_Static_assert(((nullptr != nullptr) ? 1 : 2) == 2, "nullptr cmp");
_Static_assert(((nullptr != (void *)0) ? 1 : 2) == 2, "nullptr vs null");
_Static_assert((((void *)0 != nullptr) ? 1 : 2) == 2, "null vs nullptr");
_Static_assert((sizeof(struct Empty) ? 1 : 2) == 2, "sizeof empty");
_Static_assert((__builtin_bswap32(0) ? 1 : 2) == 2, "bswap32 0");
_Static_assert((__builtin_offsetof(struct Outer, s[0].a) ? 1 : 2) == 2, "offsetof 0");
_Static_assert((__builtin_has_attribute(c, packed) ? 1 : 2) == 2, "has_attr 0");

constexpr bool b_sz = sizeof(c);
constexpr bool b_al = _Alignof(c);
constexpr bool b_off = __builtin_offsetof(struct Outer, s[0].a);

int test_null_cmp(void)
{
	return ((void *)0 != (void *)0) ? 11 : 22;
}

int test_null_bool(void)
{
	return (_Bool)(void *)0 ? 33 : 44;
}

int test_constexpr_bools(void)
{
	return b_sz + b_al + b_off;
}

int test_constant_p(void)
{
	return __builtin_constant_p(nonconst) ? 55 : 66;
}

int test_strlen(void)
{
	return __builtin_strlen("") ? 77 : 88;
}

/*
 * check-name: expr-value-hi-clear
 * check-command: test-linearize -std=c23 -Wno-decl $file
 * check-output-ignore
 * check-output-contains: ret\.32 *\$22
 * check-output-contains: ret\.32 *\$44
 * check-output-contains: ret\.32 *\$2$
 * check-output-contains: ret\.32 *\$66
 * check-output-contains: ret\.32 *\$88
 * check-output-excludes: \$11
 * check-output-excludes: \$33
 * check-output-excludes: \$55
 * check-output-excludes: \$77
 */
