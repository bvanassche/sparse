_Static_assert(__STRICT_ANSI__ == 0, "CLI override -D__STRICT_ANSI__=0");
#ifdef i386
#error i386 should not be defined under -ansi
#endif

/*
 * check-name: arch/x86-bitness-strict-ansi
 * check-command: sparse --arch=x86_64 -m16 -ansi -D__STRICT_ANSI__=0 $file
 */
