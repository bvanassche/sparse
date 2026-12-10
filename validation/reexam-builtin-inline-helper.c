/*
 * Expanding a static inline helper inside __builtin_constant_p(),
 * __builtin_safe_p(), or __builtin_object_size()'s arg1 probe must keep
 * unevaluated_expr_depth > 0 so the inlined body does not freeze deferred
 * aggregate layouts.
 */
enum e1 : unsigned char;
struct box1 { char pad; enum e1 e; };

static inline int helper1(void)
{
	struct box1 v = { .pad = 1, .e = (enum e1)2 };
	return (int)v.e - 2;
}

enum { C1 = __builtin_constant_p(helper1()) };
enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box1) == 16 && sizeof(struct box1) == 32,
	       "bcp_unfrozen");

enum e2 : unsigned char;
struct box2 { char pad; enum e2 e; };

static inline int helper2(void)
{
	struct box2 v = { .pad = 1, .e = (enum e2)2 };
	return (int)v.e - 2;
}

enum { C2 = __builtin_safe_p(helper2()) };
enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box2) == 16 && sizeof(struct box2) == 32,
	       "bsp_unfrozen");

enum e3 : unsigned char;
struct box3 { char pad; enum e3 e; };

static inline int helper3(void)
{
	struct box3 v = { .pad = 1, .e = (enum e3)2 };
	return (int)v.e - 2;
}

__SIZE_TYPE__ test_bos_arg1_inline_helper(void)
{
	struct box3 b;
	auto r = __builtin_object_size(&b.e, __builtin_constant_p(helper3()));
	_Static_assert(sizeof(r) > 0, "r3");
	return r;
}

enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box3) == 16 && sizeof(struct box3) == 32,
	       "bos_arg1_unfrozen");

char gbuf_bos[16];
enum e4 : unsigned char;
struct box4 { char pad; enum e4 e; };

static inline int helper4(void)
{
	struct box4 v = { .pad = 1, .e = (enum e4)2 };
	return (int)v.pad + 1;
}

enum { C4 = (int)__builtin_object_size(gbuf_bos + sizeof(char[helper4()]), 0) };
enum e4 : unsigned char { E4 = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box4) == 16 && sizeof(struct box4) == 32,
	       "bos_arg0_unfrozen");

/*
 * check-name: reexam-builtin-inline-helper
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 */
