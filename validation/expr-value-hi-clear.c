struct Empty {};

static struct Empty empty;
static char c;
extern int nonconst;

static int init_null_ptr_tern = ((void *)0 ? nonconst : 2);
static int init_nullptr_cmp = ((nullptr != nullptr) ? nonconst : 2);
static int init_nullptr_vs_null = ((nullptr != (void *)0) ? nonconst : 2);
static int init_null_vs_nullptr = (((void *)0 != nullptr) ? nonconst : 2);
_Static_assert((sizeof(empty) ? 1 : 2) == 2, "sizeof empty");
_Static_assert((__builtin_bswap32(0) ? 1 : 2) == 2, "bswap32 0");
_Static_assert((__builtin_has_attribute(c, packed) ? 1 : 2) == 2, "has_attr 0");

constexpr bool b_sz = sizeof(c);
constexpr bool b_al = _Alignof(c);
constexpr bool b_empty = sizeof(empty);

int test_null_ptr_tern(void)
{
	return (void *)0 ? 101 : 102;
}

int test_nullptr_cmp(void)
{
	return (nullptr != nullptr) ? 103 : 104;
}

int test_nullptr_vs_null(void)
{
	return (nullptr != (void *)0) ? 105 : 106;
}

int test_null_vs_nullptr(void)
{
	return ((void *)0 != nullptr) ? 107 : 108;
}

int test_null_cmp(void)
{
	return ((void *)0 != (void *)0) ? 11 : 22;
}

int test_null_bool(void)
{
	return (__attribute__((force)) _Bool)(void *)0 ? 33 : 44;
}

int test_constexpr_bools(void)
{
	return b_sz + b_al + b_empty;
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
 * check-output-contains: ret\\.32 *\\$102
 * check-output-contains: ret\\.32 *\\$104
 * check-output-contains: ret\\.32 *\\$106
 * check-output-contains: ret\\.32 *\\$108
 * check-output-contains: ret\\.32 *\\$22
 * check-output-contains: ret\\.32 *\\$44
 * check-output-contains: ret\\.32 *\\$2$
 * check-output-contains: ret\\.32 *\\$66
 * check-output-contains: ret\\.32 *\\$88
 * check-output-excludes: \\$101
 * check-output-excludes: \\$103
 * check-output-excludes: \\$105
 * check-output-excludes: \\$107
 * check-output-excludes: \\$11
 * check-output-excludes: \\$33
 * check-output-excludes: \\$55
 * check-output-excludes: \\$77
 */
