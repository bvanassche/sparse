#ifdef __x86_64__
x64=__x86_64__
#endif
#ifdef __i386__
got_i386=__i386__
#endif
/*
 * check-name: arch/x86-bitness-mx32-x86_64-to-i386
 * check-command: sparse -E --arch=x86_64 -D__i386__=7 -mx32 --arch=i386 $file
 *
 * check-output-start

got_i386=1
 * check-output-end
 */
