_Static_assert(__i386__ == 1, "-D/-D/-U before -m32 keeps bitness 1");

/*
 * check-name: arch/x86-bitness-redef-undef
 * check-command: sparse --arch=x86_64 -D__i386__=2 -D__i386__=3 -U__i386__ -m32 $file
 */
