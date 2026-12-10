/*
 * Global scalar initializers that apply unary, binary, or ordered comparison
 * operators to a wide constant cast that sparse does not fold must still be
 * evaluated and emitted into .data.
 */
typedef unsigned _BitInt(128) u128;
typedef unsigned _BitInt(100) u100;

u128 g_neg = -(u128)-1;
u128 g_not = ~(u128)-1;
u128 g_pos = +(u128)-1;
u128 g_add = (u128)-1 + (u128)2;
u128 g_sub = (u128)-1 - (u128)1;
u128 g_mul = (u128)-1 * (u128)3;
u128 g_and = (u128)-1 & (u128)0xff;
u128 g_or = (u128)-1 | (u128)1;
u128 g_xor = (u128)-1 ^ (u128)1;
u128 g_shl = (u128)-1 << 4;
u128 g_shr = (u128)-1 >> 4;
u100 g_shr100 = (u100)-1 >> 4;
int g_lt = (u128)-1 < (u128)0;
int g_le = (u128)-1 <= (u128)0;
int g_gt = (u128)-1 > (u128)0;
int g_ge = (u128)-1 >= (u128)0;

/*
 * check-name: compile-i386-scalar-init-ops
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^g_neg:
 * check-output-contains: ^g_not:
 * check-output-contains: ^g_pos:
 * check-output-contains: ^g_add:
 * check-output-contains: ^g_sub:
 * check-output-contains: ^g_mul:
 * check-output-contains: ^g_and:
 * check-output-contains: ^g_or:
 * check-output-contains: ^g_xor:
 * check-output-contains: ^g_shl:
 * check-output-contains: ^g_shr:
 * check-output-contains: ^g_shr100:
 * check-output-contains: ^g_lt:
 * check-output-contains: ^g_le:
 * check-output-contains: ^g_gt:
 * check-output-contains: ^g_ge:
 * check-output-pattern(2): \\.quad[[:space:]]*1$
 * check-output-pattern(1): \\.zero[[:space:]]*16$
 * check-output-pattern(2): \\.quad[[:space:]]*-2$
 * check-output-pattern(1): \\.quad[[:space:]]*-3$
 * check-output-pattern(1): \\.quad[[:space:]]*255$
 * check-output-pattern(1): \\.quad[[:space:]]*-16$
 * check-output-pattern(1): \\.quad[[:space:]]*1152921504606846975$
 * check-output-pattern(1): \\.quad[[:space:]]*4294967295$
 * check-output-pattern(2): \\.long[[:space:]]*1$
 * check-output-pattern(2): \\.zero[[:space:]]*4$
 */
