/*
 * Verify a shared C23 static compound literal inside an inline function is
 * re-examined and re-evaluated after an earlier unevaluated probe when a
 * referenced C23 fixed-type enum later gains __attribute__((aligned(16))).
 */

/* Case 1: one unevaluated probe before enum redefinition, then two live calls */
enum e1 : unsigned char;
struct box1 {
	unsigned char pad;
	enum e1 e;
};

static inline struct box1 *get_box1(void)
{
	return &(static struct box1){ .pad = 1, .e = (enum e1)2 };
}

_Static_assert(__builtin_constant_p(get_box1()) == 0, "c1 probe");

enum e1 : unsigned char { E1_0 = 0, E1_2 = 2 } __attribute__((aligned(16)));

int c1_live1(void)
{
	return get_box1()->e;
}

int c1_live2(void)
{
	return get_box1()->e;
}

int c1_same(void)
{
	return get_box1() == get_box1();
}

/* Case 2: two unevaluated probes separated by enum redefinition, then live calls */
enum e2 : unsigned char;
struct box2 {
	unsigned char pad;
	enum e2 e;
};

static inline struct box2 *get_box2(void)
{
	return &(static struct box2){ .pad = 1, .e = (enum e2)2 };
}

_Static_assert(__builtin_constant_p(get_box2()) == 0, "c2 probe1");
_Static_assert(sizeof(*get_box2()) == 2, "c2 size before");
_Static_assert(_Alignof(*get_box2()) == 1, "c2 align before");

enum e2 : unsigned char { E2_0 = 0, E2_2 = 2 } __attribute__((aligned(16)));

_Static_assert(sizeof(*get_box2()) == 32, "c2 size after");
_Static_assert(_Alignof(*get_box2()) == 16, "c2 align after");

int c2_live1(void)
{
	return get_box2()->e;
}

int c2_live2(void)
{
	return get_box2()->e;
}

int c2_same(void)
{
	return get_box2() == get_box2();
}

/*
 * check-name: inline-static-compound-literal-reexam
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(4): load\\.8 .*<- 16\\[<anon symbol:
 * check-output-pattern(2): ret\\.32 *\\$1$
 * check-error-start
 * check-error-end
 */
