/* Companion TU 2 for overloadable-multi-tu-typeof.c: typeof() must resolve to -include header */
static void test_tu2(void)
{
	__typeof__(mt_plain_f) *fp1;
	__typeof__((mt_plain_f)) *fp2;
	__typeof__(mt_pos_f) *fp3;

	_Static_assert(__builtin_types_compatible_p(__typeof__(fp1), int (*)(int)), "hdr plain");
	_Static_assert(__builtin_types_compatible_p(__typeof__(fp2), int (*)(int)), "hdr paren");
	_Static_assert(__builtin_types_compatible_p(__typeof__(fp3), int (*)(const void *)), "hdr pos");
	(void)fp1;
	(void)fp2;
	(void)fp3;
}

/*
 * check-name: overloadable-multi-tu-typeof-b
 * check-command: sparse -std=c23 -Wno-decl -include ./overloadable-multi-tu-typeof.h $file
 */
