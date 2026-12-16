/*
 * Function typedefs carrying deferred_f_fallback_mods must propagate function
 * attributes to functions, function pointers, struct members, and typeof()
 * users declared from the typedef.
 */
int x;
typedef typeof(x) *__attribute__((noreturn)) *fn_t(void);

extern fn_t f, *fp;
extern typeof(x) *__attribute__((noreturn)) *g(void);

struct Holder {
	fn_t *m_fp;
};

static_assert(__builtin_has_attribute(g, noreturn), "g noreturn");
static_assert(__builtin_has_attribute(f, noreturn), "f noreturn");
static_assert(__builtin_has_attribute(fp, noreturn), "fp noreturn");
static_assert(__builtin_has_attribute(fn_t, noreturn), "fn_t noreturn");
static_assert(__builtin_has_attribute(typeof(fn_t), noreturn), "typeof(fn_t) noreturn");
static_assert(__builtin_has_attribute(fn_t *, noreturn), "fn_t * noreturn");
static_assert(__builtin_has_attribute(((struct Holder *)0)->m_fp, noreturn), "m_fp noreturn");

int call_f(void)
{
	f();
}

int call_fp(void)
{
	fp();
}

/*
 * check-name: function-attribute-typedef-deferred-fallback
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 * check-output-ignore
 * check-output-pattern(2): unreachable
 */
