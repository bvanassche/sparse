static int bad_d[2][2] [[gnu::aligned(16)]];

/*
 * check-name: c23-array-attribute-error
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-array-attribute-error.c:1:17: error: size of array element is not a multiple of its alignment
 * check-error-end
 */
