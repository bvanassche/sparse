enum fwd : unsigned char;

struct box {
	enum fwd f;
	int pad;
};

static inline int inline_bcp_add(void)
{
	return 10 + __builtin_constant_p(((struct box){ .pad = 1 }).f);
}

static inline unsigned long inline_bos_add(struct box *p)
{
	return 1UL + __builtin_object_size(p, 0);
}

static inline int inline_bcp_not(void)
{
	return !__builtin_constant_p(((struct box){ .pad = 1 }).f);
}

static inline int inline_bos_cast(struct box *p)
{
	return (int)__builtin_object_size(p, 0);
}

static inline int inline_bos_bool(struct box *p)
{
	return (_Bool)__builtin_object_size(p, 0);
}

static inline int inline_stmt_wrap(void)
{
	return ({ 10 + __builtin_constant_p(((struct box){ .pad = 1 }).f); });
}

static inline int inline_uninline_add(void)
{
	return 10 + __builtin_constant_p(((struct box){ .pad = 1 }).f);
}

auto early_a = __builtin_constant_p(inline_bcp_add());
auto early_b = __builtin_constant_p(inline_bos_add((struct box *)0));
auto early_c = __builtin_constant_p(inline_bcp_not());
auto early_d = __builtin_constant_p(inline_bos_cast((struct box *)0));
auto early_e = __builtin_constant_p(inline_bos_bool((struct box *)0));
auto early_f = __builtin_constant_p(inline_stmt_wrap());
auto early_g = __builtin_constant_p(inline_uninline_add());

enum fwd : unsigned char {
	FWD_ZERO,
};

void *addr_uninline = &inline_uninline_add;

int call_bcp_add(void)
{
	return inline_bcp_add();
}

unsigned long call_bos_add(void)
{
	struct box b = { 0 };
	return inline_bos_add(&b);
}

int call_bcp_not(void)
{
	return inline_bcp_not();
}

int call_bos_cast(void)
{
	struct box b = { 0 };
	return inline_bos_cast(&b);
}

int call_bos_bool(void)
{
	struct box b = { 0 };
	return inline_bos_bool(&b);
}

int call_stmt_wrap(void)
{
	return inline_stmt_wrap();
}

/*
 * check-name: reexam-inline-builtins-nested
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: VOID
 * check-output-contains: ret\.32 *\$11
 * check-output-contains: ret\.64 *\$9
 * check-output-contains: ret\.32 *\$0
 * check-output-contains: ret\.32 *\$8
 * check-output-contains: ret\.32 *\$1
 */
