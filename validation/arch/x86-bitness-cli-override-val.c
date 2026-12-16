_Static_assert(__x86_64__ == 2, "CLI override -D__x86_64__=2");

/*
 * check-name: arch/x86-bitness-cli-override-val
 * check-command: sparse --arch=x86_64 -m64 -D__x86_64__=2 $file
 */
