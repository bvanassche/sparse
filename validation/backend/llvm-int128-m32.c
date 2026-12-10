/*
 * sparse-llvm must support _BitInt(65..96), which is 96 bits wide on i386.
 */
_BitInt(80) g80 = -7;
unsigned _BitInt(80) gu80 = -1;

_BitInt(80) add80(_BitInt(80) a, _BitInt(80) b)
{
	return a + b;
}

/*
 * check-name: llvm-int128-m32
 * check-command: sparse-llvm-dis -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g80 = global i96 -7, align 4
 * check-output-contains: @gu80 = global i96 1208925819614629174706175, align 4
 * check-output-contains: trunc i96 %ARG1\\. to i80
 * check-output-contains: trunc i96 %ARG2\\. to i80
 * check-output-contains: add i96 %1, %3
 */
