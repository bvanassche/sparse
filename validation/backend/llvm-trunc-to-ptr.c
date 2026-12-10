/*
 * Verify narrowing integer-to-pointer casts (OP_TRUNC, e.g. 64-bit integer
 * cast to a 32-bit pointer under -m32) emit inttoptr instead of aborting in
 * output_op_ptrcast().
 */

void *u64_to_ptr(unsigned long long x)
{
	return (void *)x;
}

void *s64_to_ptr(long long x)
{
	return (void *)x;
}

/*
 * check-name: llvm-trunc-to-ptr
 * check-command: sparse-llvm-dis -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): inttoptr i64 .* to \\(i8\\*\\|ptr\\)
 */
