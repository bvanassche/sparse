int test_single_fn(int c)
{
	if (c) {
		int y __attribute__((cleanup(clean_cl))) = 0;
		return 0;
	}
	*get_cl() = 99;
	for (int i = 0; i < 1; i++) {
		int x __attribute__((cleanup(clean_cl))) = 5;
		break;
	}
	return *get_cl();
}

int test_tls_fn(int c)
{
	if (c) {
		int y __attribute__((cleanup(clean_tls_cl))) = 0;
		return 0;
	}
	*get_tls_cl() = 99;
	for (int i = 0; i < 1; i++) {
		int x __attribute__((cleanup(clean_tls_cl))) = 5;
		break;
	}
	return *get_tls_cl();
}

/*
 * check-name: inline-preamble-static-cl-cleanup
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include ./linear/inline-preamble-static-cl-cleanup.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): = private global i32 10,
 * check-output-pattern(1): = private thread_local global i32 20,
 * check-output-contains: select i1 %ARG1\.1, i32 0, i32 104
 * check-output-contains: store i32 104, ptr @\\.anon,
 * check-output-excludes: ret i32 99
 */
