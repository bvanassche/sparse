/*
 * Widening casts to 64 and 128 bits must sign- or zero-extend the source
 * into every 32-bit word of the destination instead of emitting a single
 * "movq" of a 32-bit register, and must read both halves of a 64-bit source.
 */
int gi;
unsigned int gu;
long long gll;
unsigned long long gull;
signed _BitInt(128) gs128;
unsigned _BitInt(128) gu128;

void s32_to_s64(void)
{
	gll = (long long)gi;
}

void u32_to_u64(void)
{
	gull = (unsigned long long)gu;
}

void s64_to_s128(void)
{
	gs128 = (signed _BitInt(128))gll;
}

void u64_to_u128(void)
{
	gu128 = (unsigned _BitInt(128))gull;
}

/*
 * check-name: compile-i386-cast-64
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^s32_to_s64:
 * check-output-contains: ^u32_to_u64:
 * check-output-contains: ^s64_to_s128:
 * check-output-contains: ^u64_to_u128:
 * check-output-excludes: movq
 * check-output-contains: cltd
 * check-output-contains: movl[[:space:]]*\\$0, %edx
 * check-output-contains: movl[[:space:]]*gll[+]4, %e
 * check-output-contains: movl[[:space:]]*gull[+]4, %e
 * check-output-contains: , gll[+]4
 * check-output-contains: , gull[+]4
 * check-output-contains: , gs128[+]12
 * check-output-contains: , gu128[+]12
 */
