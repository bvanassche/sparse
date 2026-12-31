/*
 * When a preamble static compound literal has raw_initializer saved from TU1's
 * evaluation, tu_shared_static_cl() in TU2 must clone raw_initializer and
 * evaluate the cloned static compound literal so inlining folds it cleanly.
 */
int tu2_cl(void)
{
	return get_cl_val(1);
}

/*
 * check-name: inline-preamble-static-cl-raw
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include ./inline-preamble-static-cl-raw.inc ./inline-preamble-static-cl-raw-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): private constant \\[3 x i32\\] \\[i32 10, i32 20, i32 30\\]
 * check-output-contains: define i32 @tu2_cl()
 * check-output-contains: load i32, ptr getelementptr inbounds (i8, ptr @\\.anon\\.1, i64 4)
 */
