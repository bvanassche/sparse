/*
 * clone_probe_expr_replay() must still clone nested non-static compound
 * literals and GNU union casts so inline copies and static compound-literal
 * replays never alias an already-evaluated inner symbol.
 */
struct Val {
	int a;
	int b;
};

struct Wrap {
	struct Val v;
};

struct PtrWrap {
	int *p;
};

struct ValPtrWrap {
	struct Val *vp;
};

union U {
	int a;
	unsigned int u;
};

struct Box {
	int pad;
	int val;
};

static inline int fn_nested_cl(int x)
{
	auto r = (struct Wrap){ .v = (struct Val){ .b = x } };
	enum { E = sizeof(r) };
	return r.v.b + (E - E);
}

static inline int fn_unsized_arr(int x)
{
	auto r = (struct PtrWrap){ .p = (int[]){ x, x + 1 } };
	enum { E = sizeof(r) };
	return r.p[1] + (E - E);
}

static inline int fn_addr_cl(int x)
{
	auto r = (struct ValPtrWrap){ .vp = &(struct Val){ .b = x } };
	enum { E = sizeof(r) };
	return r.vp->b + (E - E);
}

static inline int fn_union_cast(int x)
{
	auto r = (struct Val){ .b = ((union U)x).a };
	enum { E = sizeof(r) };
	return r.b + (E - E);
}

static inline const struct Box *get_box(void)
{
	return &(static const struct Box){
		.pad = 1,
		.val = ((constexpr struct Val){ .b = 42 }).b,
	};
}

_Static_assert(__builtin_constant_p(get_box()) == 0, "probe");

int test_nested(int x)
{
	return fn_nested_cl(x);
}

int test_arr(int x)
{
	return fn_unsized_arr(x);
}

int test_addr(int x)
{
	return fn_addr_cl(x);
}

int test_union(int x)
{
	return fn_union_cast(x);
}

int test_box(void)
{
	return get_box()->val;
}

/*
 * check-name: llvm-replay-nested-cl-union
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @\\.anon = private constant %struct\\.Box { i32 1, i32 42 }
 * check-output-excludes: { i32 1, i32 0 }
 * check-output-excludes: ret i32 0$
 */
