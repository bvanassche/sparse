/*
 * compile-i386 must unwrap SYM_ENUM in unwrap_scalar_type() and recognize
 * is_bool_underlying_type() in apply_scalar_cast_step() so wide-cast
 * initializers on enum __bitwise : bool globals emit static data.
 */
enum __attribute__((bitwise)) eb_bw : bool { EBW0, EBW1 };

enum eb_bw g = (__attribute__((force)) enum eb_bw)(unsigned _BitInt(128))-2;

enum eb_bw *addr(void)
{
	return &g;
}

/*
 * check-name: compile-i386-enum-bitwise-wide-init
 * check-command: compile -m32 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: \\.globl g$
 * check-output-contains: \\.byte[[:space:]]*1$
 * check-output-contains: movl[[:space:]]*\\$g, %eax
 * check-error-start
backend/compile-i386-enum-bitwise-wide-init.c:8:52: warning: odd constant _Bool cast (fffffffffffffffffffffffffffffffe becomes 1)
 * check-error-end
 */
