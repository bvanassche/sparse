#ifdef __x86_64__
defined_x86_64
#endif
#ifdef __i386__
defined_i386
#endif
#ifdef __LP64__
defined_LP64
#endif

/*
 * check-name: arch/x86-bitness-mno
 * check-command: sparse --arch=x86_64 -m16 -mno-64 -E $file
 *
 * check-output-start

defined_i386
 * check-output-end
 */
