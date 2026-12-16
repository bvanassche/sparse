#define __i386__ 2
_Static_assert(__i386__ == 2, "redefined __i386__ in C source");

/*
 * check-name: arch/x86-bitness-redef-c-src
 * check-command: sparse --arch=x86_64 -Wno-decl -m64 -m16 $file
 */
