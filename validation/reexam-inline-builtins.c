/*
 * __builtin_object_size(), __builtin_constant_p(), and __builtin_safe_p()
 * inside static inline functions whose auto declarations force parse-time
 * evaluation before a referenced C23 fixed-type enum completes with aligned(N)
 * must still fold cleanly after inlining.
 */
enum e_inl_bos : unsigned char;
struct box_inl_bos { char pad; enum e_inl_bos e; };

static inline __SIZE_TYPE__ inline_bos(void)
{
	char buf[11];
	auto r = __builtin_object_size(buf + ((struct box_inl_bos){ .pad = 1 }).e, 0);
	_Static_assert(sizeof(r) > 0, "inl_bos");
	return r;
}

enum e_inl_bos : unsigned char { EIB = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_inl_bos) == 16 && sizeof(struct box_inl_bos) == 32, "grew_bos");

__SIZE_TYPE__ call_bos(void)
{
	return inline_bos();
}

enum e_inl_bcp : unsigned char;
struct box_inl_bcp { char pad; enum e_inl_bcp e; };

static inline int inline_bcp(void)
{
	auto r = __builtin_constant_p(((struct box_inl_bcp){ .pad = 1 }).e);
	_Static_assert(sizeof(r) > 0, "inl_bcp");
	return r;
}

static inline int inline_bsp(void)
{
	auto r = __builtin_safe_p(((struct box_inl_bcp){ .pad = 1 }).e);
	_Static_assert(sizeof(r) > 0, "inl_bsp");
	return r;
}

enum e_inl_bcp : unsigned char { EIC = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_inl_bcp) == 16 && sizeof(struct box_inl_bcp) == 32, "grew_bcp");

int call_bcp(void)
{
	return inline_bcp();
}

int call_bsp(void)
{
	return inline_bsp();
}

/*
 * check-name: reexam-inline-builtins
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.[0-9]* *\\$11$
 * check-output-pattern(2): ret\\.32 *\\$1$
 * check-output-excludes: ret\\.[0-9]* *\\$-1$
 * check-output-excludes: ret\\.[0-9]* *\\$0xffffffff$
 * check-output-excludes: ret\\.32 *\\$0$
 */
