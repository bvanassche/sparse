struct __attribute__((packed)) sf {
	int x;
};

int *(*tu1_fp)(void) = get_sz;

int *tu1_inlined(void)
{
	return get_sz();
}

/*
 * check-name: llvm-preamble-static-cl-tu0-stale-fnptr
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include backend/llvm-preamble-static-cl-tu0-stale-fnptr.inc $file
 *
 * check-output-ignore
 * check-output-contains: @\\.anon = private global i32 1,
 * check-output-contains: @\\.anon\\.[0-9][0-9]* = private global i32 4,
 * check-output-contains: @tu1_fp = global ptr @get_sz\\.1
 * check-output-contains: define internal ptr @get_sz\\.1()
 * check-output-pattern(2): ret ptr @\\.anon\\.[0-9][0-9]*
 */
