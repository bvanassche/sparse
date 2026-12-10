/*
 * Widening a value whose last source word is only partially used (here a
 * 40-bit bitfield) to 128 bits must zero- or sign-extend that word into the
 * upper words of the result instead of duplicating it.
 */
struct BF40 {
	unsigned a : 4;
	unsigned long long b : 40;
	long long c : 40;
};

extern struct BF40 mk40(void);

unsigned _BitInt(128) u40_to_u128(void)
{
	return (unsigned _BitInt(128))mk40().b;
}

signed _BitInt(128) s40_to_s128(void)
{
	return (signed _BitInt(128))mk40().c;
}

/*
 * check-name: compile-i386-cast-wide-ext
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^u40_to_u128:
 * check-output-contains: ^s40_to_s128:
 * check-output-pattern(1): movl[[:space:]]*\\$0, %edx
 * check-output-pattern(1): sarl[[:space:]]*\\$31, %edx
 */
