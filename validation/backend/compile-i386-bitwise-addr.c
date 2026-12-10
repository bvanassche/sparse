/*
 * Casting the address of a global through a pointer-sized bitwise integer
 * type preserves the address. Hence, a global pointer initialized that way
 * must be emitted as a .long relocation in .data.
 */
typedef unsigned int __attribute__((bitwise)) u32_t;

int gx = 42;
int *g_p = (__attribute__((force)) int *)(__attribute__((force)) u32_t)&gx;

/*
 * check-name: compile-i386-bitwise-addr
 * check-command: compile --arch=i386 -std=gnu17 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^g_p:
 * check-output-pattern(1): \\.long[[:space:]]*gx$
 */
