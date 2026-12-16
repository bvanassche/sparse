typedef unsigned short __attribute__((bitwise)) be16;
typedef typeof(~((be16)0)) fbe16;

fbe16 bad_fouled_long(be16 a)
{
	return ~a | 0L;
}

_Static_assert(_Generic((~((be16)0) | 0L), long: 1, default: 0) == 1,
	       "~be16 | 0L degrades to long on ILP32");
_Static_assert(_Generic((((be16)0) | -1L), long: 1, default: 0) == 1,
	       "be16 | -1L degrades to long on ILP32");

/*
 * check-name: bitwise-fouled-long-m32
 * check-command: sparse -m32 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-long-m32.c:9:26: warning: restricted be16 degrades to integer
bitwise-fouled-long-m32.c:11:28: warning: restricted be16 degrades to integer
bitwise-fouled-long-m32.c:6:16: warning: restricted be16 degrades to integer
bitwise-fouled-long-m32.c:6:19: warning: incorrect type in return expression (different base types)
bitwise-fouled-long-m32.c:6:19:    expected fouled restricted be16
bitwise-fouled-long-m32.c:6:19:    got long
 * check-error-end
 */
