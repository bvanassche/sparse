/*
 * C23 [[]] attributes after declarator identifiers and array brackets:
 * - mode and force attributes after an identifier apply to the declaration.
 * - aligned attributes after an array dimension apply to that array type
 *   rather than leaking to an outer pointer declarator or the element type.
 */
static int a_qi [[gnu::mode(QI)]];
static_assert(sizeof(a_qi) == 1, "gnu::mode(QI) after identifier");

typedef unsigned int __attribute__((bitwise)) bw_u32_t;
static void take_forced(bw_u32_t x [[gnu::force]])
{
	(void)x;
}

static void call_forced(void)
{
	take_forced(1u);
}

static int a_arr[2] [[gnu::aligned(16)]];
static_assert(_Alignof(a_arr) == 16 && sizeof(a_arr) == 8, "1D array align");

static int c_arr[2] [[gnu::aligned(16)]][4];
static_assert(_Alignof(c_arr) == 16 && _Alignof(c_arr[0]) == 4,
	      "outer array aligned, element unaligned");

static int d_arr[2][4] [[gnu::aligned(16)]];
static_assert(_Alignof(d_arr) == 16 && _Alignof(d_arr[0]) == 16,
	      "inner array aligned when element size is multiple");

static int (*p_arr)[2] [[gnu::aligned(16)]];
static_assert(_Alignof(p_arr) == _Alignof(void *) && _Alignof(*p_arr) == 16,
	      "pointer to aligned 1D array");

static int (*q_arr)[2] [[gnu::aligned(16)]][4];
static_assert(_Alignof(q_arr) == _Alignof(void *) && _Alignof(*q_arr) == 16 &&
	      _Alignof((*q_arr)[0]) == 4,
	      "pointer to aligned 2D array");

typedef long long __attribute__((aligned(4))) s4;
static s4 s4_arr[2] [[gnu::aligned(16)]];
static_assert(_Alignof(s4_arr) == 16 && sizeof(s4_arr) == 16,
	      "aligned array of reduced-align typedef");
static_assert(_Alignof(s4 [2] [[gnu::aligned(16)]]) == 16,
	      "abstract aligned array of reduced-align typedef");

struct Box {
	char c;
	s4 m[2] [[gnu::aligned(16)]];
};
static_assert(_Alignof(struct Box) == 16 &&
	      __builtin_offsetof(struct Box, m) == 16,
	      "struct member aligned array of reduced-align typedef");

static long long red_arr[2] [[gnu::aligned(4)]];
static_assert(_Alignof(red_arr) == 4, "c23 aligned reduced array");

typedef s4 arr16_t[2] [[gnu::aligned(16)]];
static s4 s4_2d[2] [[gnu::aligned(16)]][4];
static_assert(_Alignof(arr16_t) == 16 && _Alignof(s4_2d) == 16 &&
	      _Alignof(s4_2d[0]) == 4,
	      "typedef and 2d aligned array of reduced-align typedef");

static s4 s4_c1[2] [[gnu::aligned(16)]], s4_c2;
static_assert(_Alignof(s4_c1) == 16 && _Alignof(s4_c2) == 4,
	      "comma declarator keeps typedef align on later declarator");

/*
 * check-name: c23-declarator-attributes
 * check-command: sparse -std=c23 -Wno-decl -Wbitwise $file
 */
