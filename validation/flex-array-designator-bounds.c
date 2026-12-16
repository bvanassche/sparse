struct S {
	int n;
	int a[];
};

static struct S bad_huge = { 1, { [1ULL << 32] = 5 } };
static struct S bad_shift = { 1, { [1 << 30] = 5 } };
static struct S bad_rev = { 1, { [2 ... 0] = 5 } };
static struct S bad_neg = { 1, { [-1] = 5 } };
static struct S good_flex = { 1, { [0] = 10, [1 ... 3] = 20 } };

static int unsized_huge[] = { [1ULL << 32] = 7 };
static int unsized_shift[] = { [1 << 30] = 7 };
static int unsized_rev[] = { [3 ... 1] = 7 };
static int unsized_good[] = { [0] = 1, [2] = 3 };

struct SC {
	int n;
	short s[];
};

struct SL {
	long n;
	int a[];
};

struct SChar {
	int n;
	char a[];
};

static struct S bad_flex_next = { 1, { [0x1ffffffd] = 1, 2 } };
static struct S bad_flex_next_max = { 1, { [0x7fffffff] = 1 } };
static int fixed_next[1 << 29] = { [0x1fffffff] = 1 };
static struct SC bad_short_flex_next = { 1, { [0x3ffffffc] = 1, 2 } };
static struct SL bad_long_wrap = { .n = 7, .a = { [0x3ffffffe] = 42 } };
static struct SChar bad_char_wrap = { .n = 1, .a = { [0x7fffffff] = 1, 2 } };

static int unsized_rev_huge[] = { [0x1fffffff ... 0x10000000] = 1 };
static int unsized_rev_size[] = { [10 ... 5] = 1 };
_Static_assert(sizeof(unsized_rev_size) == 0, "reversed range must not size array");

struct BigItem {
	char pad[100];
	int z;
};

struct ElemBig {
	char x;
	struct {
		struct {
			struct BigItem a[];
		} c;
	} b;
};

struct OuterBig {
	struct ElemBig arr[];
};

static struct OuterBig bad_pos_nested = {
	.arr[0x1ffffffe] = { 1, { { { { { 0 }, 42 } } } } },
};

/*
 * check-name: flex-array-designator-bounds
 * check-command: sparse -m64 -Wno-decl $file
 *
 * check-error-start
flex-array-designator-bounds.c:8:35: warning: nonsense array initializer index range
flex-array-designator-bounds.c:14:31: warning: nonsense array initializer index range
flex-array-designator-bounds.c:39:36: warning: nonsense array initializer index range
flex-array-designator-bounds.c:40:36: warning: nonsense array initializer index range
flex-array-designator-bounds.c:6:41: error: index out of bounds in initializer
flex-array-designator-bounds.c:7:39: error: index out of bounds in initializer
flex-array-designator-bounds.c:8:35: error: index out of bounds in initializer
flex-array-designator-bounds.c:9:35: error: index out of bounds in initializer
flex-array-designator-bounds.c:12:37: error: index out of bounds in initializer
flex-array-designator-bounds.c:13:12: error: array is too large
flex-array-designator-bounds.c:13:35: error: index out of bounds in initializer
flex-array-designator-bounds.c:14:31: error: index out of bounds in initializer
flex-array-designator-bounds.c:32:58: error: index out of bounds in initializer
flex-array-designator-bounds.c:33:45: error: index out of bounds in initializer
flex-array-designator-bounds.c:34:22: error: array is too large
flex-array-designator-bounds.c:34:37: error: index out of bounds in initializer
flex-array-designator-bounds.c:35:65: error: index out of bounds in initializer
flex-array-designator-bounds.c:36:52: error: index out of bounds in initializer
flex-array-designator-bounds.c:37:55: error: index out of bounds in initializer
flex-array-designator-bounds.c:39:36: error: index out of bounds in initializer
flex-array-designator-bounds.c:40:36: error: index out of bounds in initializer
flex-array-designator-bounds.c:58:27: warning: array of flexible structures
flex-array-designator-bounds.c:62:39: error: index out of bounds in initializer
 * check-error-end
 */
