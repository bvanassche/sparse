#ifdef __x86_64__
x64=__x86_64__
#endif
#ifdef __i386__
got_i386=__i386__
#endif
/*
 * check-name: arch/x86-bitness-mx32-before-arch
 * check-command: sparse -E -D__i386__=42 -mx32 --arch=i386 $file
 *
 * check-output-start

got_i386=42
 * check-output-end
 */
