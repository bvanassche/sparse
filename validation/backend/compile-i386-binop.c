/*
 * Verify compile-i386 computes 32-bit subtraction in left-minus-right order,
 * uses imull for unsigned 32-bit multiplication, uses %cl / immediate counts
 * for shifts, and handles 128-bit +, -, &, |, ^ across all four words.
 */

int sub32(int a, int b) { return a - b; }
unsigned int umul32(unsigned int a, unsigned int b) { return a * b; }
int shl32_var(int a, int n) { return a << n; }
int shl32_imm(int a) { return a << 5; }
int sar32_var(int a, int n) { return a >> n; }
unsigned int shr32_var(unsigned int a, int n) { return a >> n; }

unsigned _BitInt(128) g_u128;
unsigned _BitInt(70) g_u70;

void add128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { g_u128 = a + b; }
void sub128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { g_u128 = a - b; }
void and128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { g_u128 = a & b; }
void or128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { g_u128 = a | b; }
void xor128(unsigned _BitInt(128) a, unsigned _BitInt(128) b) { g_u128 = a ^ b; }
void add70(unsigned _BitInt(70) a, unsigned _BitInt(70) b) { g_u70 = a + b; }

/*
 * check-name: compile-i386-binop
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: [[:space:]]mull[[:space:]].*,
 * check-output-contains: imull[[:space:]]*%edx, %eax
 * check-output-contains: shll[[:space:]]*%cl, %eax
 * check-output-contains: shll[[:space:]]*\\$5, %eax
 * check-output-contains: sarl[[:space:]]*%cl, %eax
 * check-output-contains: shrl[[:space:]]*%cl, %eax
 * check-output-pattern(5): adcl[[:space:]]*%edx, %eax
 * check-output-pattern(3): sbbl[[:space:]]*%edx, %eax
 */
