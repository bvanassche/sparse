#ifdef __x86_64__
x64=__x86_64__
#endif
#ifdef __i386__
got_i386=__i386__
#endif
/*
 * check-name: arch/x86-bitness-nonx86-bridge-mode
 * check-command: sparse -E --arch=x86_64 -m32 -D__i386__=7 --arch=arm64 --arch=x86_64 $file
 *
 * check-output-start

x64=1
 * check-output-end
 */
