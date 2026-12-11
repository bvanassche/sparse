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

/*
 * check-name: c23-declarator-attributes
 * check-command: sparse -std=c23 -Wno-decl -Wbitwise $file
 */
