/*
 * Forced casts to bool-underlying enums and bitwise bool types from 8-bit
 * integers and typed pointers must normalize to 0/1 (icmp ne ... 0/null)
 * rather than being treated as no-op same-width or non-normalizing casts,
 * and must not emit spurious -Wpointer-to-int-cast warnings.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum eb : bool { EB_F = 0, EB_T = 1 };
enum __bitwise eb_bw : bool { EBW_F = 0, EBW_T = 1 };
typedef _Bool __bitwise bw_bool;

enum eb fcast_uc(unsigned char c)
{
	return (__force enum eb)c;
}

enum eb_bw fcast_uc_bw(unsigned char c)
{
	return (__force enum eb_bw)c;
}

int fcast_uc_cmp(unsigned char c)
{
	return (__force enum eb)c == EB_T;
}

bw_bool fcast_ptr_bw(int *p)
{
	return (__force bw_bool)p;
}

enum eb fcast_ptr_eb(int *p)
{
	return (__force enum eb)p;
}

/*
 * check-name: llvm-bool-enum-force-cast
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wbitwise -Wpointer-to-int-cast -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): icmp ne i8 %ARG1\., 0
 * check-output-pattern(2): icmp ne ptr %ARG1\., null
 */
