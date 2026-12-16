#ifdef __x86_64__
x64=__x86_64__
#endif
#ifdef __i386__
got_i386=__i386__
#endif

/*
 * check-name: arch/x86-bitness-nonx86-m64
 * check-command: sparse -E --arch=arm -D__i386__=42 -m64 --arch=x86_64 $file
 *
 * check-output-start

x64=1
got_i386=42
 * check-output-end
 */
