unsigned int shl64(unsigned int x, unsigned long long n)
{
	return (x << n) + (unsigned int)n;
}

unsigned int shr64(unsigned int x, unsigned long long n)
{
	return x >> n;
}

/*
 * check-name: compile-i386-wide-shift-count
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: shll[[:space:]]*%cl,
 * check-output-contains: shrl[[:space:]]*%cl,
 */
