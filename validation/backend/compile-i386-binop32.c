/*
 * Verify 32-bit subtraction operand order, unsigned 32-bit imull, %cl and
 * immediate shifts, and 64-bit left/right shifts (shldl/shrdl + >=32 branch).
 */
int sub32(int a, int b)
{
	return a - b;
}

unsigned int mul32u(unsigned int a, unsigned int b)
{
	return a * b;
}

unsigned int shl32_var(unsigned int x, int n)
{
	return x << n;
}

int sar32_imm(int x)
{
	return x >> 3;
}

long long shl64_var(long long x, int n)
{
	return x << n;
}

unsigned long long shr64u_var(unsigned long long x, int n)
{
	return x >> n;
}

long long shr64s_var(long long x, int n)
{
	return x >> n;
}

/*
 * check-name: compile-i386-binop32
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^sub32:
 * check-output-contains: subl[[:space:]]*%e[a-z]*, %e[a-z]*
 * check-output-contains: ^mul32u:
 * check-output-contains: imull[[:space:]]*%e[a-z]*, %e[a-z]*
 * check-output-excludes: [[:space:]]mull[[:space:]]*%e[a-z]*, %e[a-z]*
 * check-output-contains: ^shl32_var:
 * check-output-contains: shll[[:space:]]*%cl, %e[a-z]*
 * check-output-contains: ^sar32_imm:
 * check-output-contains: sarl[[:space:]]*\\$3, %e[a-z]*
 * check-output-contains: ^shl64_var:
 * check-output-contains: shldl[[:space:]]*%cl, %eax, %edx
 * check-output-contains: ^shr64u_var:
 * check-output-contains: shrdl[[:space:]]*%cl, %edx, %eax
 * check-output-contains: ^shr64s_var:
 * check-output-contains: testb[[:space:]]*\\$32, %cl
 */
