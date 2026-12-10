/*
 * Global character arrays initialized from string literals must emit .string
 * (with trailing .zero padding when oversized or exact .byte values when
 * non-NUL-terminated), wide-string arrays must emit element-sized directives,
 * and zero-length string-initialized arrays must emit 0 bytes.
 */
char garr[] = "hello";
char garr_pad[10] = "hi";
char garr_trunc[3] = "abc";
long gwarr[] = L"hi";
char gzero[0] = "";
char gafter = 0x55;

char read_garr(void)
{
	return garr[0];
}

/*
 * check-name: compile-i386-string-array
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^garr:
 * check-output-contains: \\.string[[:space:]]*"hello"
 * check-output-contains: ^garr_pad:
 * check-output-contains: \\.string[[:space:]]*"hi"
 * check-output-contains: \\.zero[[:space:]]*7
 * check-output-contains: ^garr_trunc:
 * check-output-contains: \\.byte[[:space:]]*97
 * check-output-contains: \\.byte[[:space:]]*99
 * check-output-contains: ^gwarr:
 * check-output-contains: \\.long[[:space:]]*104$
 * check-output-contains: \\.long[[:space:]]*105$
 * check-output-contains: \\.long[[:space:]]*0$
 * check-output-contains: ^gzero:
 * check-output-excludes: \\.string[[:space:]]*""
 */
