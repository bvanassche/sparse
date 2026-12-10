/*
 * args_unevaluated() and args_object_size() must inspect pre-evaluation raw
 * arguments (including EXPR_SIZEOF, EXPR_ALIGNOF, EXPR_OFFSETOF,
 * EXPR_STATEMENT, and EXPR_GENERIC) so raw_args is retained when expressions
 * fold to EXPR_VALUE during initial evaluation.
 */
enum e1 : unsigned char;
struct box1 { char pad; enum e1 e; };
extern int rt_var;

static inline __SIZE_TYPE__ inl_bos_sizeof(void)
{
	char buf[64];
	auto r = __builtin_object_size(buf + sizeof(struct box1), 0);
	_Static_assert(sizeof(r) > 0, "r1");
	return r;
}

static inline int inl_bcp_sizeof(void)
{
	auto r = __builtin_constant_p(sizeof(struct box1) == 32 ? 1 : rt_var);
	_Static_assert(sizeof(r) > 0, "r2");
	return r;
}

static inline int inl_bcp_stmt(void)
{
	auto r = __builtin_constant_p(({
		__builtin_offsetof(struct box1, e) == 16 ? 1 : rt_var;
	}));
	_Static_assert(sizeof(r) > 0, "r3");
	return r;
}

static inline int inl_bcp_stmt_local(void)
{
	auto r = __builtin_constant_p(({
		int local_x = (int)__builtin_offsetof(struct box1, e);
		local_x == 16 ? 1 : rt_var;
	}));
	_Static_assert(sizeof(r) > 0, "r3b");
	return r;
}

enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));

__SIZE_TYPE__ call_inl_bos_sizeof(void)
{
	return inl_bos_sizeof();
}

int call_inl_bcp_sizeof(void)
{
	return inl_bcp_sizeof();
}

int call_inl_bcp_stmt(void)
{
	return inl_bcp_stmt();
}

int call_inl_bcp_stmt_local(void)
{
	return inl_bcp_stmt_local();
}

__SIZE_TYPE__ direct_bos_sizeof(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	char buf[64];
	auto r = __builtin_object_size(buf + sizeof(struct box2), 0);
	_Static_assert(sizeof(r) > 0, "r4");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	return r;
}

__SIZE_TYPE__ direct_bos_offsetof(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	char buf[64];
	auto r = __builtin_object_size(buf + __builtin_offsetof(struct box3, e), 0);
	_Static_assert(sizeof(r) > 0, "r5");
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	return r;
}

/*
 * check-name: reexam-builtin-sizeof-raw
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.[0-9]* *\\$32$
 * check-output-contains: ret\\.[0-9]* *\\$48$
 * check-output-pattern(2): ret\\.32 *\\$1$
 * check-output-excludes: \\$62$
 * check-output-excludes: \\$63$
 */
