/*
 * A static incomplete array declared in an -include preamble and defined in a
 * translation unit with an unconvertible initializer and stronger alignment
 * must replace the zero-sized placeholder global rather than keeping [0 x T].
 */
_Alignas(32) static union U arr[2] = { { .a = 1 } };

union U *use_arr(void)
{
	return get_arr();
}

/*
 * check-name: llvm-static-unsized-array-preamble-fallback
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl -include backend/llvm-static-unsized-array-preamble-fallback.inc $file
 *
 * check-output-ignore
 * check-output-excludes: \\[0 x %union\\.U\\]
 * check-output-contains: @arr = private global \\[2 x %union\\.U\\] zeroinitializer, align 32
 * check-error-ignore
 */
