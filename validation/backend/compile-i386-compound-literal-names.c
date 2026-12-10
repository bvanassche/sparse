/*
 * Emitting an aggregate containing four or more static compound literals
 * referencing named symbols must not overwrite the enclosing object's
 * assembler name via static ring buffers in show_ident() / sym_asm_name().
 */

static int s1 = 1, s2 = 2, s3 = 3, s4 = 4;
static int **arr[4] = {
	&(int *){ &s1 },
	&(int *){ &s2 },
	&(int *){ &s3 },
	&(int *){ &s4 },
};

int get1(void)
{
	return **arr[0];
}

/*
 * check-name: compile-i386-compound-literal-names
 * check-command: compile --arch=i386 -Wno-decl $file backend/compile-i386-compound-literal-names-tu2.inc
 *
 * check-output-ignore
 * check-output-pattern(1): ^s1\\.1:$
 * check-output-pattern(1): ^s2\\.1:$
 * check-output-pattern(1): ^s3\\.1:$
 * check-output-pattern(1): ^s4\\.1:$
 * check-output-pattern(1): ^arr\\.1:$
 */
