/*
 * __builtin_offsetof() must examine its target type in an unevaluated context
 * so VLA member bounds do not prematurely freeze aggregate layouts, while
 * runtime array index expressions in offsetof still evaluate normally.
 */
struct S_arr { char a[16]; };
int take_ptr_idx(void *);

int test_offsetof_vla_member(int n)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	enum { R = __builtin_offsetof(
		struct { int x; char a[n + ((struct box1){ .pad = 1, .e = (enum e1)2 }).e]; },
		x) };
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box1) == 16 && sizeof(struct box1) == 32, "vla_member_unfrozen");
	return R;
}

int test_offsetof_named_vla_member(int n)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	struct s2 { int x; char a[n + ((struct box2){ .pad = 1, .e = (enum e2)2 }).e]; };
	enum { R = __builtin_offsetof(struct s2, x) };
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 16 && sizeof(struct box2) == 32, "named_vla_unfrozen");
	return R;
}

int test_offsetof_vla_arr_idx(int n)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	enum { R = __builtin_offsetof(
		struct { char a[n + ((struct box3){ .pad = 1, .e = (enum e3)2 }).e]; },
		a[0]) };
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box3) == 16 && sizeof(struct box3) == 32, "vla_arr_idx_unfrozen");
	return R;
}

/* Positive controls: runtime index expressions still evaluate and freeze. */
int test_offsetof_dyn_idx_freeze(int n)
{
	enum e4 : unsigned char;
	struct box4 { char pad; enum e4 e; };
	auto r = __builtin_offsetof(struct S_arr,
				    a[n + take_ptr_idx(&((struct box4){ .pad = 1, .e = (enum e4)2 }))]);
	_Static_assert(sizeof(r) > 0, "r4");
	enum e4 : unsigned char { E4 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box4) == 1 && sizeof(struct box4) == 2, "dyn_idx_frozen");
	return (int)r;
}

int test_offsetof_dyn_idx_stmt(int n)
{
	enum e5 : unsigned char;
	struct box5 { char pad; enum e5 e; };
	int r = (int)__builtin_offsetof(struct S_arr, a[({
		auto x = (struct box5){ .pad = 1, .e = (enum e5)2 };
		enum { N = sizeof(x) };
		(void)N;
		n + x.e;
	})]);
	enum e5 : unsigned char { E5 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box5) == 1 && sizeof(struct box5) == 2, "dyn_idx_stmt_frozen");
	return r;
}

/*
 * check-name: reexam-init-freeze-uneval-offsetof
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 */
