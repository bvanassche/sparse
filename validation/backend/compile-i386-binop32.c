/*
 * Verify 32-bit subtraction operand order and unsigned 32-bit imull.
 */
int sub32(int a, int b)
{
	return a - b;
}

unsigned int mul32u(unsigned int a, unsigned int b)
{
	return a * b;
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
 */
