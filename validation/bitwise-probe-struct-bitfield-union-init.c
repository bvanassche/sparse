#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

/*
 * Struct bitfield and union members cloned for readonly probes must reset
 * next_subobject cleanly and skip unnamed bitfields/union siblings instead of
 * mapping positional initializers onto an unnamed bitfield or second union field.
 */
union u_probe_16 {
	int a;
	typeof(0) b;
};

struct s_probe_16 {
	int :1;
	be32 a;
	typeof(0) b;
};

static int test_union_probe(void)
{
	return __builtin_constant_p(((union u_probe_16){ 1, 2 }).a);
}

static int test_struct_bitfield_probe(void)
{
	return __builtin_constant_p(((struct s_probe_16){ 1, 2 }).b);
}

/*
 * check-name: bitwise-probe-struct-bitfield-union-init
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-probe-struct-bitfield-union-init.c:22:61: warning: excessive elements in struct or union initializer
bitwise-probe-struct-bitfield-union-init.c:27:59: warning: incorrect type in initializer (different base types)
bitwise-probe-struct-bitfield-union-init.c:27:59:    expected restricted be32 [usertype] a
bitwise-probe-struct-bitfield-union-init.c:27:59:    got int
 * check-error-end
 */
