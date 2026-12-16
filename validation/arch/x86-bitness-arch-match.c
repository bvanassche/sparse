#ifdef __x86_64__
x64=__x86_64__
#endif
#ifdef __i386__
got_i386=__i386__
#endif

/*
 * check-name: arch/x86-bitness-arch-match
 * check-command: sparse -E -D__x86_64__=42 -U__i386__ -m32 --arch=i386 $file
 *
 * check-output-start

got_i386=1
 * check-output-end
 */
