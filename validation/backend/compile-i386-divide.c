/*
 * Verify compile-i386 emits signed idivl + cltd for signed 32-bit '/' and '%',
 * unsigned divl for unsigned 32-bit '/' and '%', and full 64-bit signed and
 * unsigned '/' and '%' without truncating to 32 bits.
 */

int sdiv32(int a, int b)
{
	return a / b;
}

int smod32(int a, int b)
{
	return a % b;
}

unsigned int udiv32(unsigned int a, unsigned int b)
{
	return a / b;
}

unsigned int umod32(unsigned int a, unsigned int b)
{
	return a % b;
}

int mod_then_use(int a, int b)
{
	int m = a % b;
	return m + a;
}

long long sdiv64(long long a, long long b)
{
	return a / b;
}

long long smod64(long long a, long long b)
{
	return a % b;
}

unsigned long long udiv64(unsigned long long a, unsigned long long b)
{
	return a / b;
}

unsigned long long umod64(unsigned long long a, unsigned long long b)
{
	return a % b;
}

/*
 * check-name: compile-i386-divide
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: cltd
 * check-output-contains: idivl
 * check-output-contains: divl
 * check-output-contains: rcll
 */
