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
 * check-name: arch/x86-bitness-undef-64
 * check-command: sparse --arch=i386 -D__i386__ -m64 -E $file
 *
 * check-output-start

defined_x86_64
defined_LP64
 * check-output-end
 */
