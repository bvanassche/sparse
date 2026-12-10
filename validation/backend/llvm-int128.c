/*
 * sparse-llvm must support __int128 and _BitInt(65..128), including
 * initializers of global variables that are casts of negative values to
 * unsigned types wider than 64 bits.
 */
__int128 gs = -5;
unsigned __int128 gu = -1;
unsigned __int128 gz = 0xffffffffffffffffULL;
_BitInt(128) gb = -1234;
unsigned _BitInt(128) gub = (unsigned _BitInt(128))-2;
unsigned _BitInt(100) gu100 = -1;

__int128 add128(__int128 a, __int128 b)
{
	return a + b;
}

unsigned __int128 mul128(unsigned __int128 a)
{
	return a * 0x8000000000000000ULL;
}

_BitInt(128) sub_bitint(_BitInt(128) a, _BitInt(128) b)
{
	return a - b;
}

unsigned __int128 dec128(unsigned __int128 a)
{
	return a - 1;
}

struct s {
	char c;
	_BitInt(100) x;
};

_BitInt(100) load_bitint(struct s *p)
{
	return p->x;
}

/*
 * check-name: llvm-int128
 * check-command: sparse-llvm-dis --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @gs = global i128 -5, align 16
 * check-output-contains: @gu = global i128 -1, align 16
 * check-output-contains: @gz = global i128 18446744073709551615, align 16
 * check-output-contains: @gb = global i128 -1234, align 8
 * check-output-contains: @gub = global i128 -2, align 8
 * check-output-contains: @gu100 = global i128 1267650600228229401496703205375, align 8
 * check-output-contains: add i128 %ARG1\\., %ARG2\\.
 * check-output-contains: mul i128 9223372036854775808, %ARG1\\.
 * check-output-contains: sub i128 %ARG1\\., %ARG2\\.
 * check-output-contains: sub i128 %ARG1\\., 1$
 * check-output-contains: load i128, \\(i128\\*\\|ptr\\) %.*, align 8$
 */
