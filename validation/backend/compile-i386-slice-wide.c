/*
 * Bitfields that are wider than 64 bits or that straddle the end of a 64-bit
 * window starting at their first byte must still be shifted and masked or
 * sign-extended when they are extracted from an rvalue aggregate.
 */
struct __attribute__((packed)) BF61 {
	unsigned a : 4;
	unsigned long long b : 61;
};

struct BI65 {
	unsigned _BitInt(128) b : 65;
	unsigned _BitInt(128) c : 63;
};

struct SBI100 {
	unsigned _BitInt(128) a : 3;
	signed _BitInt(128) b : 100;
	unsigned _BitInt(128) c : 25;
};

extern struct BF61 mk61(void);
extern struct BI65 mk65(void);
extern struct SBI100 mk100(void);

unsigned long long get61(void)
{
	return mk61().b;
}

unsigned _BitInt(128) get65(void)
{
	return mk65().b;
}

signed _BitInt(128) get100(void)
{
	return mk100().b;
}

/*
 * check-name: compile-i386-slice-wide
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^get61:
 * check-output-pattern(2): shrdl[[:space:]]*\\$4, %edx, %eax
 * check-output-contains: andl[[:space:]]*\\$536870911, %eax
 * check-output-contains: ^get65:
 * check-output-contains: andl[[:space:]]*\\$1, %eax
 * check-output-contains: ^get100:
 * check-output-pattern(4): shrdl[[:space:]]*\\$3, %edx, %eax
 * check-output-contains: shll[[:space:]]*\\$28, %eax
 * check-output-contains: sarl[[:space:]]*\\$28, %eax
 */
