/*
 * Mode-2 __builtin_object_size probes on preamble inline helpers must not
 * mark unreachable static inline callees as accessed or emit them in LLVM IR.
 */
unsigned long tu_use(void)
{
	char buf[8];
	return 0 ? __builtin_object_size(buf, pre_bos_helper()) : 0;
}

/*
 * check-name: llvm-bos-preamble-no-leak
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl -include backend/llvm-bos-preamble-no-leak.inc $file
 *
 * check-output-ignore
 * check-output-excludes: pre_dead_fn
 */
