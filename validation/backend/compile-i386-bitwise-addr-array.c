/*
 * Casting an address through a pointer-sized bitwise integer type preserves
 * the address. Hence, array elements of such a type that are initialized
 * with an address or a string literal must be emitted as .long relocations
 * instead of being dropped to .zero.
 */
typedef unsigned int __attribute__((bitwise)) u32_t;

int gx = 42;
u32_t g_bw[] = {
	(__attribute__((force)) u32_t)&gx,
	(__attribute__((force)) u32_t)"hi",
};

/*
 * check-name: compile-i386-bitwise-addr-array
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^g_bw:
 * check-output-pattern(1): \\.long[[:space:]]*gx$
 * check-output-pattern(1): \\.long[[:space:]]*\\.L[0-9][0-9]*$
 * check-output-excludes: \\.zero
 */
