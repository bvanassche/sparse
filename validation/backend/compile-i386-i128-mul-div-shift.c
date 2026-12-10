/*
 * 128-bit multiplication, division, modulo, and shifts on i386 must emit
 * multi-word 32-bit sequences rather than falling through to 32-bit ops that
 * leave the upper 12 bytes uninitialized.
 */
unsigned _BitInt(128) mul128u(unsigned _BitInt(128) a, unsigned _BitInt(128) b)
{
	return a * b;
}

unsigned _BitInt(128) div128u(unsigned _BitInt(128) a, unsigned _BitInt(128) b)
{
	return a / b;
}

signed _BitInt(128) mod128s(signed _BitInt(128) a, signed _BitInt(128) b)
{
	return a % b;
}

unsigned _BitInt(128) shl128u(unsigned _BitInt(128) a, int n)
{
	return a << n;
}

signed _BitInt(128) shr128s(signed _BitInt(128) a, int n)
{
	return a >> n;
}

/*
 * check-name: compile-i386-i128-mul-div-shift
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^mul128u:
 * check-output-contains: # begin wide mul
 * check-output-contains: # end wide mul
 * check-output-contains: ^div128u:
 * check-output-contains: # begin DIVIDE128
 * check-output-contains: # end DIVIDE128
 * check-output-contains: ^mod128s:
 * check-output-contains: ^shl128u:
 * check-output-contains: ^shr128s:
 * check-output-contains: rcrl[[:space:]]*\\$1,
 */
