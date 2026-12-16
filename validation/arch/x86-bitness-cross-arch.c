#ifdef __x86_64__
defined_x86_64
#endif
#ifdef __i386__
defined_i386
#endif
#ifdef __aarch64__
defined_aarch64
#endif
#ifdef __LP64__
defined_LP64
#endif

/*
 * check-name: arch/x86-bitness-cross-arch
 * check-command: sparse -m64 --arch=arm64 -E $file
 *
 * check-output-start

defined_aarch64
defined_LP64
 * check-output-end
 */
