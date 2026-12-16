#ifdef __x86_64__
defined_x86_64 __x86_64__
#else
no_x86_64
#endif
#ifdef __i386__
defined_i386
#endif

/*
 * check-name: arch/x86-bitness-i386-x32-macro
 * check-command: sparse --arch=i386 -m64 -D__x86_64__=2 -mx32 -E $file
 *
 * check-output-start

no_x86_64
defined_i386
 * check-output-end
 */
