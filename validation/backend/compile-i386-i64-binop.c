/*
 * 64-bit binary +, -, &, |, ^ on 32-bit i386 must operate on both 32-bit
 * halves using addl/adcl, subl/sbbl, andl, orl, and xorl.
 */
long long add_ll(long long a, long long b)
{
	return a + b;
}

long long sub_ll(long long a, long long b)
{
	return a - b;
}

unsigned long long and_ull(unsigned long long a, unsigned long long b)
{
	return a & b;
}

unsigned long long or_ull(unsigned long long a, unsigned long long b)
{
	return a | b;
}

unsigned long long xor_ull(unsigned long long a, unsigned long long b)
{
	return a ^ b;
}

unsigned _BitInt(48) add_u48(unsigned _BitInt(48) a, unsigned _BitInt(48) b)
{
	return a + b;
}

/*
 * check-name: compile-i386-i64-binop
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^add_ll:
 * check-output-contains: ^sub_ll:
 * check-output-contains: ^and_ull:
 * check-output-contains: ^or_ull:
 * check-output-contains: ^xor_ull:
 * check-output-contains: ^add_u48:
 * check-output-pattern(2): addl[[:space:]]*%edx, %eax
 * check-output-pattern(2): adcl[[:space:]]*%edx, %eax
 * check-output-contains: andl[[:space:]]*\\$65535, %eax
 * check-output-pattern(1): subl[[:space:]]*%edx, %eax
 * check-output-pattern(1): sbbl[[:space:]]*%edx, %eax
 * check-output-pattern(2): andl[[:space:]]*%edx, %eax
 * check-output-pattern(2): [[:space:]]orl[[:space:]]*%edx, %eax
 * check-output-pattern(2): xorl[[:space:]]*%edx, %eax
 * check-output-pattern(6): movl[[:space:]]*%eax, 4(%esp)[[:space:]]*# end EXPR_BINOP
 */
