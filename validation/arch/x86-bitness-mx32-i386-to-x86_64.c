#ifdef __x86_64__
x64=__x86_64__
#endif
#ifdef __i386__
got_i386=__i386__
#endif
/*
 * check-name: arch/x86-bitness-mx32-i386-to-x86_64
 * check-command: sparse -E --arch=i386 -D__x86_64__=42 -mx32 --arch=x86_64 $file
 *
 * check-output-start

x64=1
 * check-output-end
 */
