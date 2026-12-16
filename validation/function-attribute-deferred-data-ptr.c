/*
 * resolve_deferred_f_fallback() must not attach function attributes such as
 * noreturn to non-function data pointers, pointers to function pointers, or
 * functions returning such typedefs.
 */
int x;
void (*fn)(void);

typeof(x) *__attribute__((noreturn)) *p = nullptr;
typeof(x) *__attribute__((noreturn)) (*p1) = nullptr;
typeof(fn) *__attribute__((noreturn)) *pfn = nullptr;
typeof(x) *__attribute__((noreturn)) (*fp)(void) = nullptr;

typedef typeof(x) *__attribute__((noreturn)) *dp_typeof_t;
typedef typeof(fn) *__attribute__((noreturn)) *pfn_typeof_t;
typedef typeof(x) *__attribute__((noreturn)) (*fp_typeof_t)(void);

extern typeof(x) *__attribute__((noreturn)) *g_nr(void);
extern dp_typeof_t g_dp(void);
extern pfn_typeof_t g_pfn(void);
extern fp_typeof_t g_ret_fp(void);

static_assert(!__builtin_has_attribute(p, noreturn), "p");
static_assert(!__builtin_has_attribute(p1, noreturn), "p1");
static_assert(!__builtin_has_attribute(pfn, noreturn), "pfn");
static_assert(__builtin_has_attribute(fp, noreturn), "fp");
static_assert(__builtin_has_attribute(g_nr, noreturn), "g_nr");
static_assert(!__builtin_has_attribute(g_dp, noreturn), "g_dp");
static_assert(!__builtin_has_attribute(g_pfn, noreturn), "g_pfn");
static_assert(!__builtin_has_attribute(g_ret_fp, noreturn), "g_ret_fp");
static_assert(__builtin_has_attribute(fp_typeof_t, noreturn), "fp_typeof_t");

int call_g_nr(void)
{
	g_nr();
}

int call_g_dp(void)
{
	dp_typeof_t q = g_dp();

	return q != nullptr;
}

int call_g_ret_fp(void)
{
	fp_typeof_t q = g_ret_fp();

	return q != nullptr;
}

/*
 * check-name: function-attribute-deferred-data-ptr
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 * check-output-ignore
 * check-output-pattern(1): unreachable
 * check-output-pattern(2): ret\.32
 */
