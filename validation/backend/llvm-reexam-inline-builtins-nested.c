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

static inline int inline_uninline_add(void)
{
	return 10 + __builtin_constant_p(((struct box){ .pad = 1 }).f);
}

auto early_a = __builtin_constant_p(inline_bcp_add());
auto early_b = __builtin_constant_p(inline_bos_add((struct box *)0));
auto early_c = __builtin_constant_p(inline_bcp_not());
auto early_d = __builtin_constant_p(inline_uninline_add());

enum fwd : unsigned char {
	FWD_ZERO,
};

void *get_uninline(void)
{
	return (void *)&inline_uninline_add;
}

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

/*
 * check-name: llvm-reexam-inline-builtins-nested
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: undef
 * check-output-contains: ret i32 11
 * check-output-contains: ret i64 9
 * check-output-contains: ret i32 0
 */
