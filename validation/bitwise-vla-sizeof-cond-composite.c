/*
 * Merging composite function-pointer array element types in conditionals via
 * merge_composite_type() must preserve orig_array provenance so sizeof()
 * emits the bitwise VLA bound warning once rather than duplicating it.
 */
typedef unsigned int __attribute__((bitwise)) be32;
typedef void (*unproto_fn)();
typedef void (*proto_fn)(int);

unsigned long f(int c, be32 n)
{
	return sizeof(*(c ? (unproto_fn (*)[n])0 : (proto_fn (*)[])0));
}

/*
 * check-name: bitwise-vla-sizeof-cond-composite
 * check-command: sparse -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-vla-sizeof-cond-composite.c:12:16: warning: cast from restricted be32
 * check-error-end
 */
