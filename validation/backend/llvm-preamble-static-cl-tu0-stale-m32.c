struct __attribute__((packed)) sf {
	int x;
};

int tu1_fn(void)
{
	return *get_sz() + (int)*get_s_cl();
}

/*
 * check-name: llvm-preamble-static-cl-tu0-stale-m32
 * check-command: sparse-llvm-dis -m32 -std=gnu23 -Wno-decl -include backend/llvm-preamble-static-cl-tu0-stale.inc $file
 *
 * check-output-ignore
 * check-output-contains: @0 = private global i32 1,
 * check-output-contains: @1 = private global i64 2,
 * check-output-contains: @2 = private global i32 4,
 * check-output-contains: @3 = private global i64 8,
 * check-output-contains: define i32 @tu1_fn()
 * check-output-contains: load i32, ptr @2,
 * check-output-contains: load i64, ptr @3,
 */
