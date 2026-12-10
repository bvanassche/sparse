/*
 * Copies of aggregates that are larger than 32 bits or whose size is not a
 * power of two must be split into 4/2/1-byte moves, and assignments of
 * constants wider than 32 bits must store every 32-bit word of the value
 * instead of emitting an invalid "movq $imm, mem".
 */
struct s12 {
	int a, b, c;
};

struct s3 {
	char a[3];
};

struct s12 g12a, g12b;
struct s3 g3a, g3b;
long long g64;
unsigned _BitInt(128) g128;

void copy12(void)
{
	g12a = g12b;
}

void copy3(void)
{
	g3a = g3b;
}

void set64(void)
{
	g64 = 0x123456789LL;
}

void setneg64(void)
{
	g64 = -2;
}

void set128(void)
{
	g128 = 0x123456789uwb;
}

/*
 * check-name: compile-i386-wide-copy
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^copy12:
 * check-output-contains: ^copy3:
 * check-output-contains: ^set64:
 * check-output-contains: ^setneg64:
 * check-output-contains: ^set128:
 * check-output-excludes: movq
 * check-output-contains: movl[[:space:]]*g12b[+]8, %e
 * check-output-contains: movl[[:space:]]*%e.., g12a[+]8
 * check-output-contains: movw[[:space:]]*%.., g3a[[:space:]]
 * check-output-contains: movb[[:space:]]*%.., g3a[+]2
 * check-output-contains: movl[[:space:]]*\\$591751049, g64$
 * check-output-contains: movl[[:space:]]*\\$1, g64[+]4$
 * check-output-contains: movl[[:space:]]*\\$4294967294, g64$
 * check-output-contains: movl[[:space:]]*\\$4294967295, g64[+]4$
 * check-output-contains: movl[[:space:]]*\\$591751049, g128$
 * check-output-contains: movl[[:space:]]*\\$1, g128[+]4$
 * check-output-contains: movl[[:space:]]*\\$0, g128[+]8$
 * check-output-contains: movl[[:space:]]*\\$0, g128[+]12$
 */
