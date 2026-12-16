#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef _Bool __bitwise bw_bool;
enum e_b : _Bool { EB0 = 0, EB1 = 1 };
typedef enum e_b __bitwise bw_eb;

bw_bool coerce_bool(int x)
{
	return (__force bw_bool)x;
}

bw_eb coerce_ebool(int x)
{
	return (__force bw_eb)x;
}

void compound_bool(bw_bool *pb, bw_eb *pe, _Bool x)
{
	*pb &= (__force bw_bool)x;
	*pe ^= (__force bw_eb)x;
}

/*
 * check-name: compile-i386-bitwise-bool
 * check-command: compile -m32 -Wno-decl -std=gnu23 $file
 *
 * check-output-ignore
 * check-output-pattern(6): setnz
 */
