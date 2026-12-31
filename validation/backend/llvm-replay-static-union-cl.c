/*
 * Cloning replay expressions for static union compound literals in a preamble
 * inline must preserve a single shared global rather than splitting @.anon / @.anon.1.
 */
const union U *tu1_a(void)
{
	return pre_get_u();
}

const union U *tu1_b(void)
{
	return pre_fp();
}

/*
 * check-name: llvm-replay-static-union-cl
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl -include backend/llvm-replay-static-union-cl.inc $file
 *
 * check-output-ignore
 * check-output-contains: @\\.anon = private constant %union\.U zeroinitializer
 * check-output-excludes: @\\.anon\\.
 */
