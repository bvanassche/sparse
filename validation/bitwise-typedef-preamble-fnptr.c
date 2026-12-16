/*
 * TU-local prototype redeclarations of an unprototyped preamble function
 * typedef must propagate to TU-local derived typedefs without mutating the
 * shared preamble typedef for later translation units.
 */
typedef F *FP2;
typedef void F(int);

void caller2(FP2 fp, int x, be32 b)
{
	fp(x);
	fp(b);
}

/*
 * check-name: bitwise-typedef-preamble-fnptr
 * check-command: sparse -std=gnu11 -Wbitwise -Wno-decl -include bitwise-typedef-preamble-fnptr.inc bitwise-typedef-preamble-fnptr-tu1.inc $file
 *
 * check-error-start
bitwise-typedef-preamble-fnptr-tu1.inc:7:12: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-preamble-fnptr-tu1.inc:7:12:    expected restricted be32 [usertype]
bitwise-typedef-preamble-fnptr-tu1.inc:7:12:    got int x
bitwise-typedef-preamble-fnptr-tu1.inc:9:13: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-preamble-fnptr-tu1.inc:9:13:    expected restricted be32 [usertype]
bitwise-typedef-preamble-fnptr-tu1.inc:9:13:    got int x
bitwise-typedef-preamble-fnptr.c:12:12: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-preamble-fnptr.c:12:12:    expected int
bitwise-typedef-preamble-fnptr.c:12:12:    got restricted be32 [usertype] b
 * check-error-end
 */
