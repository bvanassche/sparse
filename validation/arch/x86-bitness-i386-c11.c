i386
/*
 * check-name: arch/x86-bitness-i386-c11
 * check-command: sparse -E -std=c11 -Di386=42 -m64 $file
 *
 * check-output-start

42
 * check-output-end
 */
