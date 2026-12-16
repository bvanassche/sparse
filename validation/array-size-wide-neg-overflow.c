/*
 * Values below LLONG_MIN must saturate to LLONG_MIN rather than -1LL in
 * __get_expression_value() so array_total_bits() rejects huge negative
 * >64-bit array bounds instead of folding sizeof() to a small positive value.
 */
int arr[-((__int128)1 << 100) + 8];
_Static_assert(sizeof(arr) == 0, "huge negative bound must not fold to 32");

/*
 * check-name: array-size-wide-neg-overflow
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
array-size-wide-neg-overflow.c:6:8: error: array is too large
 * check-error-end
 */
