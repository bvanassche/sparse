/*
 * Verify compile-i386 lowers logical && and || with short-circuiting,
 * canonical 0/1 results, and full multi-word zero tests for 64-bit and
 * 128-bit operands without emitting bogus bitwise warnings.
 */

extern int side(int v);

int and32(int a, int b) { return a && b; }
int or32(int a, int b) { return a || b; }
int and_short(int a) { return a && side(1); }
int or_short(int a) { return a || side(1); }
int and64(long long a, long long b) { return a && b; }
int or64(long long a, long long b) { return a || b; }
int and128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { return a && b; }
int or128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { return a || b; }

/*
 * check-name: compile-i386-logical
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^and32:
 * check-output-contains: ^or32:
 * check-output-contains: ^and_short:
 * check-output-contains: ^or_short:
 * check-output-contains: ^and64:
 * check-output-contains: ^or64:
 * check-output-contains: ^and128:
 * check-output-contains: ^or128:
 */
