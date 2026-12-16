/*
 * Shallow-cloned SYM_ARRAY nodes instantiated from an incomplete array typedef
 * already cached by sparse-llvm in the -include preamble must not inherit a
 * stale [0 x T] LLVM type cache.
 */
CharArr s1 = "hello";

int test_local(int i)
{
	IntArr loc = { 1, 2, 3, 4 };
	return loc[i];
}

/*
 * check-name: llvm-preamble-unsized-array-aux
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-unsized-array-aux.inc $file
 *
 * check-output-ignore
 * check-output-contains: @s1 = global \\[6 x i8\\] c"hello\\\\00"
 * check-output-contains: @loc = private global \\[4 x i32\\] zeroinitializer
 * check-output-excludes: @s1 = global \\[0 x i8\\]
 * check-output-excludes: @loc = private global \\[0 x i32\\]
 */
