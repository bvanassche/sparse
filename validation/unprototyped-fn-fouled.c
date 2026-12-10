/*
 * SYM_FOULED represents the already-promoted int-sized result of '~' on a
 * narrow bitwise type and is not changed by default argument promotions,
 * whereas the narrow bitwise type itself is.
 */
typedef unsigned short __attribute__((bitwise)) __be16;
static __be16 b16;
typedef typeof(~b16) fouled_t;

_Static_assert(sizeof(~b16) == sizeof(int), "promoted to int");

int f_fouled();
int f_fouled(typeof(~b16) x)
{
	(void)x;
	return 0;
}

int f_fouled_td();
int f_fouled_td(fouled_t x)
{
	(void)x;
	return 0;
}

int (*fp_fouled)() = f_fouled;
int (*fp_fouled_td)() = f_fouled_td;

int f_be16();
int f_be16(__be16 x)
{
	return x == b16;
}

int (*fp_be16)() = f_be16;

/*
 * check-name: unprototyped-fn-fouled
 * check-command: sparse -std=gnu11 -Wbitwise -Wno-decl $file
 *
 * check-error-start
unprototyped-fn-fouled.c:30:5: error: symbol 'f_be16' redeclared with different type (incompatible argument 1 (default argument promotion)):
unprototyped-fn-fouled.c:30:5:    int extern [addressable] [signed] [toplevel] f_be16( ... )
unprototyped-fn-fouled.c:29:5: note: previously declared as:
unprototyped-fn-fouled.c:29:5:    int extern [addressable] [signed] [toplevel] f_be16( ... )
unprototyped-fn-fouled.c:35:20: warning: incorrect type in initializer (incompatible argument 1 (default argument promotion))
unprototyped-fn-fouled.c:35:20:    expected int ( *[addressable] [toplevel] fp_be16 )( ... )
unprototyped-fn-fouled.c:35:20:    got int ( * )( ... )
 * check-error-end
 */
