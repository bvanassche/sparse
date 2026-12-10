typedef unsigned short __attribute__((bitwise)) be16_t;

void *u8_to_ptr(unsigned char x)
{
	return (void *)x;
}

void *u16_to_ptr(unsigned short x)
{
	return (void *)x;
}

void *be16_to_ptr(be16_t x)
{
	return (void *)(unsigned short __attribute__((force)))x;
}

/*
 * check-name: llvm-zext-to-ptr
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: sext
 * check-output-pattern(1): inttoptr i8 %ARG1\\. to ptr
 * check-output-pattern(2): inttoptr i16 %ARG1\\. to ptr
 */
