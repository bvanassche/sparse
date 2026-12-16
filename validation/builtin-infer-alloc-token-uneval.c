extern int unreferenced_ext_fn(void);

static inline int helper_calls_ext(void)
{
	return unreferenced_ext_fn();
}

static inline int rec_infer(int x)
{
	return x ? 1 : rec_infer(0);
}

enum e : unsigned char;

struct box {
	char pad;
	enum e v;
};

auto fs_a = __builtin_infer_alloc_token(((struct box){ .pad = 1 }));

__SIZE_TYPE__ test_infer_freeze(void)
{
	auto a = __builtin_infer_alloc_token(((struct box){ .pad = 1 }));
	auto b = __builtin_infer_alloc_token(helper_calls_ext());
	auto c = __builtin_infer_alloc_token(rec_infer(1));

	_Static_assert(sizeof(a) > 0 && sizeof(b) > 0 && sizeof(c) > 0, "sizes");
	return a + b + c;
}

__SIZE_TYPE__ test_bos_with_infer(char *p)
{
	enum e2 : unsigned char;
	struct box2 {
		char pad;
		enum e2 v;
	};
	auto r = __builtin_object_size(p + __builtin_infer_alloc_token(((struct box2){ .pad = 1 })), 0);

	_Static_assert(sizeof(r) > 0, "r");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 16 && sizeof(struct box2) == 32, "box2");
	return r;
}

enum e : unsigned char {
	E0 = 1,
} __attribute__((aligned(16)));

_Static_assert(_Alignof(struct box) == 16 && sizeof(struct box) == 32, "box");

/*
 * check-name: builtin-infer-alloc-token-uneval
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: helper_calls_ext
 * check-output-excludes: unreferenced_ext_fn
 * check-output-excludes: rec_infer
 */
