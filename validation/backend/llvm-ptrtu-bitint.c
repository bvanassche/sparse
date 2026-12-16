/*
 * OP_PTRTU conversions from a pointer to a pointer-width sub-container
 * _BitInt(N) must normalize upper padding bits in output_op_ptrcast().
 */
unsigned _BitInt(60) ptr_to_u60(int *p)
{
	return (unsigned _BitInt(60))p;
}

signed _BitInt(60) ptr_to_s60(int *p)
{
	return (signed _BitInt(60))p;
}

int cbr_u60(int *p)
{
	if ((unsigned _BitInt(60))p)
		return 1;
	return 0;
}

/*
 * check-name: llvm-ptrtu-bitint
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl -Wno-pointer-to-int-cast $file
 *
 * check-output-ignore
 * check-output-contains: define i64 @ptr_to_u60(
 * check-output-contains: define i64 @ptr_to_s60(
 * check-output-contains: define i32 @cbr_u60(
 * check-output-pattern(3): ptrtoint .* to i64
 * check-output-pattern(3): trunc i64 .* to i60
 * check-output-pattern(2): zext i60 .* to i64
 * check-output-pattern(1): sext i60 .* to i64
 */
