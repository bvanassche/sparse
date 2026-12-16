/*
 * Error-free companion to bitwise-typeof-ptr-ctx-and-dead.c: verify that
 * sizeof(typeof(s.b) __bitwise *) stays silent inside dead if (0) while
 * emitting the bitfield typeof warning in live code (no earlier errors to
 * mask warnings via has_error).
 */
#define __bitwise __attribute__((bitwise))

struct S {
	int b : 3;
};

void test_ptr_dead_bitfield(struct S s)
{
	if (0)
		(void)sizeof(typeof(s.b) __bitwise *);
	if (1)
		(void)sizeof(typeof(s.b) __bitwise *);
}

/*
 * check-name: bitwise-typeof-ptr-dead-bitfield
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typeof-ptr-dead-bitfield.c:10:15: warning: typeof applied to bitfield type
 * check-error-end
 */
