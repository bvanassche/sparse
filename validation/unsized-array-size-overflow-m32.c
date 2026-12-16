static int a[] = { [1 << 26] = 0 };
static int b[] = { [1 << 27] = 0 };
_Static_assert(sizeof(b) != 4, "size must not wrap to 4 bytes");

static int ok_max[] = { [(1 << 26) - 2] = 0 };
_Static_assert(sizeof(ok_max) == ((1ULL << 26) - 1) * 4, "max exact");

static char huge_pos[1ULL << 63];
static char huge_neg[-0x20000000LL];

/*
 * check-name: unsized-array-size-overflow-m32
 * check-command: sparse -m32 -std=c23 -Wno-decl $file
 *
 * check-error-start
unsized-array-size-overflow-m32.c:2:12: error: array is too large
unsized-array-size-overflow-m32.c:1:12: error: array is too large
unsized-array-size-overflow-m32.c:1:23: error: index out of bounds in initializer
unsized-array-size-overflow-m32.c:2:23: error: index out of bounds in initializer
unsized-array-size-overflow-m32.c:8:21: error: array is too large
unsized-array-size-overflow-m32.c:9:21: error: array is too large
 * check-error-end
 */
