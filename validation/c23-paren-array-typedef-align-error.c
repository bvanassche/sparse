typedef int a4 __attribute__((aligned(4)));

static a4 a4_bad_flat[2][2] [[gnu::aligned(16)]];
static a4 (a4_bad_paren[2])[2] [[gnu::aligned(16)]];

/*
 * check-name: c23-paren-array-typedef-align-error
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-paren-array-typedef-align-error.c:3:22: error: size of array element is not a multiple of its alignment
c23-paren-array-typedef-align-error.c:4:24: error: size of array element is not a multiple of its alignment
 * check-error-end
 */
