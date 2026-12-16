/*
 * Huge unsigned array bounds near ULLONG_MAX must not be misinterpreted as
 * small negative signed counts by array_total_bits().
 */
static char huge_ull[~0ULL];
static int huge_ull_int[~0ULL - 1];

/*
 * check-name: array-size-huge-unsigned
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
array-size-huge-unsigned.c:5:21: error: array is too large
array-size-huge-unsigned.c:6:24: error: array is too large
 * check-error-end
 */
