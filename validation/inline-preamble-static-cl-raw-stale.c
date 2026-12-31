struct sf {
	int x;
} __attribute__((address_space(1)));

_Static_assert(__builtin_constant_p(get_cl_b4()) == 0, "probe after sf");
_Static_assert(__builtin_constant_p(get_tls_cl_b4()) == 0, "tls probe after sf");

int live_cl_b7(void)
{
	return *get_cl_b4() + *get_tls_cl_b4();
}

/*
 * check-name: inline-preamble-static-cl-raw-stale
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include ./inline-preamble-static-cl-raw-stale.inc ./inline-preamble-static-cl-raw-stale-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @\\.anon\\.1 = private global i32 4,
 * check-output-contains: @\\.anon\\.2 = private thread_local global i32 8,
 * check-output-contains: define i32 @live_cl_b7()
 * check-output-contains: load i32, ptr @\\.anon\\.1,
 * check-output-contains: load i32, ptr @\\.anon\\.2,
 */
