/*
 * Unsigned sub-container _BitInt comparisons against SMAX (2^(N-1)-1) must not
 * be rewritten to signed comparisons against zero while retaining an unsigned
 * _BitInt itype, or sparse-llvm zero-extends the operand and emits an always
 * true/false signed icmp.
 */
int gt_u5(unsigned _BitInt(5) x)
{
	return x > 15uwb ? 1 : 2;
}

int le_u5(unsigned _BitInt(5) x)
{
	return x <= 15uwb ? 1 : 2;
}

int is_le_u5(unsigned _BitInt(5) x)
{
	return x <= 15uwb;
}

int ge_u5(unsigned _BitInt(5) x)
{
	return x >= 16uwb ? 1 : 2;
}

int lt_u5(unsigned _BitInt(5) x)
{
	return x < 16uwb ? 1 : 2;
}

int gt_u31(unsigned _BitInt(31) x)
{
	return x > 0x3fffffffuwb ? 1 : 2;
}

int gt_u63(unsigned _BitInt(63) x)
{
	return x > 0x3fffffffffffffffuwb ? 1 : 2;
}

/*
 * check-name: llvm-bitint-subcontainer-smax-cmp
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: icmp ugt i8
 * check-output-contains: icmp ule i8
 * check-output-contains: icmp ugt i32
 * check-output-contains: icmp ugt i64
 * check-output-excludes: icmp sge i8
 * check-output-excludes: icmp slt i8
 * check-output-excludes: icmp sge i32
 * check-output-excludes: icmp sge i64
 */
